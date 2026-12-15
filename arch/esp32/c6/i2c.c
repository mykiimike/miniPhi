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
@defgroup mpArchESP32C6I2c I2C

@ingroup mpArchESP32

I2C0 is the on-chip master. The GPIO matrix takes any claimed SDA and SCL
pair, open drain, with the pad pull-up. The module clock is the 40 MHz
crystal, so a CPU level change does not move the SCL rate. Default
half-clock 5 us is 100 kHz. Register map: ESP-IDF soc/esp32c6 i2c_reg.h
and pcr_reg.h. Command opcodes: WRITE 1, STOP 2, READ 3, END 4, RSTART 6.
Eight command slots: a write holds at most 1530 bytes, a register read
at most 511. RX FIFO full still ACKs, so a read longer than 32 bytes
can be drained while the transfer runs.

@{
*/

#ifdef SUPPORT_COMMON_I2C

#define _SCL_LOW     (C6_I2C + 0x00UL)
#define _CTR         (C6_I2C + 0x04UL)
#define _SR          (C6_I2C + 0x08UL)
#define _TO          (C6_I2C + 0x0CUL)
#define _FIFO_CONF   (C6_I2C + 0x18UL)
#define _DATA        (C6_I2C + 0x1CUL)
#define _INT_RAW     (C6_I2C + 0x20UL)
#define _INT_CLR     (C6_I2C + 0x24UL)
#define _SDA_HOLD    (C6_I2C + 0x30UL)
#define _SDA_SAMPLE  (C6_I2C + 0x34UL)
#define _SCL_HIGH    (C6_I2C + 0x38UL)
#define _START_HOLD  (C6_I2C + 0x40UL)
#define _RSTART_SETUP (C6_I2C + 0x44UL)
#define _STOP_HOLD   (C6_I2C + 0x48UL)
#define _STOP_SETUP  (C6_I2C + 0x4CUL)
#define _FILTER      (C6_I2C + 0x50UL)
#define _COMD0       (C6_I2C + 0x58UL)

#define _PCR_CONF    (C6_PCR + 0x20UL)
#define _PCR_CLK     (C6_PCR + 0x24UL)

#define _MS_MODE     (1UL << 4)
#define _TRANS_START (1UL << 5)
#define _CLK_EN      (1UL << 8)
#define _ARBITRATE   (1UL << 9)
#define _FSM_RST     (1UL << 10)
#define _CONF_UPGATE (1UL << 11)
#define _TX_RST      (1UL << 13)
#define _RX_RST      (1UL << 12)
#define _NONFIFO     (1UL << 10)

#define _NACK        (1UL << 10)
#define _COMPLETE    (1UL << 7)
#define _TIME_OUT    (1UL << 8)
#define _ARB_LOST    (1UL << 5)

#define _OP_WRITE    1UL
#define _OP_STOP     2UL
#define _OP_READ     3UL
#define _OP_RSTART   6UL

#define _OUT_SEL     (C6_GPIO + 0x554UL)
#define _IN_SEL      (C6_GPIO + 0x154UL)
#define _ENABLE_W1TS (C6_GPIO + 0x24UL)
#define _SIG_SCL     45UL
#define _SIG_SDA     46UL
#define _SIG_GPIO    128UL

#define _FIFO        32
#define _WAIT_US     20000UL

static mp_i2c_bus_t *_owner;

static unsigned long _cmd(unsigned long op, unsigned long bytes, int ack_en, int ack_val) {
	unsigned long word = (op << 11) | (bytes & 0xffUL);

	if(ack_en)
		word |= 1UL << 8;
	if(ack_val)
		word |= 1UL << 10;
	return(word);
}

static unsigned long _out_sel(int pin) {
	return(_OUT_SEL + (unsigned long)pin * 4UL);
}

static unsigned long _in_sel(unsigned long signal) {
	return(_IN_SEL + signal * 4UL);
}

static void _pad(int pin) {
	/* MCU_SEL 1, input enable, pull-up, drive 2. */
	unsigned long value = (1UL << 12) | (1UL << 9) | (1UL << 8) | (2UL << 10);

	c6_write(c6_iomux(pin), value);
	c6_set(c6_gpio_pin(pin), 1UL << 2);
}

static void _matrix(int pin, unsigned long signal) {
	_pad(pin);
	c6_write(_ENABLE_W1TS, 1UL << pin);
	c6_write(_out_sel(pin), signal);
	c6_write(_in_sel(signal), (unsigned long)pin | (1UL << 7));
}

static void _matrix_gpio(mp_gpio_port_t *pin) {
	if(!pin)
		return;
	c6_write(_out_sel((int)pin->pin), _SIG_GPIO | (1UL << 9));
	mp_gpio_mode(pin, MP_GPIO_MODE_OUTPUT_OD);
	mp_gpio_set(pin);
}

static void _clock_on(void) {
	c6_set(_PCR_CONF, 1UL);
	c6_set(_PCR_CONF, 1UL << 1);
	c6_clr(_PCR_CONF, 1UL << 1);
	/* SCLK_SEL 0 is XTAL. Bit 22 enables the function clock. Divider is set with the timing. */
	c6_write(_PCR_CLK, (1UL << 22));
}

static void _update(void) {
	c6_set(_CTR, _CONF_UPGATE);
}

static void _timing(mp_i2c_bus_t *bus) {
	unsigned long half_us = bus->half_us ? bus->half_us : 5UL;
	unsigned long div = 1UL;
	unsigned long half;
	unsigned long wait;
	unsigned long high;
	unsigned long low;
	unsigned long freq;
	unsigned long hold;
	unsigned long sample;

	/* Keep the half period inside the 9-bit timing fields. */
	while(div < 256UL) {
		half = ((C6_XTAL_HZ / div) / 1000000UL) * half_us;
		if(half <= 500UL)
			break;
		div++;
	}
	if(half < 8UL)
		half = 8UL;
	/* SCLK_SEL 0 is XTAL. DIV_NUM is bits 19:12, stored as divider minus 1. */
	c6_write(_PCR_CLK, ((div - 1UL) << 12) | (1UL << 22));
	freq = 500000UL / half_us;
	/* ESP-IDF i2c_ll_master_cal_bus_clk: wait_high < sda_sample < scl_high. */
	if(freq >= 80000UL)
		wait = (half / 2UL > 2UL) ? (half / 2UL - 2UL) : 1UL;
	else
		wait = half / 4UL;
	if(wait > 127UL)
		wait = 127UL;
	if(wait + 2UL >= half)
		wait = half - 2UL;
	high = half - wait;
	low = half - 1UL;
	hold = half / 4UL;
	sample = half / 2UL;
	c6_write(_SCL_LOW, low);
	c6_write(_SCL_HIGH, high | (wait << 9));
	c6_write(_SDA_HOLD, hold ? hold - 1UL : 0);
	c6_write(_SDA_SAMPLE, sample ? sample - 1UL : 0);
	c6_write(_START_HOLD, low);
	c6_write(_STOP_HOLD, low);
	c6_write(_RSTART_SETUP, low);
	c6_write(_STOP_SETUP, low);
	/* TIME_OUT_VALUE is 5 bits. 16 is the hardware default, enable it. */
	c6_write(_TO, (1UL << 5) | 16UL);
	c6_write(_FILTER, (1UL << 8) | (1UL << 9) | 7UL | (7UL << 4));
	_update();
}

static void _fifo_reset(void) {
	c6_set(_FIFO_CONF, _TX_RST | _RX_RST);
	c6_clr(_FIFO_CONF, _TX_RST | _RX_RST | _NONFIFO);
}

static unsigned _tx_cnt(void) {
	return((unsigned)((c6_read(_SR) >> 18) & 0x3fUL));
}

static unsigned _rx_cnt(void) {
	return((unsigned)((c6_read(_SR) >> 8) & 0x3fUL));
}

static int _fail(void) {
	c6_write(_INT_CLR, 0xffffffffUL);
	c6_set(_CTR, _FSM_RST);
	return(0);
}

static int _error(void) {
	return((c6_read(_INT_RAW) & (_NACK | _TIME_OUT | _ARB_LOST)) ? 1 : 0);
}

static int _push(const unsigned char *data, int len) {
	unsigned long start = mp_clock_us();

	while(len > 0) {
		if(_error())
			return(_fail());
		if(_tx_cnt() < _FIFO) {
			c6_write(_DATA, *data++);
			len--;
			start = mp_clock_us();
		}
		else if((unsigned long)(mp_clock_us() - start) > _WAIT_US)
			return(_fail());
	}
	return(1);
}

static int _pull(unsigned char *buf, int len) {
	unsigned long start = mp_clock_us();

	while(len > 0) {
		if(_error())
			return(_fail());
		if(_rx_cnt()) {
			*buf++ = (unsigned char)c6_read(_DATA);
			len--;
			start = mp_clock_us();
		}
		else if((unsigned long)(mp_clock_us() - start) > _WAIT_US)
			return(_fail());
	}
	return(1);
}

static int _wait(void) {
	unsigned long start = mp_clock_us();
	unsigned long raw;

	for(;;) {
		raw = c6_read(_INT_RAW);
		if(raw & (_NACK | _TIME_OUT | _ARB_LOST))
			return(_fail());
		if(raw & _COMPLETE) {
			c6_write(_INT_CLR, raw);
			return(1);
		}
		if((unsigned long)(mp_clock_us() - start) > _WAIT_US)
			return(_fail());
	}
}

static void _start(void) {
	c6_write(_INT_CLR, 0xffffffffUL);
	_fifo_reset();
}

/* Eight command slots. RSTART, one or more WRITE/READ, STOP. */
static int _writes(int total) {
	int slot = 0;
	int left = total;

	if(total < 1 || total > 255 * 6)
		return(-1);
	c6_write(_COMD0 + (unsigned long)slot * 4UL, _cmd(_OP_RSTART, 0, 0, 0));
	slot++;
	while(left > 0) {
		int chunk = left > 255 ? 255 : left;

		if(slot >= 7)
			return(-1);
		c6_write(_COMD0 + (unsigned long)slot * 4UL, _cmd(_OP_WRITE, (unsigned long)chunk, 1, 0));
		slot++;
		left -= chunk;
	}
	c6_write(_COMD0 + (unsigned long)slot * 4UL, _cmd(_OP_STOP, 0, 0, 0));
	return(0);
}

mp_bool_t mp_i2c_bus_hw_open(mp_i2c_bus_t *bus) {
	if(!bus || !bus->sda || !bus->scl)
		return(NO);
	if(_owner && _owner != bus)
		return(NO);
	_clock_on();
	/* FORCE_OUT stays 0: open drain. RX_FULL_ACK_LEVEL stays 0 so a full
	 * RX FIFO still ACKs and software can drain it. Arbitration stays on. */
	c6_write(_CTR, _MS_MODE | _CLK_EN | _ARBITRATE);
	_timing(bus);
	_fifo_reset();
	_matrix((int)bus->scl->pin, _SIG_SCL);
	_matrix((int)bus->sda->pin, _SIG_SDA);
	_owner = bus;
	return(YES);
}

void mp_i2c_bus_hw_setup(mp_i2c_bus_t *bus) {
	if(bus && _owner == bus)
		_timing(bus);
}

int mp_i2c_bus_hw_tx(mp_i2c_bus_t *bus, unsigned char address, const unsigned char *data, int len) {
	int total = len + 1;
	int primed;
	unsigned char addr = (unsigned char)(address << 1);

	(void)bus;
	if(len < 0 || (len > 0 && !data))
		return(0);
	_start();
	if(_writes(total) < 0)
		return(0);
	primed = total > _FIFO ? _FIFO : total;
	c6_write(_DATA, addr);
	primed--;
	if(primed > 0 && data) {
		int n = primed;

		while(n--)
			c6_write(_DATA, *data++);
		len -= primed;
	}
	_update();
	c6_set(_CTR, _TRANS_START);
	if(len > 0 && !_push(data, len))
		return(0);
	return(_wait());
}

int mp_i2c_bus_hw_write_reg(mp_i2c_bus_t *bus, unsigned char address, unsigned char reg, const unsigned char *data, int len) {
	int total = len + 2;
	int primed;
	unsigned char addr = (unsigned char)(address << 1);

	(void)bus;
	if(len < 0 || (len > 0 && !data))
		return(0);
	_start();
	if(_writes(total) < 0)
		return(0);
	primed = total > _FIFO ? _FIFO : total;
	c6_write(_DATA, addr);
	c6_write(_DATA, reg);
	primed -= 2;
	if(primed > 0 && data) {
		int n = primed;

		while(n--)
			c6_write(_DATA, *data++);
		len -= primed;
	}
	_update();
	c6_set(_CTR, _TRANS_START);
	if(len > 0 && !_push(data, len))
		return(0);
	return(_wait());
}

int mp_i2c_bus_hw_read_reg(mp_i2c_bus_t *bus, unsigned char address, unsigned char reg, unsigned char *buf, int len) {
	int left;
	int chunk;
	int slot;

	(void)bus;
	if(len <= 0 || !buf)
		return(0);
	_start();
	c6_write(_DATA, (unsigned char)(address << 1));
	c6_write(_DATA, reg);
	c6_write(_DATA, (unsigned char)((address << 1) | 1));
	c6_write(_COMD0, _cmd(_OP_RSTART, 0, 0, 0));
	c6_write(_COMD0 + 4UL, _cmd(_OP_WRITE, 2, 1, 0));
	c6_write(_COMD0 + 8UL, _cmd(_OP_RSTART, 0, 0, 0));
	c6_write(_COMD0 + 12UL, _cmd(_OP_WRITE, 1, 1, 0));
	left = len;
	slot = 4;
	while(left > 1) {
		chunk = left - 1;
		if(chunk > 255)
			chunk = 255;
		if(slot >= 6)
			return(0);
		c6_write(_COMD0 + (unsigned long)slot * 4UL, _cmd(_OP_READ, (unsigned long)chunk, 0, 0));
		slot++;
		left -= chunk;
	}
	if(slot >= 7)
		return(0);
	c6_write(_COMD0 + (unsigned long)slot * 4UL, _cmd(_OP_READ, 1, 0, 1));
	slot++;
	c6_write(_COMD0 + (unsigned long)slot * 4UL, _cmd(_OP_STOP, 0, 0, 0));
	_update();
	c6_set(_CTR, _TRANS_START);
	if(!_pull(buf, len))
		return(0);
	return(_wait());
}

void mp_i2c_bus_hw_close(mp_i2c_bus_t *bus) {
	if(!bus)
		return;
	_matrix_gpio(bus->sda);
	_matrix_gpio(bus->scl);
	if(_owner == bus)
		_owner = NULL;
}

#endif

/**@}*/
