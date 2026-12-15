/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

/**
@defgroup mpArchESP32C6Spi SPI

@ingroup mpArchESP32

SPI2 is the GPSPI master. The GPIO matrix takes any claimed SCK and MOSI
pair, so the XIAO silk (GPIO19 / GPIO18) and any other pair both work.
The master is write-only: MISO stays on the pad and is not muxed.
Chip select stays with the device.

The module clock is the 40 MHz crystal, so a CPU level change does not
move the SPI rate. The divider is 2, 20 MHz. One transfer is at most the
16-word buffer at +0x98. Byte 0 of W0 leaves first. Register map:
ESP-IDF soc/esp32c6 spi_reg.h and pcr_reg.h.

@{
*/

#ifdef SUPPORT_COMMON_SPI

#define _CMD       (C6_SPI2 + 0x00UL)
#define _CTRL      (C6_SPI2 + 0x08UL)
#define _CLOCK     (C6_SPI2 + 0x0CUL)
#define _USER      (C6_SPI2 + 0x10UL)
#define _USER1     (C6_SPI2 + 0x14UL)
#define _MS_DLEN   (C6_SPI2 + 0x1CUL)
#define _MISC      (C6_SPI2 + 0x20UL)
#define _DMA_CONF  (C6_SPI2 + 0x30UL)
#define _W0        (C6_SPI2 + 0x98UL)
#define _SLAVE     (C6_SPI2 + 0xE0UL)
#define _CLK_GATE  (C6_SPI2 + 0xE8UL)

#define _PCR_CONF  (C6_PCR + 0xC0UL)
#define _PCR_CLKM  (C6_PCR + 0xC4UL)

#define _UPDATE    (1UL << 23)
#define _USR       (1UL << 24)
#define _USR_MOSI  (1UL << 27)
#define _CS_DIS    0x3FUL
#define _CLK_EN    ((1UL << 0) | (1UL << 1))
#define _RX_AFIFO_RST (1UL << 29)
#define _BUF_AFIFO_RST (1UL << 30)

#define _OUT_SEL   (C6_GPIO + 0x554UL)
#define _ENABLE_W1TS (C6_GPIO + 0x24UL)
#define _SIG_CLK   63UL
#define _SIG_MOSI  65UL
#define _SIG_GPIO  128UL

#define _CHUNK     64
#define _SPI_HZ    20000000UL

static mp_spi_bus_t *_owner;

static unsigned long _out_sel(int pin) {
	return(_OUT_SEL + (unsigned long)pin * 4UL);
}

static void _pad(int pin) {
	unsigned long value = (1UL << 12) | (1UL << 9) | (2UL << 10);

	c6_write(c6_iomux(pin), value);
	c6_clr(c6_gpio_pin(pin), 1UL << 2);
}

static void _matrix_out(int pin, unsigned long signal) {
	_pad(pin);
	c6_write(_ENABLE_W1TS, 1UL << pin);
	/* OEN_SEL clear: the peripheral drives the output enable. */
	c6_write(_out_sel(pin), signal);
}

static void _matrix_gpio(int pin) {
	c6_write(_out_sel(pin), _SIG_GPIO | (1UL << 9));
}

static void _clock_on(void) {
	c6_set(_PCR_CONF, 1UL);
	c6_set(_PCR_CONF, 1UL << 1);
	c6_clr(_PCR_CONF, 1UL << 1);
	/* CLKM_SEL 0 is XTAL. Bit 22 enables the function clock. */
	c6_write(_PCR_CLKM, (1UL << 22));
	c6_write(_CLK_GATE, _CLK_EN);
}

static void _rate(void) {
	/* XTAL / 2 = 20 MHz. n = 2, clkcnt_h = 0, clkcnt_l = 1. */
	unsigned long n = C6_XTAL_HZ / _SPI_HZ;

	if(n < 2UL)
		n = 2UL;
	c6_write(_CLOCK, ((n - 1UL) << 12) | ((n / 2UL - 1UL) << 6) | (n - 1UL));
}

static mp_bool_t _busy(void) {
	unsigned long spins = 1000000UL;

	while((c6_read(_CMD) & _USR) && --spins)
		;
	return(spins ? NO : YES);
}

static mp_bool_t _apply(void) {
	unsigned long spins = 1000000UL;

	c6_write(_CMD, _UPDATE);
	while((c6_read(_CMD) & _UPDATE) && --spins)
		;
	return(spins ? YES : NO);
}

static void _fifo_reset(void) {
	c6_write(_DMA_CONF, 0);
	/* ESP-IDF spi_ll_cpu_tx_fifo_reset / rx_fifo_reset: pulse then clear. */
	c6_set(_DMA_CONF, _BUF_AFIFO_RST | _RX_AFIFO_RST);
	c6_clr(_DMA_CONF, _BUF_AFIFO_RST | _RX_AFIFO_RST);
}

mp_bool_t mp_spi_bus_hw_open(mp_spi_bus_t *bus) {
	int sclk, mosi;

	if(!bus || !bus->sclk || !bus->mosi)
		return(NO);
	if(_owner && _owner != bus)
		return(NO);
	sclk = (int)bus->sclk->pin;
	mosi = (int)bus->mosi->pin;
	_clock_on();
	c6_write(_SLAVE, 0);
	c6_write(_USER, 0);
	c6_write(_USER1, 0);
	c6_write(_CTRL, 0);
	_fifo_reset();
	c6_write(_MISC, _CS_DIS);
	_rate();
	c6_write(_USER, _USR_MOSI);
	if(_apply() == NO)
		return(NO);
	_matrix_out(sclk, _SIG_CLK);
	_matrix_out(mosi, _SIG_MOSI);
	_owner = bus;
	return(YES);
}

void mp_spi_bus_hw_flush(mp_spi_bus_t *bus) {
	(void)bus;
	(void)_busy();
}

int mp_spi_bus_hw_tx(mp_spi_bus_t *bus, const unsigned char *data, int len) {
	(void)bus;
	while(len > 0) {
		int n = len > _CHUNK ? _CHUNK : len;
		int words = (n + 3) / 4;
		int index = 0;

		if(_busy() == YES)
			return(0);
		if(((unsigned long)data & 3UL) == 0) {
			const unsigned long *src = (const unsigned long *)data;

			for(; index < n / 4; index++)
				c6_write(_W0 + (unsigned long)index * 4UL, src[index]);
		}
		for(; index < words; index++) {
			int base = index * 4;
			unsigned long word = 0;
			int byte;

			for(byte = 0; byte < 4 && base + byte < n; byte++)
				word |= (unsigned long)data[base + byte] << (8 * byte);
			c6_write(_W0 + (unsigned long)index * 4UL, word);
		}
		c6_write(_MS_DLEN, (unsigned long)(n * 8 - 1));
		if(_apply() == NO)
			return(0);
		c6_write(_CMD, _USR);
		data += n;
		len -= n;
	}
	if(_busy() == YES)
		return(0);
	return(1);
}

void mp_spi_bus_hw_close(mp_spi_bus_t *bus) {
	if(!bus)
		return;
	(void)_busy();
	if(bus->sclk)
		_matrix_gpio((int)bus->sclk->pin);
	if(bus->mosi)
		_matrix_gpio((int)bus->mosi->pin);
	if(bus->sclk)
		mp_gpio_mode(bus->sclk, MP_GPIO_MODE_OUTPUT);
	if(bus->mosi)
		mp_gpio_mode(bus->mosi, MP_GPIO_MODE_OUTPUT);
	if(_owner == bus)
		_owner = NULL;
}

#endif

/**@}*/
