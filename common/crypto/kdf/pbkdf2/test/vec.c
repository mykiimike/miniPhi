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

/* Host vectors. Not linked into the firmware.
 * RFC 6070: PBKDF2-HMAC-SHA1. RFC 7914 section 11: PBKDF2-HMAC-SHA-256.
 * RFC 6070 case 4 (c = 16777216) is above MP_CRYPTO_PBKDF2_WORK_MAX. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_PBKDF2
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha1.h>
#include <crypto/sha256.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/pbkdf2.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/sha1/sha1.c"
#include "../../../hash/sha256/sha256.c"
#undef ROR
#include "../../../hash/sha512/sha512.c"
#undef ROR
#include "../../../hash/sha384/sha384.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../pbkdf2.c"

/* RFC 6070 section 2, case 1. P="password" S="salt" c=1 dkLen=20 */
static const uint8_t rfc6070_1[20] = {
	0x0c, 0x60, 0xc8, 0x0f, 0x96, 0x1f, 0x0e, 0x71,
	0xf3, 0xa9, 0xb5, 0x24, 0xaf, 0x60, 0x12, 0x06,
	0x2f, 0xe0, 0x37, 0xa6,
};
/* RFC 6070 case 2. c=2 */
static const uint8_t rfc6070_2[20] = {
	0xea, 0x6c, 0x01, 0x4d, 0xc7, 0x2d, 0x6f, 0x8c,
	0xcd, 0x1e, 0xd9, 0x2a, 0xce, 0x1d, 0x41, 0xf0,
	0xd8, 0xde, 0x89, 0x57,
};
/* RFC 6070 case 3. c=4096 */
static const uint8_t rfc6070_3[20] = {
	0x4b, 0x00, 0x79, 0x01, 0xb7, 0x65, 0x48, 0x9a,
	0xbe, 0xad, 0x49, 0xd9, 0x26, 0xf7, 0x21, 0xd0,
	0x65, 0xa4, 0x29, 0xc1,
};
/* RFC 6070 case 5. P="passwordPASSWORDpassword"
 * S="saltSALTsaltSALTsaltSALTsaltSALTsalt" c=4096 dkLen=25 */
static const uint8_t rfc6070_5[25] = {
	0x3d, 0x2e, 0xec, 0x4f, 0xe4, 0x1c, 0x84, 0x9b,
	0x80, 0xc8, 0xd8, 0x36, 0x62, 0xc0, 0xe4, 0x4a,
	0x8b, 0x29, 0x1a, 0x96, 0x4c, 0xf2, 0xf0, 0x70,
	0x38,
};
/* RFC 6070 case 6. P="pass\0word" S="sa\0lt" c=4096 dkLen=16 */
static const uint8_t rfc6070_6[16] = {
	0x56, 0xfa, 0x6a, 0xa7, 0x55, 0x48, 0x09, 0x9d,
	0xcc, 0x37, 0xd7, 0xf0, 0x34, 0x25, 0xe0, 0xc3,
};

/* RFC 7914 section 11.
 * PBKDF2-HMAC-SHA-256 (P="passwd", S="salt", c=1, dkLen=64) */
static const uint8_t rfc7914_1[64] = {
	0x55, 0xac, 0x04, 0x6e, 0x56, 0xe3, 0x08, 0x9f,
	0xec, 0x16, 0x91, 0xc2, 0x25, 0x44, 0xb6, 0x05,
	0xf9, 0x41, 0x85, 0x21, 0x6d, 0xde, 0x04, 0x65,
	0xe6, 0x8b, 0x9d, 0x57, 0xc2, 0x0d, 0xac, 0xbc,
	0x49, 0xca, 0x9c, 0xcc, 0xf1, 0x79, 0xb6, 0x45,
	0x99, 0x16, 0x64, 0xb3, 0x9d, 0x77, 0xef, 0x31,
	0x7c, 0x71, 0xb8, 0x45, 0xb1, 0xe3, 0x0b, 0xd5,
	0x09, 0x11, 0x20, 0x41, 0xd3, 0xa1, 0x97, 0x83,
};
#ifndef MP_CRYPTO_SCA
/* RFC 7914 section 11.
 * PBKDF2-HMAC-SHA-256 (P="Password", S="NaCl", c=80000, dkLen=64) */
static const uint8_t rfc7914_2[64] = {
	0x4d, 0xdc, 0xd8, 0xf6, 0x0b, 0x98, 0xbe, 0x21,
	0x83, 0x0c, 0xee, 0x5e, 0xf2, 0x27, 0x01, 0xf9,
	0x64, 0x1a, 0x44, 0x18, 0xd0, 0x4c, 0x04, 0x14,
	0xae, 0xff, 0x08, 0x87, 0x6b, 0x34, 0xab, 0x56,
	0xa1, 0xd4, 0x25, 0xa1, 0x22, 0x58, 0x33, 0x54,
	0x9a, 0xdb, 0x84, 0x1b, 0x51, 0xc9, 0xb3, 0x17,
	0x6a, 0x27, 0x2b, 0xde, 0xbb, 0xa1, 0xd0, 0x78,
	0x47, 0x8f, 0x62, 0xb3, 0x97, 0xf3, 0x3c, 0x8d,
};
#endif

static int match(const char *hash, const void *pw, unsigned int pwlen, const void *salt, unsigned int saltlen, unsigned int c, const uint8_t *expect, unsigned int dkLen) {
	uint8_t out[64];

	if(dkLen > sizeof(out))
		return(0);
	if(mp_crypto_pbkdf2(hash, pw, pwlen, salt, saltlen, c, out, dkLen) != dkLen)
		return(0);
	return(memcmp(out, expect, dkLen) == 0);
}

int main(void) {
	uint8_t out[64];
	uint8_t held[32];
	static const uint8_t passnul[9] = { 'p', 'a', 's', 's', 0, 'w', 'o', 'r', 'd' };
	static const uint8_t saltnul[5] = { 's', 'a', 0, 'l', 't' };

	if(!match("SHA1", "password", 8, "salt", 4, 1, rfc6070_1, 20))
		return(host_fail("rfc6070-1"));
	if(!match("SHA1", "password", 8, "salt", 4, 2, rfc6070_2, 20))
		return(host_fail("rfc6070-2"));
	if(!match("SHA1", "password", 8, "salt", 4, 4096, rfc6070_3, 20))
		return(host_fail("rfc6070-3"));
	if(!match("SHA1", "passwordPASSWORDpassword", 24, "saltSALTsaltSALTsaltSALTsaltSALTsalt", 36, 4096, rfc6070_5, 25))
		return(host_fail("rfc6070-5"));
	if(!match("SHA1", passnul, 9, saltnul, 5, 4096, rfc6070_6, 16))
		return(host_fail("rfc6070-6"));

	if(!match("SHA256", "passwd", 6, "salt", 4, 1, rfc7914_1, 64))
		return(host_fail("rfc7914-1"));
#ifndef MP_CRYPTO_SCA
	/* 80000 iterations of masked HMAC is minutes on the host; the
	 * one-iteration vector already checks the SHA-256 path under SCA. */
	if(!match("SHA256", "Password", 8, "NaCl", 4, 80000, rfc7914_2, 64))
		return(host_fail("rfc7914-2"));
#endif

	/* last block truncated: first 20 of the 64-byte SHA-256 vector */
	if(!match("SHA256", "passwd", 6, "salt", 4, 1, rfc7914_1, 20))
		return(host_fail("sha256 trunc"));

	memset(held, 0xa5, sizeof(held));
	if(mp_crypto_pbkdf2("SHA256", "password", 8, "salt", 4, 0, held, 32) != 0 || held[0] != 0xa5)
		return(host_fail("iterations 0"));
	if(mp_crypto_pbkdf2("SHA256", "password", 8, "salt", 4, 1, held, 0) != 0 || held[0] != 0xa5)
		return(host_fail("dkLen 0"));
	if(mp_crypto_pbkdf2("SHA256", NULL, 8, "salt", 4, 1, held, 32) != 0 || held[0] != 0xa5)
		return(host_fail("password missing"));
	if(mp_crypto_pbkdf2("SHA256", "password", 8, NULL, 4, 1, held, 32) != 0 || held[0] != 0xa5)
		return(host_fail("salt missing"));
	if(mp_crypto_pbkdf2("SHA256", "password", 8, "salt", 4, 1, NULL, 32) != 0)
		return(host_fail("out missing"));
	if(mp_crypto_pbkdf2("SHA256", NULL, 0, NULL, 0, 1, out, 32) != 32)
		return(host_fail("empty password and salt"));
	if(mp_crypto_pbkdf2("SHA256", "password", 8, "salt", 4, 1, out, 255u * 32 + 1) != 0)
		return(host_fail("dkLen limit"));
	if(mp_crypto_pbkdf2("SHA1", "password", 8, "salt", 4, 16777216u, held, 20) != 0 || held[0] != 0xa5)
		return(host_fail("work max"));
	if(mp_crypto_pbkdf2("BLAKE2B", "password", 8, "salt", 4, 1, held, 32) != 0)
		return(host_fail("hash refused"));

#ifdef MP_CRYPTO_SCA
	{
		uint8_t s0[4], s1[4], d0[64], d1[64], open[64];
		unsigned int n;

		memset(held, 0xa5, sizeof(held));
		test_mask_entropy_fail = 1;
		if(mp_crypto_pbkdf2("SHA256", "password", 8, "salt", 4, 1, held, 32) != 0 || held[0] != 0xa5)
			return(host_fail("pbkdf2 entropy"));
		test_mask_entropy_fail = 0;
		if(!match("SHA256", "passwd", 6, "salt", 4, 1, rfc7914_1, 64))
			return(host_fail("pbkdf2 entropy recover"));
		if(mp_crypto_pbkdf2_shares("SHA256", "passwd", 6, (const uint8_t *)"salt", NULL, 4, 1, d0, d1, 64) != 64)
			return(host_fail("shares out"));
		for(n = 0; n < 64u; n++)
			open[n] = (uint8_t)(d0[n] ^ d1[n]);
		if(memcmp(open, rfc7914_1, 64) != 0)
			return(host_fail("shares unmask"));
		s1[0] = 0x11;
		s1[1] = 0x22;
		s1[2] = 0x33;
		s1[3] = 0x44;
		s0[0] = (uint8_t)('s' ^ s1[0]);
		s0[1] = (uint8_t)('a' ^ s1[1]);
		s0[2] = (uint8_t)('l' ^ s1[2]);
		s0[3] = (uint8_t)('t' ^ s1[3]);
		if(mp_crypto_pbkdf2_shares("SHA256", "passwd", 6, s0, s1, 4, 1, open, NULL, 64) != 64 || memcmp(open, rfc7914_1, 64) != 0)
			return(host_fail("shares salt"));
		if(mp_crypto_pbkdf2_wide_shares("SHA256", "passwd", 6, (const uint8_t *)"salt", NULL, 4, 1, d0, d1, 64) != 64)
			return(host_fail("wide shares"));
		for(n = 0; n < 64u; n++)
			open[n] = (uint8_t)(d0[n] ^ d1[n]);
		if(memcmp(open, rfc7914_1, 64) != 0)
			return(host_fail("wide shares unmask"));
	}
#endif
	host_report("pbkdf2");
	return(0);
}
