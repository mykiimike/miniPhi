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

#if defined(MP_CRYPTO_SELFTEST_ARGON2) && defined(SUPPORT_COMMON_CRYPTO_KDF_ARGON2)

#include <crypto/selftest.h>
#include <crypto/argon2.h>
#include <string.h>

/*
 * Argon2i, password "password", salt "somesalt", t=1, m=8, p=1, 32-byte tag.
 * The buffer below is only in the image when this switch is on. Plain
 * parameters need about 12 KiB; the masked matrix needs about 25 KiB.
 */

static const uint8_t _tag[32] = {
	0xcb, 0xf2, 0xbc, 0xe4, 0x7e, 0x6d, 0x23, 0x99, 0x96, 0x26, 0x14, 0x3f, 0xab, 0xc5, 0xdb, 0x69,
	0x16, 0x47, 0x43, 0xee, 0x00, 0x0d, 0xdd, 0x3f, 0x88, 0x95, 0xa6, 0xf8, 0x2c, 0xfb, 0x9a, 0x6e,
};

static uint8_t _ws[40 * 1024];

mp_bool_t mp_crypto_selftest_argon2(void) {
	mp_crypto_argon2_param_t par;
	uint8_t tag[32];
	size_t bytes, align;
	mp_bool_t ok;

	memset(&par, 0, sizeof(par));
	par.m = 8;
	par.t = 1;
	par.p = 1;
	par.version = MP_CRYPTO_ARGON2_VERSION;
	par.type = MP_CRYPTO_ARGON2_I;
	if(mp_crypto_argon2_workspace(&par, 32, &bytes, &align) != TRUE || bytes > sizeof(_ws))
		return(NO);
	if(mp_crypto_argon2(&par, "password", 8, "somesalt", 8, NULL, 0, NULL, 0, _ws, bytes, tag, 32, NULL, NULL) != TRUE) {
		memset(tag, 0, sizeof(tag));
		return(NO);
	}
	ok = mp_crypto_selftest_equal(tag, _tag, 32);
	memset(tag, 0, sizeof(tag));
	return(ok);
}

#endif
