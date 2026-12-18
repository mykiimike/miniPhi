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

#if defined(MP_CRYPTO_SELFTEST_KMAC) && defined(SUPPORT_COMMON_CRYPTO_MAC_KMAC)

#include <crypto/selftest.h>
#include <crypto/kmac.h>

/* NIST SP 800-185 KMAC sample #1: KMAC128, empty S, 32-byte tag. */

static const uint8_t _key[32] = {
	0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
	0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
	0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57,
	0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f,
};

static const uint8_t _msg[4] = { 0x00, 0x01, 0x02, 0x03 };

static const uint8_t _tag[32] = {
	0xe5, 0x78, 0x0b, 0x0d, 0x3e, 0xa6, 0xf7, 0xd3,
	0xa4, 0x29, 0xc5, 0x70, 0x6a, 0xa4, 0x3a, 0x00,
	0xfa, 0xdb, 0xd7, 0xd4, 0x96, 0x28, 0x83, 0x9e,
	0x31, 0x87, 0x24, 0x3f, 0x45, 0x6e, 0xe1, 0x4e,
};

mp_bool_t mp_crypto_selftest_kmac(void) {
	uint8_t tag[32];
	unsigned int n;
	mp_bool_t ok;

	n = mp_crypto_kmac128(_key, sizeof(_key), _msg, sizeof(_msg), NULL, 0, tag, sizeof(tag));
	ok = (n == 32 && mp_crypto_selftest_equal(tag, _tag, 32) == YES) ? YES : NO;
	mp_crypto_wipe(tag, sizeof(tag));
	return(ok);
}

#endif
