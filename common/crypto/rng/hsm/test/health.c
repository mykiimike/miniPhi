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

/* Host test of the HSM health tests against a simulated block: uniform
 * bytes pass, a biased block trips the proportion test, a run trips the
 * repetition test, a stuck block latches off. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG_HSM
#define MP_ARCH_HSM
#include <mp.h>
#include <crypto/ct.h>
#include <crypto/hsm.h>
#include <hostcrypto.h>

static int printed;

void test_printk(const char *fmt, ...) {
	(void)fmt;
	printed++;
}

enum { UNIFORM, BIASED, RUN, STUCK, REFUSE };
static int mode;
static uint32_t state = 0x9E3779B9u;

static uint8_t _next(void) {
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return((uint8_t)(state >> 24));
}

mp_bool_t mp_arch_hsm_entropy(void *out, unsigned int size) {
	uint8_t *b = out;
	unsigned int i;

	if(mode == REFUSE)
		return(NO);
	for(i = 0; i < size; i++) {
		uint8_t x = _next();

		if(mode == BIASED)
			b[i] = (x < 179) ? 0x55 : _next();
		else if(mode == STUCK)
			b[i] = 0xA7;
		else
			b[i] = x;
	}
	if(mode == RUN && size > 30)
		memset(b + 5, 0x3C, 21);
	return(YES);
}

#include "../../../ct/ct.c"
#include "../hsm.c"

static int _all(const uint8_t *b, unsigned int n, uint8_t v) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(b[i] != v)
			return(0);
	return(1);
}

int main(void) {
	uint8_t buf[64];
	int i, refused;

	mode = UNIFORM;
	for(i = 0; i < 20000; i++)
		if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
			return(host_fail("hsm uniform refused"));
	if(_all(buf, sizeof(buf), 0))
		return(host_fail("hsm uniform zero"));

	/* one byte in 0.7 is 0x55: above the 311 / 512 cutoff */
	mode = BIASED;
	refused = 0;
	for(i = 0; i < 64 && !refused; i++)
		if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
			refused = 1;
	if(!refused || !_all(buf, sizeof(buf), 0))
		return(host_fail("hsm biased"));

	mode = UNIFORM;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
		return(host_fail("hsm recovers"));

	mode = RUN;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE || !_all(buf, sizeof(buf), 0))
		return(host_fail("hsm run of 21"));
	mode = UNIFORM;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
		return(host_fail("hsm recovers after run"));

	mode = REFUSE;
	memset(buf, 0xEE, sizeof(buf));
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE || !_all(buf, sizeof(buf), 0))
		return(host_fail("hsm refuse"));

	mode = STUCK;
	printed = 0;
	for(i = 0; i < 3; i++)
		if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE)
			return(host_fail("hsm stuck"));
	if(printed != 1)
		return(host_fail("hsm latch message"));
	mode = UNIFORM;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE)
		return(host_fail("hsm latched"));
	return(0);
}
