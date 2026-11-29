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

#ifndef _HAVE_ESP32_HMAC_HW_H
	#define _HAVE_ESP32_HMAC_HW_H

	#include <stdint.h>

	/*
	 * The C6 HMAC peripheral loads its key from an eFuse slot only. There is
	 * no register for a key in RAM, so mp_arch_hmac_init() returns NO and the
	 * software MAC runs. The fuse path is mp_arch_hmac_fuse_*.
	 */
	typedef struct mp_arch_hmac_s {
		uint8_t unused;
	} mp_arch_hmac_t;

#endif
