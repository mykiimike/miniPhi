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
 * The reference below is a second SM3: it keeps all 68 schedule words and
 * writes FF/GG with the specification's OR form. The library uses a 16-word
 * ring and the XOR form of those same functions. GM/T 0004 examples 1 and 2,
 * and the empty digest, are the published checks. A feed-forward addition
 * instead of XOR fails "abc".
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_SM3
#include <mp.h>
#include "../sm3.h"
#include <crypto/hash.h>
#include <crypto/selftest.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../sm3.c"
#include "../../index.c"
#include "../../../selftest/hash/sm3.c"

static int fail(const char *what) {
	fprintf(stderr, "sm3 %s\n", what);
	return(1);
}

static uint32_t ref_rol(uint32_t x, unsigned int n) {
	n &= 31u;
	if(!n)
		return(x);
	return((x << n) | (x >> (32u - n)));
}

static uint32_t ref_p0(uint32_t x) {
	return(x ^ ref_rol(x, 9) ^ ref_rol(x, 17));
}

static uint32_t ref_p1(uint32_t x) {
	return(x ^ ref_rol(x, 15) ^ ref_rol(x, 23));
}

static uint32_t ref_load(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void ref_store(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static void ref_block(uint32_t state[8], const uint8_t block[64]) {
	uint32_t w[68];
	uint32_t a, b, c, d, e, f, g, h;
	unsigned int j;

	for(j = 0; j < 16u; j++)
		w[j] = ref_load(block + j * 4u);
	for(j = 16; j < 68u; j++) {
		uint32_t x = w[j - 16u] ^ w[j - 9u] ^ ref_rol(w[j - 3u], 15);

		w[j] = ref_p1(x) ^ ref_rol(w[j - 13u], 7) ^ w[j - 6u];
	}
	a = state[0];
	b = state[1];
	c = state[2];
	d = state[3];
	e = state[4];
	f = state[5];
	g = state[6];
	h = state[7];
	for(j = 0; j < 64u; j++) {
		uint32_t tj = (j < 16u) ? 0x79cc4519u : 0x7a879d8au;
		uint32_t ff, gg, ss1, ss2, tt1, tt2;

		if(j < 16u) {
			ff = a ^ b ^ c;
			gg = e ^ f ^ g;
		}
		else {
			ff = (a & b) | (a & c) | (b & c);
			gg = (e & f) | (~e & g);
		}
		ss1 = ref_rol(ref_rol(a, 12) + e + ref_rol(tj, j), 7);
		ss2 = ss1 ^ ref_rol(a, 12);
		tt1 = ff + d + ss2 + (w[j] ^ w[j + 4u]);
		tt2 = gg + h + ss1 + w[j];
		d = c;
		c = ref_rol(b, 9);
		b = a;
		a = tt1;
		h = g;
		g = ref_rol(f, 19);
		f = e;
		e = ref_p0(tt2);
	}
	state[0] ^= a;
	state[1] ^= b;
	state[2] ^= c;
	state[3] ^= d;
	state[4] ^= e;
	state[5] ^= f;
	state[6] ^= g;
	state[7] ^= h;
}

static void ref_sm3(const uint8_t *msg, unsigned int n, uint8_t digest[32]) {
	uint32_t state[8] = {
		0x7380166f, 0x4914b2b9, 0x172442d7, 0xda8a0600,
		0xa96f30bc, 0x163138aa, 0xe38dee4d, 0xb0fb0e4e,
	};
	uint8_t block[64];
	uint64_t bits = (uint64_t)n << 3;
	unsigned int off = 0;
	unsigned int i;

	while(n - off >= 64u) {
		ref_block(state, msg + off);
		off += 64u;
	}
	memset(block, 0, sizeof(block));
	if(n > off)
		memcpy(block, msg + off, n - off);
	block[n - off] = 0x80;
	if(n - off > 55u) {
		ref_block(state, block);
		memset(block, 0, sizeof(block));
	}
	for(i = 0; i < 8u; i++)
		block[56u + i] = (uint8_t)(bits >> (56u - (i << 3)));
	ref_block(state, block);
	for(i = 0; i < 8u; i++)
		ref_store(digest + i * 4u, state[i]);
}

static int unhex(uint8_t *out, const char *hex) {
	unsigned int i, n = (unsigned int)strlen(hex);

	if(n != 64u)
		return(-1);
	for(i = 0; i < 32u; i++) {
		unsigned int v;

		if(sscanf(hex + i * 2u, "%2x", &v) != 1)
			return(-1);
		out[i] = (uint8_t)v;
	}
	return(0);
}

static int shot_is(const void *msg, unsigned int n, const char *hex) {
	uint8_t dig[32], ref[32], alt[32];

	if(unhex(ref, hex))
		return(fail("hex"));
	if(mp_crypto_sm3(msg, n, dig) != TRUE || memcmp(dig, ref, 32))
		return(fail("vector"));
	ref_sm3(msg, n, alt);
	if(memcmp(alt, ref, 32))
		return(fail("reference"));
	host_valid_n++;
	return(0);
}

static void wrap_init(void *c) {
	(void)mp_crypto_sm3_init(c);
}

static void wrap_update(void *c, const void *p, unsigned int n) {
	(void)mp_crypto_sm3_update(c, p, n);
}

static void wrap_final(void *c, uint8_t *d) {
	(void)mp_crypto_sm3_final(c, d);
}

static void wrap_shot(const void *p, unsigned int n, uint8_t *d) {
	(void)mp_crypto_sm3(p, n, d);
}

static int differential(void) {
	uint8_t msg[4096], dig[32], alt[32];
	unsigned int n, i;

	for(i = 0; i < sizeof(msg); i++)
		msg[i] = (uint8_t)(i * 17u + 3u);
	for(n = 0; n <= 256u; n++) {
		if(mp_crypto_sm3(msg, n, dig) != TRUE)
			return(fail("diff call"));
		ref_sm3(msg, n, alt);
		if(memcmp(dig, alt, 32))
			return(fail("diff"));
	}
	for(n = 1000; n <= 4096u; n += 1000u) {
		if(mp_crypto_sm3(msg, n, dig) != TRUE)
			return(fail("diff long"));
		ref_sm3(msg, n, alt);
		if(memcmp(dig, alt, 32))
			return(fail("diff long bytes"));
	}
	return(0);
}

static int negative(void) {
	mp_crypto_sm3_t ctx;
	uint8_t dig[32], canary[32];
	uint8_t abc[32];

	memset(canary, 0xa5, sizeof(canary));
	memcpy(dig, canary, sizeof(dig));
	if(mp_crypto_sm3_init(NULL) != FALSE)
		return(fail("init null"));
	if(mp_crypto_sm3_update(NULL, "a", 1) != FALSE)
		return(fail("update null"));
	if(mp_crypto_sm3_final(NULL, dig) != FALSE || dig[0] != 0xa5)
		return(fail("final null ctx"));
	if(mp_crypto_sm3(NULL, 1, dig) != FALSE || dig[0] != 0xa5)
		return(fail("shot null data"));
	if(mp_crypto_sm3("abc", 3, NULL) != FALSE)
		return(fail("shot null dig"));
	if(mp_crypto_sm3_init(&ctx) != TRUE)
		return(fail("init"));
	if(mp_crypto_sm3_update(&ctx, NULL, 1) != FALSE || ctx.dead)
		return(fail("null byte"));
	if(mp_crypto_sm3_update(&ctx, NULL, 0) != TRUE || ctx.dead)
		return(fail("empty update"));
	if(mp_crypto_sm3_update(&ctx, ctx.block, 4) != FALSE || ctx.dead)
		return(fail("overlap update"));
	if(mp_crypto_sm3_update(&ctx, "abc", 3) != TRUE)
		return(fail("abc update"));
	if(mp_crypto_sm3_final(&ctx, NULL) != FALSE || ctx.dead)
		return(fail("null digest"));
	if(mp_crypto_sm3_final(&ctx, ctx.block) != FALSE || ctx.dead)
		return(fail("overlap final"));
	if(mp_crypto_sm3_final(&ctx, dig) != TRUE || ctx.dead != 1)
		return(fail("final"));
	memcpy(abc, dig, 32);
	memcpy(dig, canary, 32);
	if(mp_crypto_sm3_final(&ctx, dig) != FALSE || dig[0] != 0xa5)
		return(fail("second final"));
	if(mp_crypto_sm3_update(&ctx, "a", 1) != FALSE)
		return(fail("update after final"));
	if(mp_crypto_sm3_init(&ctx) != TRUE)
		return(fail("reinit"));
	ctx.length = MP_CRYPTO_SM3_MAX_BYTES;
	if(mp_crypto_sm3_update(&ctx, "a", 1) != FALSE || !ctx.dead)
		return(fail("length"));
	memcpy(dig, canary, 32);
	if(mp_crypto_sm3_final(&ctx, dig) != FALSE || dig[0] != 0xa5)
		return(fail("length final"));
	if(mp_crypto_sm3("abc", 3, dig) != TRUE || memcmp(dig, abc, 32))
		return(fail("abc again"));
	dig[0] ^= 1;
	if(!memcmp(dig, abc, 32))
		return(fail("flip"));
	return(0);
}

#ifdef MP_CRYPTO_SCA

static int shares_of(const uint8_t *msg, unsigned int n, uint8_t dig[32]) {
	uint8_t s0[32], s1[32], m0[256], m1[256];
	unsigned int i;
	mp_crypto_sm3_t ctx;

	if(n > sizeof(m0))
		return(fail("shares size"));
	for(i = 0; i < n; i++) {
		m1[i] = (uint8_t)(0x5au + i * 3u);
		m0[i] = (uint8_t)(msg[i] ^ m1[i]);
	}
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("secret init"));
	if(mp_crypto_sm3_update_shares(&ctx, m0, m1, n) != TRUE)
		return(fail("shares update"));
	if(mp_crypto_sm3_final_shares(&ctx, s0, s1) != TRUE)
		return(fail("shares final"));
	for(i = 0; i < 32u; i++)
		dig[i] = (uint8_t)(s0[i] ^ s1[i]);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	return(0);
}

static int secret_is(const uint8_t *msg, unsigned int n) {
	uint8_t pub[32], sec[32], one[32], s0[32], s1[32];
	mp_crypto_sm3_t ctx;
	unsigned int i, off;

	if(mp_crypto_sm3(msg, n, pub) != TRUE)
		return(fail("secret pub"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("secret start"));
	if(mp_crypto_sm3_update_secret(&ctx, msg, n) != TRUE)
		return(fail("secret update"));
	if(mp_crypto_sm3_final(&ctx, sec) != TRUE || memcmp(sec, pub, 32) || !ctx.dead || ctx.state[0] || ctx.mask.h[0][0])
		return(fail("secret final"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("public-on-secret"));
	for(off = 0; off < n;) {
		unsigned int take = 7u;

		if(take > n - off)
			take = n - off;
		if(mp_crypto_sm3_update(&ctx, msg + off, take) != TRUE)
			return(fail("public chunks"));
		off += take;
	}
	if(n == 0 && mp_crypto_sm3_update(&ctx, NULL, 0) != TRUE)
		return(fail("zero secret update"));
	if(mp_crypto_sm3_final(&ctx, sec) != TRUE || memcmp(sec, pub, 32))
		return(fail("public-on-secret dig"));
	if(shares_of(msg, n, sec) || memcmp(sec, pub, 32))
		return(fail("shares dig"));
	if(mp_crypto_sm3_secret(msg, n, s0, s1) != TRUE)
		return(fail("secret shot"));
	for(i = 0; i < 32u; i++)
		one[i] = (uint8_t)(s0[i] ^ s1[i]);
	if(memcmp(one, pub, 32))
		return(fail("secret shot dig"));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	return(0);
}

static int mask_api(const uint8_t *msg, unsigned int n) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_sm3_mask_t m;
	uint8_t s0[32], s1[32], got[32], expect[32], empty[32];
	uint8_t a0[64], a1[64];
	unsigned int i;

	if(mp_crypto_sm3(NULL, 0, empty) != TRUE)
		return(fail("mask empty ref"));
	if(n && mp_crypto_sm3(msg, n, expect) != TRUE)
		return(fail("mask ref"));
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(fail("mask rng"));
	if(mp_crypto_sm3_mask_init(NULL) != FALSE)
		return(fail("mask init null"));
	if(mp_crypto_sm3_mask_init(&m) != TRUE)
		return(fail("mask init"));
	if(mp_crypto_sm3_mask_update(&m, &rng, NULL, NULL, 1) != FALSE)
		return(fail("mask null"));
	if(mp_crypto_sm3_mask_final(&m, &rng, s0, s1) != TRUE)
		return(fail("mask empty final"));
	for(i = 0; i < 32u; i++)
		got[i] = (uint8_t)(s0[i] ^ s1[i]);
	if(memcmp(got, empty, 32))
		return(fail("mask empty"));
	if(n && n <= sizeof(a0)) {
		if(mp_crypto_sm3_mask_init(&m) != TRUE)
			return(fail("mask reinit"));
		for(i = 0; i < n; i++) {
			a1[i] = (uint8_t)(0xa5u ^ (uint8_t)i);
			a0[i] = (uint8_t)(msg[i] ^ a1[i]);
		}
		if(mp_crypto_sm3_mask_refresh(&m, &rng) != TRUE)
			return(fail("mask refresh"));
		if(mp_crypto_sm3_mask_update(&m, &rng, a0, a1, n) != TRUE)
			return(fail("mask update"));
		if(mp_crypto_sm3_mask_final(&m, &rng, s0, s0) != FALSE)
			return(fail("mask overlap"));
		if(mp_crypto_sm3_mask_final(&m, &rng, s0, s1) != TRUE)
			return(fail("mask final"));
		for(i = 0; i < 32u; i++)
			got[i] = (uint8_t)(s0[i] ^ s1[i]);
		if(memcmp(got, expect, 32))
			return(fail("mask dig"));
	}
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	return(0);
}

static int sca_negative(void) {
	mp_crypto_sm3_t ctx;
	uint8_t dig[32], canary[32], s0[32], s1[32], both[64];
	uint8_t pub[32];
	const char *abc = "abc";

	memset(canary, 0xa5, sizeof(canary));
	if(mp_crypto_sm3(abc, 3, pub) != TRUE)
		return(fail("sca abc"));
	test_mask_entropy_fail = 1;
	if(mp_crypto_sm3_init_secret(&ctx) != FALSE || !ctx.dead)
		return(fail("entropy init"));
	memcpy(dig, canary, 32);
	test_mask_entropy_fail = 0;
	if(mp_crypto_sm3_final(&ctx, dig) != FALSE || dig[0] != 0xa5)
		return(fail("entropy init final"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("secret after entropy"));
	if(mp_crypto_sm3_update_secret(&ctx, abc, 2) != TRUE)
		return(fail("ab"));
	test_mask_entropy_fail = 1;
	if(mp_crypto_sm3_update_secret(&ctx, abc + 2, 1) != FALSE || ctx.dead)
		return(fail("entropy update"));
	if(mp_crypto_sm3_final(&ctx, dig) != FALSE || dig[0] != 0xa5 || ctx.dead)
		return(fail("entropy final"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_sm3_update_secret(&ctx, abc + 2, 1) != TRUE)
		return(fail("c after entropy"));
	if(mp_crypto_sm3_final(&ctx, dig) != TRUE || memcmp(dig, pub, 32))
		return(fail("abc after entropy"));
	test_mask_entropy_fail = 1;
	memcpy(s0, canary, 32);
	if(mp_crypto_sm3_secret(abc, 3, s0, s1) != FALSE || s0[0] != 0xa5)
		return(fail("entropy shot"));
	if(mp_crypto_sm3(abc, 3, dig) != TRUE || memcmp(dig, pub, 32))
		return(fail("public during entropy fail"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_sm3_init(&ctx) != TRUE)
		return(fail("plain init"));
	if(mp_crypto_sm3_update_secret(&ctx, abc, 3) != FALSE || !ctx.dead)
		return(fail("secret on plain"));
	memcpy(dig, canary, 32);
	if(mp_crypto_sm3_final(&ctx, dig) != FALSE || dig[0] != 0xa5)
		return(fail("plain killed"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("shares setup"));
	if(mp_crypto_sm3_update_shares(&ctx, (const uint8_t *)abc, NULL, 3) != FALSE || !ctx.dead)
		return(fail("one share"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("overlap shares"));
	if(mp_crypto_sm3_update_secret(&ctx, abc, 3) != TRUE)
		return(fail("overlap body"));
	memset(both, 0xa5, sizeof(both));
	if(mp_crypto_sm3_final_shares(&ctx, both, both + 16) != FALSE || !ctx.dead || both[0] != 0xa5)
		return(fail("overlap out"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("overlap reinit"));
	if(mp_crypto_sm3_update_secret(&ctx, abc, 3) != TRUE)
		return(fail("overlap body 2"));
	if(mp_crypto_sm3_final_shares(&ctx, ctx.block, s1) != FALSE || ctx.dead)
		return(fail("overlap ctx"));
	if(mp_crypto_sm3_final_shares(&ctx, NULL, s1) != FALSE || !ctx.dead)
		return(fail("missing share out"));
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(fail("input overlap"));
	if(mp_crypto_sm3_update_secret(&ctx, ctx.block, 4) != FALSE || ctx.dead)
		return(fail("secret overlap"));
	_sm3_kill(&ctx);
	return(0);
}

static int sca_tests(void) {
	static const unsigned int lens[] = { 0, 1, 3, 55, 56, 63, 64, 65, 80, 120, 200 };
	uint8_t msg[200];
	unsigned int i;

	for(i = 0; i < sizeof(msg); i++)
		msg[i] = (uint8_t)(i + 1u);
	for(i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
		if(secret_is(msg, lens[i]))
			return(1);
	}
	if(mask_api(msg, 0) || mask_api(msg, 3) || mask_api(msg, 60))
		return(1);
	return(sca_negative());
}

#endif

int main(void) {
	mp_crypto_sm3_t ctx;
	mp_crypto_hash_t hash;
	uint8_t result[MP_CRYPTO_SM3_SIZE], expected[MP_CRYPTO_SM3_SIZE];
	const char *abcd = "abcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabcd";

	if(mp_crypto_selftest_sm3() != YES || mp_crypto_sm3("abc", 3, expected) != TRUE ||
		mp_crypto_hash_init(&hash, "sm3") != TRUE || mp_crypto_hash_size(&hash) != sizeof(result))
		return(fail("generic init or self-test"));
	mp_crypto_hash_update(&hash, "a", 1);
	mp_crypto_hash_update(&hash, "bc", 2);
	if(mp_crypto_hash_digest(&hash, (uint8_t *)&hash.ctx) != 0 ||
		mp_crypto_hash_digest(&hash, result) != sizeof(result) ||
		memcmp(result, expected, sizeof(result)) != 0)
		return(fail("generic digest"));
	if(mp_crypto_hash_init(&hash, "SM3") != TRUE)
		return(fail("generic re-init"));
	mp_crypto_hash_update(&hash, "ab", 2);
	mp_crypto_hash_update(&hash, NULL, 1);
	if(mp_crypto_hash_digest(&hash, result) != 0 || memcmp(result, expected, sizeof(result)) != 0)
		return(fail("generic invalid update"));

	if(shot_is("", 0, "1ab21d8355cfa17f8e61194831e81a8f22bec8c728fefb747ed035eb5082aa2b"))
		return(1);
	if(shot_is("abc", 3, "66c7f0f462eeedd9d1f2d46bdc10e4e24167c4875cf2f7a2297da02b8f4ba8e0"))
		return(1);
	if(strlen(abcd) != 64u)
		return(fail("abcd length"));
	if(shot_is(abcd, 64, "debe9ff92275b8a138604889c18e5a4d6fdb70e5387e5765293dcba39c0c5732"))
		return(1);
	if(differential())
		return(1);
	if(negative())
		return(1);
	if(host_chunk("sm3", MP_CRYPTO_SM3_BLOCK, MP_CRYPTO_SM3_SIZE, &ctx, wrap_init, wrap_update, wrap_final, wrap_shot))
		return(1);
#ifdef MP_CRYPTO_SCA
	if(sca_tests())
		return(1);
#endif
	host_report("sm3");
	return(0);
}
