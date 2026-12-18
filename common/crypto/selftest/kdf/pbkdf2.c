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

#if defined(MP_CRYPTO_SELFTEST_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_KDF_PBKDF2) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)

#include <crypto/selftest.h>
#include <string.h>

/* RFC 7914 section 11. P="passwd" S="salt" c=1 dkLen=32, the first
 * half of the 64-byte SHA-256 vector. SHA-1 repeats RFC 6070 case 1. */

static const uint8_t _dk256[32] = {
	0x55, 0xac, 0x04, 0x6e, 0x56, 0xe3, 0x08, 0x9f,
	0xec, 0x16, 0x91, 0xc2, 0x25, 0x44, 0xb6, 0x05,
	0xf9, 0x41, 0x85, 0x21, 0x6d, 0xde, 0x04, 0x65,
	0xe6, 0x8b, 0x9d, 0x57, 0xc2, 0x0d, 0xac, 0xbc,
};

#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA1
static const uint8_t _dk1[20] = {
	0x0c, 0x60, 0xc8, 0x0f, 0x96, 0x1f, 0x0e, 0x71,
	0xf3, 0xa9, 0xb5, 0x24, 0xaf, 0x60, 0x12, 0x06,
	0x2f, 0xe0, 0x37, 0xa6,
};
#endif

mp_bool_t mp_crypto_selftest_pbkdf2(void) {
	uint8_t out[32];
	unsigned int n;
	mp_bool_t ok = NO;

	n = mp_crypto_pbkdf2("SHA256", "passwd", 6, "salt", 4, 1, out, 32);
	if(n != 32 || mp_crypto_selftest_equal(out, _dk256, 32) != YES)
		goto done;
#ifdef SUPPORT_COMMON_CRYPTO_HASH_SHA1
	n = mp_crypto_pbkdf2("SHA1", "password", 8, "salt", 4, 1, out, 20);
	if(n != 20 || mp_crypto_selftest_equal(out, _dk1, 20) != YES)
		goto done;
#endif
	ok = YES;
done:
	mp_crypto_wipe(out, sizeof(out));
	return(ok);
}

#endif
