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

/* Host check of masked SHA-256/384/512/SHA-1 against the plain hashes.
 * Always built with MP_CRYPTO_SCA, whatever the pass. Public input uses
 * in1 NULL; masked input is a fresh sharing of the same bytes. */

#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#define SUPPORT_COMMON_CRYPTO_HASH_SHA1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#include <mp.h>
#include <crypto/sha1.h>
#include <crypto/sha256.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../hash/sha1/sha1.c"
#include "../../hash/sha256/sha256.c"
#undef ROR
#include "../../hash/sha512/sha512.c"
#undef ROR
#include "../../hash/sha384/sha384.c"

static int fail(const char *what) {
	fprintf(stderr, "sha2: %s\n", what);
	return(1);
}

static int match(const uint8_t *a0, const uint8_t *a1, const uint8_t *expect, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		if((uint8_t)(a0[i] ^ a1[i]) != expect[i])
			return(0);
	}
	return(1);
}

static void share(mp_crypto_mask_rng_t *rng, uint8_t *s0, uint8_t *s1, const uint8_t *m, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint8_t r = (uint8_t)mp_crypto_mask_word(rng);

		s0[i] = (uint8_t)(m[i] ^ r);
		s1[i] = r;
	}
}

static int check256(mp_crypto_mask_rng_t *rng, const uint8_t *msg, unsigned int len) {
	uint8_t expect[32], o0[32], o1[32], s0[320], s1[320];
	mp_crypto_mask_sha256_t ctx;
	unsigned int mid;

	if(len > sizeof(s0))
		return(fail("sha256 len"));
	mp_crypto_sha256(msg, len, expect);
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, rng, msg, NULL, len);
	mp_crypto_mask_sha256_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, 32))
		return(fail("sha256 public"));
	mid = len / 2u;
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, rng, msg, NULL, mid);
	mp_crypto_mask_sha256_update(&ctx, rng, msg + mid, NULL, len - mid);
	mp_crypto_mask_sha256_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, 32))
		return(fail("sha256 split"));
	if(len > 1u) {
		mp_crypto_mask_sha256_init(&ctx);
		mp_crypto_mask_sha256_update(&ctx, rng, msg, NULL, 1);
		mp_crypto_mask_sha256_update(&ctx, rng, msg + 1, NULL, len - 1u);
		mp_crypto_mask_sha256_final(&ctx, rng, o0, o1);
		if(!match(o0, o1, expect, 32))
			return(fail("sha256 split1"));
	}
	share(rng, s0, s1, msg, len);
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, rng, s0, s1, len);
	mp_crypto_mask_sha256_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, 32))
		return(fail("sha256 masked"));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	return(0);
}

static int check1(mp_crypto_mask_rng_t *rng, const uint8_t *msg, unsigned int len) {
	uint8_t expect[20], o0[20], o1[20], s0[320], s1[320];
	mp_crypto_mask_sha1_t ctx;
	unsigned int mid;

	if(len > sizeof(s0))
		return(fail("sha1 len"));
	mp_crypto_sha1(msg, len, expect);
	mp_crypto_mask_sha1_init(&ctx);
	mp_crypto_mask_sha1_update(&ctx, rng, msg, NULL, len);
	mp_crypto_mask_sha1_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, 20))
		return(fail("sha1 public"));
	mid = len / 2u;
	mp_crypto_mask_sha1_init(&ctx);
	mp_crypto_mask_sha1_update(&ctx, rng, msg, NULL, mid);
	mp_crypto_mask_sha1_update(&ctx, rng, msg + mid, NULL, len - mid);
	mp_crypto_mask_sha1_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, 20))
		return(fail("sha1 split"));
	share(rng, s0, s1, msg, len);
	mp_crypto_mask_sha1_init(&ctx);
	mp_crypto_mask_sha1_update(&ctx, rng, len ? s0 : NULL, len ? s1 : NULL, len);
	mp_crypto_mask_sha1_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, 20))
		return(fail("sha1 masked"));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	return(0);
}

static int check512(mp_crypto_mask_rng_t *rng, const uint8_t *msg, unsigned int len, unsigned int outlen) {
	uint8_t expect[64], o0[64], o1[64], s0[320], s1[320];
	mp_crypto_mask_sha512_t ctx;
	unsigned int mid;

	if(len > sizeof(s0))
		return(fail("sha512 len"));
	if(outlen == 48u)
		mp_crypto_sha384(msg, len, expect);
	else
		mp_crypto_sha512(msg, len, expect);
	mp_crypto_mask_sha512_init(&ctx, outlen);
	mp_crypto_mask_sha512_update(&ctx, rng, msg, NULL, len);
	mp_crypto_mask_sha512_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, outlen))
		return(fail(outlen == 48u ? "sha384 public" : "sha512 public"));
	mid = len / 2u;
	mp_crypto_mask_sha512_init(&ctx, outlen);
	mp_crypto_mask_sha512_update(&ctx, rng, msg, NULL, mid);
	mp_crypto_mask_sha512_update(&ctx, rng, msg + mid, NULL, len - mid);
	mp_crypto_mask_sha512_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, outlen))
		return(fail(outlen == 48u ? "sha384 split" : "sha512 split"));
	share(rng, s0, s1, msg, len);
	mp_crypto_mask_sha512_init(&ctx, outlen);
	mp_crypto_mask_sha512_update(&ctx, rng, len ? s0 : NULL, len ? s1 : NULL, len);
	mp_crypto_mask_sha512_final(&ctx, rng, o0, o1);
	if(!match(o0, o1, expect, outlen))
		return(fail(outlen == 48u ? "sha384 masked" : "sha512 masked"));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	return(0);
}

static double _secs(void) {
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return((double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
}

static void time_one(const char *name, void (*masked)(void), void (*plain)(void)) {
	double t0, a, b;
	unsigned int i, n = 1, m;

	do {
		n *= 2u;
		t0 = _secs();
		for(i = 0; i < n; i++)
			masked();
		a = _secs() - t0;
	} while(a < 0.05 && n < 100000u);
	m = n * 200u;
	t0 = _secs();
	for(i = 0; i < m; i++)
		plain();
	b = _secs() - t0;
	if(b < 1e-9)
		b = 1e-9;
	fprintf(stderr, "cost %s masked %.1fus plain %.2fus factor %.0f\n",
		name, 1e6 * a / n, 1e6 * b / m, (a / n) / (b / m));
}

static uint8_t _time_msg[128];
static volatile uint8_t _time_sink;

static void _keep(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		_time_sink = (uint8_t)(_time_sink ^ p[i]);
}

static void time_sha256_m(void) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha256_t ctx;
	uint8_t o0[32], o1[32];

	mp_crypto_mask_start(&rng);
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, &rng, _time_msg, NULL, 64);
	mp_crypto_mask_sha256_final(&ctx, &rng, o0, o1);
	mp_crypto_mask_stop(&rng);
	_keep(o0, 32);
	_keep(o1, 32);
}

static void time_sha256_p(void) {
	uint8_t d[32];

	mp_crypto_sha256(_time_msg, 64, d);
	_keep(d, 32);
}

static void time_sha512_m(void) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha512_t ctx;
	uint8_t o0[64], o1[64];

	mp_crypto_mask_start(&rng);
	mp_crypto_mask_sha512_init(&ctx, 64);
	mp_crypto_mask_sha512_update(&ctx, &rng, _time_msg, NULL, 128);
	mp_crypto_mask_sha512_final(&ctx, &rng, o0, o1);
	mp_crypto_mask_stop(&rng);
	_keep(o0, 64);
	_keep(o1, 64);
}

static void time_sha512_p(void) {
	uint8_t d[64];

	mp_crypto_sha512(_time_msg, 128, d);
	_keep(d, 64);
}

int main(void) {
	mp_crypto_mask_rng_t rng;
	uint8_t msg[320];
	unsigned int lens[] = { 0, 1, 55, 56, 63, 64, 65, 119, 128, 129, 200, 255 };
	unsigned int i, n;
	uint32_t x = 0xC0FFEEu;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(fail("start"));
	for(n = 0; n < sizeof(msg); n++) {
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		msg[n] = (uint8_t)x;
	}
	for(i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
		if(check256(&rng, msg, lens[i]))
			return(1);
		if(check1(&rng, msg, lens[i]))
			return(1);
		if(check512(&rng, msg, lens[i], 64))
			return(1);
		if(check512(&rng, msg, lens[i], 48))
			return(1);
	}
	for(i = 0; i < 8; i++) {
		unsigned int len = (unsigned int)(mp_crypto_mask_word(&rng) % 300u);

		if(check256(&rng, msg, len))
			return(1);
		if(check1(&rng, msg, len))
			return(1);
		if(check512(&rng, msg, len, 64))
			return(1);
		if(check512(&rng, msg, len, 48))
			return(1);
	}
	mp_crypto_mask_stop(&rng);
	memcpy(_time_msg, msg, sizeof(_time_msg));
	time_one("sha256-block", time_sha256_m, time_sha256_p);
	time_one("sha512-block", time_sha512_m, time_sha512_p);
	printf("sha2 ok\n");
	return(0);
}
