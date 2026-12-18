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

#if defined(MP_CRYPTO_SELFTEST_SCRYPT) && defined(SUPPORT_COMMON_CRYPTO_KDF_SCRYPT) && defined(SUPPORT_COMMON_CRYPTO_KDF_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)

#include <crypto/selftest.h>
#include <crypto/scrypt.h>
#include <string.h>

/* RFC 7914 section 12, first vector. N=16 r=1 p=1. V is 2 KiB; with
 * MP_CRYPTO_SCA the two shares and scratch stay under 8 KiB. Default on. */

static const uint8_t _dk[64] = {
	0x77, 0xd6, 0x57, 0x62, 0x38, 0x65, 0x7b, 0x20,
	0x3b, 0x19, 0xca, 0x42, 0xc1, 0x8a, 0x04, 0x97,
	0xf1, 0x6b, 0x48, 0x44, 0xe3, 0x07, 0x4a, 0xe8,
	0xdf, 0xdf, 0xfa, 0x3f, 0xed, 0xe2, 0x14, 0x42,
	0xfc, 0xd0, 0x06, 0x9d, 0xed, 0x09, 0x48, 0xf8,
	0x32, 0x6a, 0x75, 0x3a, 0x0f, 0xc8, 0x1f, 0x17,
	0xe8, 0xd3, 0xe0, 0xfb, 0x2e, 0x0d, 0x36, 0x28,
	0xcf, 0x35, 0xe2, 0x0c, 0x38, 0xd1, 0x89, 0x06,
};

static uint8_t _ws[8 * 1024];

mp_bool_t mp_crypto_selftest_scrypt(void) {
	uint8_t out[64];
	size_t bytes, align;
	unsigned int n;
	mp_bool_t ok;

	if(mp_crypto_scrypt_workspace(16, 1, 1, &bytes, &align) != TRUE || bytes > sizeof(_ws))
		return(NO);
	n = mp_crypto_scrypt("", 0, "", 0, 16, 1, 1, _ws, bytes, out, 64);
	if(n != 64)
		return(NO);
	ok = mp_crypto_selftest_equal(out, _dk, 64);
	mp_crypto_wipe(out, sizeof(out));
	return(ok);
}

#endif
