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
 * One LM-OTS chain step on the masked hash, starting from the shared x[i].
 * The step output is not opened. SEED is fixed or random; I, q and i are public.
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
/* The crypto lock reads the task ceiling. */
#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_LMS
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/lms.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#include "../../../lock/lock.c"
#include "../lms.c"

/* Seed derivation plus one chain step. Stay under a minute. */
#define _TVLA_TRACES 4000

static uint8_t _fixed[32];
static uint32_t _rngs = 0xA5A5u;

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
	uint8_t seed[32], I[16], raw[8];
	uint8_t x0[32], x1[32], y0[32], y1[32];
	uint32_t q;
	unsigned int i;

	(void)ctx;
	if(fixed)
		memcpy(seed, _fixed, sizeof(seed));
	else
		_rnd(seed, sizeof(seed));
	_rnd(I, sizeof(I));
	_rnd(raw, sizeof(raw));
	q = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) | ((uint32_t)raw[2] << 16) | ((uint32_t)raw[3] << 24);
	i = raw[4];
	{
		unsigned int slot;
		mp_crypto_lock_t key;
		struct _lms_ws *ws;

		key = mp_crypto_pool_take(&_lms_pool, &slot);
		ws = &_lms_ws[slot];
		if(_sca_begin(ws, I, seed) == TRUE) {
			_lmots_x_shares(ws, x0, x1, q, i);
			_chain_m(ws, y0, y1, x0, x1, 0, 1, I, q, i);
			_sca_end(ws);
		}
		mp_crypto_pool_give(&_lms_pool, slot, key);
	}
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
}

int main(void) {
	memset(_fixed, 0x11, sizeof(_fixed));
	if(tvla_check("lms-chain-step", _op, NULL, _TVLA_TRACES))
		return(1);
	return(0);
}
