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
 * One WOTS+ chain step on the masked hash, starting from PRF shares.
 * The step output is not opened. SK.seed is fixed or random.
 * Build with -DMP_CRYPTO_SCA=1 -DMP_CRYPTO_MASK_TVLA. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_SCA_HASHSIG
#define MP_CRYPTO_SCA_HASHSIG 1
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

/* PRF plus one chain step, two masked SHA-256. Stay under a minute. */
#define _TVLA_TRACES 4000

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

static void _op(int fixed, void *ctx) {
	uint8_t sk[MP_CRYPTO_SLH_N], pk[MP_CRYPTO_SLH_N];
	uint8_t a0[MP_CRYPTO_SLH_N], a1[MP_CRYPTO_SLH_N];
	uint8_t c0[MP_CRYPTO_SLH_N], c1[MP_CRYPTO_SLH_N];
	mp_crypto_slh_adrs_t adrs, step;

	(void)ctx;
	if(fixed)
		memcpy(sk, _fixed, sizeof(sk));
	else
		_rnd(sk, sizeof(sk));
	_rnd(pk, sizeof(pk));
	_rnd(adrs.b, sizeof(adrs.b));
	adrs.b[16] = 0;
	adrs.b[17] = 0;
	adrs.b[18] = 0;
	adrs.b[19] = MP_CRYPTO_SLH_ADRS_WOTS_PRF;
	step = adrs;
	step.b[19] = MP_CRYPTO_SLH_ADRS_WOTS_HASH;
	if(_slh_sca_open(sk, NULL) == TRUE) {
		_slh_prf_shares(a0, a1, pk, &adrs);
		slh_chain_m(c0, c1, a0, a1, 0, 1, pk, &step);
		_slh_sca_close();
	}
	mp_crypto_wipe(sk, sizeof(sk));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(c0, sizeof(c0));
	mp_crypto_wipe(c1, sizeof(c1));
}

int main(void) {
	memset(_fixed, 0x3c, sizeof(_fixed));
	if(tvla_check("slh-wots-step", _op, NULL, _TVLA_TRACES))
		return(1);
	return(0);
}
