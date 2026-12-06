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

/* Host leakage test. Not linked into the firmware.
 * Masked PRF, SK.seed fixed or random, public ADRS random.
 * WOTS_PRF and FORS_PRF. Build with -DMP_CRYPTO_SCA=1 -DMP_CRYPTO_MASK_TVLA. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_SLH_DETERMINISTIC
#define SUPPORT_COMMON_CRYPTO_SIGN_SLH
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/slh.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../slh.c"
#pragma GCC diagnostic pop

/* Both families in one program, each one masked SHA-256. Stay under a minute. */
#define _TVLA_TRACES 8000

static uint8_t _fixed[MP_CRYPTO_SLH_N];
static uint32_t _rngs = 0xC0FFEEu;

static uint32_t _rand(void) {
	uint32_t x = _rngs;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	_rngs = x;
	return(x);
}

static void _rnd(void *out, size_t len) {
	uint8_t *p = out;
	size_t i;

	for(i = 0; i < len; i++)
		p[i] = (uint8_t)_rand();
}

/* fixed selects SK.seed. ADRS and PK.seed are public and fresh either way.
 * ctx is the ADRS type: WOTS_PRF or FORS_PRF. */
static void _op(int fixed, void *ctx) {
	const unsigned int type = *(const unsigned int *)ctx;
	uint8_t sk[MP_CRYPTO_SLH_N], pk[MP_CRYPTO_SLH_N], out[MP_CRYPTO_SLH_N];
	mp_crypto_slh_adrs_t adrs;

	if(fixed)
		memcpy(sk, _fixed, sizeof(sk));
	else
		_rnd(sk, sizeof(sk));
	_rnd(pk, sizeof(pk));
	_rnd(adrs.b, sizeof(adrs.b));
	adrs.b[16] = 0;
	adrs.b[17] = 0;
	adrs.b[18] = 0;
	adrs.b[19] = (uint8_t)type;
	if(_slh_sca_open(sk, NULL) == TRUE) {
		slh_prf(out, pk, sk, &adrs);
		_slh_sca_close();
	}
	mp_crypto_wipe(sk, sizeof(sk));
	mp_crypto_wipe(out, sizeof(out));
}

int main(void) {
	unsigned int family;

	memset(_fixed, 0x3c, sizeof(_fixed));
	family = MP_CRYPTO_SLH_ADRS_WOTS_PRF;
	if(tvla_check("slh-prf-wots", _op, &family, _TVLA_TRACES))
		return(1);
	family = MP_CRYPTO_SLH_ADRS_FORS_PRF;
	if(tvla_check("slh-prf-fors", _op, &family, _TVLA_TRACES))
		return(1);
	return(0);
}
