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

#ifdef ESP32C6

#include "../engine.h"

/**
@defgroup mpArchESP32Hsm HSM

@ingroup mpArchESP32

The C6 RNG data register is at C6_LPPERI+0x8, and bit 24 of C6_LPPERI+0
only clocks it. Espressif's bootloader_random_enable (ESP-IDF
components/bootloader_support/src/bootloader_random_esp32c6.c) feeds
that register from the SAR ADC: bus and function clocks, a digital
pattern on an internal channel, regi2c calibration, the analog I2C
clock, then a continuous conversion. The radio is the other source,
and boot leaves it stopped. None of the SAR ADC entropy sequence is
described by a register this port already has (adc.c powers a oneshot
conversion, which is not that path). The data register is not read.

@{
*/

mp_bool_t mp_arch_hsm_entropy(void *out, unsigned int size) {
	if(out && size)
		mp_arch_crypto_wipe(out, size);
	return(NO);
}

/**@}*/

#else
	#error HSM accelerator is implemented for the ESP32-C6
#endif
