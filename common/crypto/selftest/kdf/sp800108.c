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

#if defined(MP_CRYPTO_SELFTEST_SP800108) && defined(SUPPORT_COMMON_CRYPTO_KDF_SP800108) && defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC) && defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)

#include <crypto/selftest.h>
#include <string.h>

/* NIST CAVP CAVS 14.4 KDFCTR_gen.rsp
 * [PRF=HMAC_SHA256][CTRLOCATION=BEFORE_FIXED][RLEN=8_BITS]
 * COUNT=0 L=128. flags 0, empty label, context = FixedInputData. */

static const uint8_t _ki[32] = {
	0x3e, 0xdc, 0x6b, 0x5b, 0x8f, 0x7a, 0xad, 0xbd,
	0x71, 0x37, 0x32, 0xb4, 0x82, 0xb8, 0xf9, 0x79,
	0x28, 0x6e, 0x1e, 0xa3, 0xb8, 0xf8, 0xf9, 0x9c,
	0x30, 0xc8, 0x84, 0xcf, 0xe3, 0x34, 0x9b, 0x83,
};
static const uint8_t _fixed[60] = {
	0x98, 0xe9, 0x98, 0x8b, 0xb4, 0xcc, 0x8b, 0x34,
	0xd7, 0x92, 0x2e, 0x1c, 0x68, 0xad, 0x69, 0x2b,
	0xa2, 0xa1, 0xd9, 0xae, 0x15, 0x14, 0x95, 0x71,
	0x67, 0x5f, 0x17, 0xa7, 0x7a, 0xd4, 0x9e, 0x80,
	0xc8, 0xd2, 0xa8, 0x5e, 0x83, 0x1a, 0x26, 0x44,
	0x5b, 0x1f, 0x0f, 0xf4, 0x4d, 0x70, 0x84, 0xa1,
	0x72, 0x06, 0xb4, 0x89, 0x6c, 0x81, 0x12, 0xda,
	0xad, 0x18, 0x60, 0x5a,
};
static const uint8_t _ko[16] = {
	0x6c, 0x03, 0x76, 0x52, 0x99, 0x06, 0x74, 0xa0,
	0x78, 0x44, 0x73, 0x2d, 0x0a, 0xd9, 0x85, 0xf9,
};

mp_bool_t mp_crypto_selftest_sp800108(void) {
	uint8_t out[16];
	unsigned int n;
	mp_bool_t ok = NO;

	n = mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, _ki, 32, NULL, 0, _fixed, 60, NULL, 0, out, 16);
	if(n != 16 || mp_crypto_selftest_equal(out, _ko, 16) != YES)
		goto done;
	ok = YES;
done:
	mp_crypto_wipe(out, sizeof(out));
	return(ok);
}

#endif
