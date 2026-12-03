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

/* Host check of the masked Keccak sponge against hash/shake. Always
 * built with MP_CRYPTO_SCA, whatever the pass. */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../hash/shake/shake.c"

static volatile uint8_t _sink;
static uint32_t _xs = 0x12345678u;

static int fail(const char *what) {
	fprintf(stderr, "keccak: %s\n", what);
	return(1);
}

static uint32_t rnd(void) {
	_xs ^= _xs << 13;
	_xs ^= _xs >> 17;
	_xs ^= _xs << 5;
	return(_xs);
}

static int from_hex(uint8_t *out, const char *hex) {
	size_t n = 0;

	while(hex[0] && hex[1]) {
		int hi = hex[0] <= '9' ? hex[0] - '0' : hex[0] - 'a' + 10;
		int lo = hex[1] <= '9' ? hex[1] - '0' : hex[1] - 'a' + 10;

		out[n++] = (uint8_t)((hi << 4) | lo);
		hex += 2;
	}
	return((int)n);
}

static void reference(unsigned int rate, uint8_t pad, const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen) {
	mp_crypto_keccak_t k;

	mp_crypto_keccak_init(&k, rate, pad);
	if(inlen)
		mp_crypto_keccak_absorb(&k, in, (unsigned int)inlen);
	mp_crypto_keccak_pad(&k);
	if(outlen)
		mp_crypto_keccak_squeeze(&k, out, (unsigned int)outlen);
	mp_crypto_wipe(&k, sizeof(k));
}

static int shares_ok(const char *what, const uint8_t *out0, const uint8_t *out1, const uint8_t *ref, size_t n) {
	size_t i;

	for(i = 0; i < n; i++) {
		if((uint8_t)(out0[i] ^ out1[i]) != ref[i]) {
			fprintf(stderr, "keccak: %s byte %zu got %02x ref %02x\n",
				what, i, (unsigned)(out0[i] ^ out1[i]), ref[i]);
			return(1);
		}
	}
	/* A short output can collide with one share by chance. */
	if(n >= 8 && (memcmp(out0, ref, n) == 0 || memcmp(out1, ref, n) == 0)) {
		fprintf(stderr, "keccak: %s share matches the reference alone\n", what);
		return(1);
	}
	return(0);
}

static void split_msg(mp_crypto_mask_rng_t *rng, uint8_t *s0, uint8_t *s1, const uint8_t *msg, size_t n) {
	size_t i;

	for(i = 0; i < n; i++) {
		s1[i] = (uint8_t)mp_crypto_mask_word(rng);
		s0[i] = (uint8_t)(msg[i] ^ s1[i]);
	}
}

static size_t chunk_of(unsigned int idx, size_t left, unsigned int rate) {
	size_t n;

	switch(idx % 5u) {
	case 0: n = 1; break;
	case 1: n = 7; break;
	case 2: n = rate > 1u ? (size_t)rate - 1u : 1u; break;
	case 3: n = rate; break;
	default: n = (size_t)rate + 3u; break;
	}
	if(n > left || n == 0)
		n = left;
	return(n);
}

static int run_one(mp_crypto_mask_rng_t *rng, const char *what, unsigned int rate, uint8_t pad,
	const uint8_t *msg, size_t inlen, size_t outlen, int masked, int split) {
	uint8_t s0[600], s1[600], o0[600], o1[600], ref[600];
	mp_crypto_mask_keccak_t ctx;
	const uint8_t *in0;
	const uint8_t *in1;
	size_t off, n;
	unsigned int idx;

	if(inlen > sizeof(s0) || outlen > sizeof(o0))
		return(fail("length"));
	reference(rate, pad, msg, inlen, ref, outlen);
	if(masked && inlen) {
		split_msg(rng, s0, s1, msg, inlen);
		in0 = s0;
		in1 = s1;
	} else {
		in0 = msg;
		in1 = NULL;
	}
	mp_crypto_mask_keccak_init(&ctx, rate, pad);
	if(!split) {
		mp_crypto_mask_keccak_absorb(&ctx, rng, inlen ? in0 : (const uint8_t *)"", in1, inlen);
		mp_crypto_mask_keccak_squeeze(&ctx, rng, o0, o1, outlen);
	} else {
		off = 0;
		idx = 0;
		mp_crypto_mask_keccak_absorb(&ctx, rng, in0, in1, 0);
		while(off < inlen) {
			n = chunk_of(idx++, inlen - off, rate);
			mp_crypto_mask_keccak_absorb(&ctx, rng, in0 + off, in1 ? in1 + off : NULL, n);
			off += n;
		}
		off = 0;
		idx = 0;
		mp_crypto_mask_keccak_squeeze(&ctx, rng, o0, o1, 0);
		while(off < outlen) {
			n = chunk_of(idx++, outlen - off, rate);
			mp_crypto_mask_keccak_squeeze(&ctx, rng, o0 + off, o1 + off, n);
			off += n;
		}
	}
	mp_crypto_mask_keccak_wipe(&ctx);
	if(shares_ok(what, o0, o1, ref, outlen))
		return(1);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	return(0);
}

static const struct {
	const char *name;
	unsigned int rate;
	uint8_t pad;
} _modes[] = {
	{ "SHAKE128", 168, 0x1F },
	{ "SHAKE256", 136, 0x1F },
	{ "SHA3-256", 136, 0x06 },
	{ "SHA3-512", 72, 0x06 },
};

static int nist(mp_crypto_mask_rng_t *rng) {
	static const struct {
		const char *name;
		unsigned int rate;
		uint8_t pad;
		const char *msg;
		const char *hex;
	} v[] = {
		{ "SHA3-256 empty", 136, 0x06, "",
		  "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a" },
		{ "SHA3-256 abc", 136, 0x06, "abc",
		  "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532" },
		{ "SHA3-512 empty", 72, 0x06, "",
		  "a69f73cca23a9ac5c8b567dc185a756e97c982164fe25859e0d1dcc1475c80a615b2123af1f5f94c11e3e9402c3ac558f500199d95b6d3e301758586281dcd26" },
		{ "SHAKE128 empty", 168, 0x1F, "",
		  "7f9c2ba4e88f827d616045507605853ed73b8093f6efbc88eb1a6eacfa66ef26" },
		{ "SHAKE128 abc", 168, 0x1F, "abc",
		  "5881092dd818bf5cf8a3ddb793fbcba74097d5c526a6d35f97b83351940f2cc8" },
		{ "SHAKE256 empty", 136, 0x1F, "",
		  "46b9dd2b0ba88d13233b3feb743eeb243fcd52ea62b81b82b50c27646ed5762fd75dc4ddd8c0f200cb05019d67b592f6fc821c49479ab48640292eacb3b7c4be" },
		{ "SHAKE256 abc", 136, 0x1F, "abc",
		  "483366601360a8771c6863080cc4114d8db44530f8f1e1ee4f94ea37e78b5739" },
	};
	unsigned int i;

	for(i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
		uint8_t expect[64], what_buf[64];
		int n = from_hex(expect, v[i].hex);
		size_t mlen = strlen(v[i].msg);
		char what[64];

		if(n < 8)
			return(fail("vector"));
		reference(v[i].rate, v[i].pad, (const uint8_t *)v[i].msg, mlen, what_buf, (size_t)n);
		if(memcmp(what_buf, expect, (size_t)n) != 0)
			return(fail(v[i].name));
		snprintf(what, sizeof(what), "%s public", v[i].name);
		if(run_one(rng, what, v[i].rate, v[i].pad, (const uint8_t *)v[i].msg, mlen, (size_t)n, 0, 0))
			return(1);
		snprintf(what, sizeof(what), "%s masked", v[i].name);
		if(run_one(rng, what, v[i].rate, v[i].pad, (const uint8_t *)v[i].msg, mlen, (size_t)n, 1, 0))
			return(1);
	}
	return(0);
}

static int sweep(mp_crypto_mask_rng_t *rng) {
	uint8_t msg[600];
	unsigned int m, k, masked, split, t;
	size_t i;

	for(i = 0; i < sizeof(msg); i++)
		msg[i] = (uint8_t)rnd();
	for(m = 0; m < sizeof(_modes) / sizeof(_modes[0]); m++) {
		unsigned int rate = _modes[m].rate;
		size_t lens[8];
		size_t outs[6];

		lens[0] = 0;
		lens[1] = 1;
		lens[2] = rate - 1u;
		lens[3] = rate;
		lens[4] = rate + 1u;
		lens[5] = (size_t)rate * 2u;
		lens[6] = (size_t)rate * 2u + 1u;
		lens[7] = 600;
		outs[0] = 0;
		outs[1] = 1;
		outs[2] = 32;
		outs[3] = 64;
		outs[4] = rate;
		outs[5] = 600;
		for(masked = 0; masked < 2; masked++) {
			for(k = 0; k < 8; k++) {
				unsigned int o;

				for(o = 0; o < 6; o++) {
					char what[96];

					snprintf(what, sizeof(what), "%s in %zu out %zu %s",
						_modes[m].name, lens[k], outs[o],
						masked ? "masked" : "public");
					if(run_one(rng, what, rate, _modes[m].pad, msg, lens[k], outs[o], (int)masked, 0))
						return(1);
				}
			}
			for(split = 0; split < 2; split++) {
				char what[96];
				size_t inlen = split ? (size_t)rate + 5u : (size_t)600;
				size_t outlen = split ? (size_t)rate + 9u : (size_t)600;

				snprintf(what, sizeof(what), "%s in %zu out %zu %s split",
					_modes[m].name, inlen, outlen, masked ? "masked" : "public");
				if(run_one(rng, what, rate, _modes[m].pad, msg, inlen, outlen, (int)masked, 1))
					return(1);
			}
		}
		for(t = 0; t < 8; t++) {
			size_t inlen = rnd() % 601u;
			size_t outlen = rnd() % 601u;
			char what[96];

			snprintf(what, sizeof(what), "%s random in %zu out %zu %s",
				_modes[m].name, inlen, outlen, (t & 1u) ? "masked" : "public");
			if(run_one(rng, what, rate, _modes[m].pad, msg, inlen, outlen, t & 1, 0))
				return(1);
		}
	}
	return(0);
}

/* squeeze(0) pads, and the following bytes match one squeeze of the same length. */
static int squeeze_zero(mp_crypto_mask_rng_t *rng) {
	uint8_t msg[40], a0[64], a1[64], b0[64], b1[64];
	mp_crypto_mask_keccak_t ca, cb;
	size_t i;

	for(i = 0; i < sizeof(msg); i++)
		msg[i] = (uint8_t)(0x30u + i);
	mp_crypto_mask_keccak_init(&ca, 136, 0x1F);
	mp_crypto_mask_keccak_init(&cb, 136, 0x1F);
	mp_crypto_mask_keccak_absorb(&ca, rng, msg, NULL, sizeof(msg));
	mp_crypto_mask_keccak_absorb(&cb, rng, msg, NULL, 20);
	mp_crypto_mask_keccak_absorb(&cb, rng, msg + 20, NULL, 0);
	mp_crypto_mask_keccak_absorb(&cb, rng, msg + 20, NULL, 20);
	mp_crypto_mask_keccak_squeeze(&ca, rng, a0, a1, 0);
	mp_crypto_mask_keccak_squeeze(&ca, rng, a0, a1, 64);
	mp_crypto_mask_keccak_squeeze(&cb, rng, b0, b1, 64);
	mp_crypto_mask_keccak_wipe(&ca);
	mp_crypto_mask_keccak_wipe(&cb);
	for(i = 0; i < 64; i++) {
		if((uint8_t)(a0[i] ^ a1[i]) != (uint8_t)(b0[i] ^ b1[i]))
			return(fail("squeeze 0"));
	}
	if(memcmp(a0, b0, 64) == 0 || memcmp(a1, b1, 64) == 0)
		return(fail("squeeze 0 shares"));
	return(0);
}

static int wiped(mp_crypto_mask_rng_t *rng) {
	mp_crypto_mask_keccak_t ctx;
	unsigned char *p;
	size_t i;

	memset(&ctx, 0xA5, sizeof(ctx));
	mp_crypto_mask_keccak_init(&ctx, 136, 0x1F);
	if(ctx.rate != 136 || ctx.pad != 0x1F || ctx.pos || ctx.squeezing)
		return(fail("init"));
	for(i = 0; i < 25; i++) {
		if(ctx.a[0][i] || ctx.a[1][i])
			return(fail("init state"));
	}
	{
		uint8_t o0[16], o1[16];

		mp_crypto_mask_keccak_absorb(&ctx, rng, (const uint8_t *)"secret-message", NULL, 14);
		mp_crypto_mask_keccak_squeeze(&ctx, rng, o0, o1, sizeof(o0));
		mp_crypto_wipe(o0, sizeof(o0));
		mp_crypto_wipe(o1, sizeof(o1));
	}
	mp_crypto_mask_keccak_wipe(&ctx);
	p = (unsigned char *)&ctx;
	for(i = 0; i < sizeof(ctx); i++) {
		if(p[i])
			return(fail("wipe"));
	}
	return(0);
}

static double seconds(void) {
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return((double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
}

static int bench(mp_crypto_mask_rng_t *rng) {
	uint8_t in[32], s0[32], s1[32], o0[64], o1[64], ref[64];
	double t0, t1, tm, tp;
	unsigned int nm = 0, np = 0;
	size_t i;

	memset(in, 0x5a, sizeof(in));
	for(i = 0; i < 32; i++) {
		s1[i] = 0x3c;
		s0[i] = (uint8_t)(in[i] ^ s1[i]);
	}
	reference(136, 0x1F, in, 32, ref, 64);
	t0 = seconds();
	do {
		mp_crypto_mask_keccak_t ctx;

		mp_crypto_mask_keccak_init(&ctx, 136, 0x1F);
		mp_crypto_mask_keccak_absorb(&ctx, rng, s0, s1, 32);
		mp_crypto_mask_keccak_squeeze(&ctx, rng, o0, o1, 64);
		mp_crypto_mask_keccak_wipe(&ctx);
		_sink = (uint8_t)(o0[0] ^ o1[0]);
		nm++;
		t1 = seconds();
	} while(t1 - t0 < 0.20);
	tm = t1 - t0;
	if((uint8_t)(o0[0] ^ o1[0]) != ref[0])
		return(fail("bench"));
	t0 = seconds();
	do {
		mp_crypto_keccak_t k;

		mp_crypto_keccak_init(&k, 136, 0x1F);
		mp_crypto_keccak_absorb(&k, in, 32);
		mp_crypto_keccak_pad(&k);
		mp_crypto_keccak_squeeze(&k, o0, 64);
		mp_crypto_wipe(&k, sizeof(k));
		_sink = o0[0];
		np++;
		t1 = seconds();
	} while(t1 - t0 < 0.20);
	tp = t1 - t0;
	printf("keccak ok, cost x%.1f (masked %u calls in %.0f ms, shake %u calls in %.0f ms)\n",
		(tm / (double)nm) / (tp / (double)np), nm, tm * 1e3, np, tp * 1e3);
	return(0);
}

int main(void) {
	mp_crypto_mask_rng_t rng;
	uint8_t untouched[8];

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(fail("start"));
	if(nist(&rng) || sweep(&rng) || squeeze_zero(&rng) || wiped(&rng))
		return(1);
	if(bench(&rng))
		return(1);
	mp_crypto_mask_stop(&rng);

	memset(untouched, 0xA5, sizeof(untouched));
	test_mask_entropy_fail = 1;
	if(mp_crypto_mask_start(&rng) != FALSE)
		return(fail("start without entropy"));
	test_mask_entropy_fail = 0;
	if(untouched[0] != 0xA5 || untouched[7] != 0xA5)
		return(fail("entropy wrote output"));
	return(0);
}
