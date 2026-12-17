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
 * The oracle is the RFC 3713 byte program, with the S-box table.
 * The firmware circuit has no table. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_CAMELLIA
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_CAMELLIA
#ifndef MP_CRYPTO_CAMELLIA_BITS
#define MP_CRYPTO_CAMELLIA_BITS 128
#endif
#include <mp.h>
#include "../camellia.h"
#include <crypto/cipher.h>
#include <crypto/selftest.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../camellia.c"
#include "../../index.c"
#include "../../../selftest/cipher/camellia.c"

#ifdef MP_CRYPTO_SCA
#define DIFF_N 128u
#else
#define DIFF_N 8192u
#endif

static const uint8_t ref_sbox[256] = {
	112, 130, 44, 236, 179, 39, 192, 229, 228, 133, 87, 53, 234, 12, 174, 65,
	35, 239, 107, 147, 69, 25, 165, 33, 237, 14, 79, 78, 29, 101, 146, 189,
	134, 184, 175, 143, 124, 235, 31, 206, 62, 48, 220, 95, 94, 197, 11, 26,
	166, 225, 57, 202, 213, 71, 93, 61, 217, 1, 90, 214, 81, 86, 108, 77,
	139, 13, 154, 102, 251, 204, 176, 45, 116, 18, 43, 32, 240, 177, 132, 153,
	223, 76, 203, 194, 52, 126, 118, 5, 109, 183, 169, 49, 209, 23, 4, 215,
	20, 88, 58, 97, 222, 27, 17, 28, 50, 15, 156, 22, 83, 24, 242, 34,
	254, 68, 207, 178, 195, 181, 122, 145, 36, 8, 232, 168, 96, 252, 105, 80,
	170, 208, 160, 125, 161, 137, 98, 151, 84, 91, 30, 149, 224, 255, 100, 210,
	16, 196, 0, 72, 163, 247, 117, 219, 138, 3, 230, 218, 9, 63, 221, 148,
	135, 92, 131, 2, 205, 74, 144, 51, 115, 103, 246, 243, 157, 127, 191, 226,
	82, 155, 216, 38, 200, 55, 198, 59, 129, 150, 111, 75, 19, 190, 99, 46,
	233, 121, 167, 140, 159, 110, 188, 142, 41, 245, 249, 182, 47, 253, 180, 89,
	120, 152, 6, 106, 231, 70, 113, 186, 212, 37, 171, 66, 136, 162, 141, 250,
	114, 7, 185, 85, 248, 238, 172, 10, 54, 73, 42, 104, 60, 56, 241, 164,
	64, 40, 211, 123, 187, 201, 67, 193, 21, 227, 173, 244, 119, 199, 128, 158,
};

static const uint64_t ref_sigma[6] = {
	0xA09E667F3BCC908Bull, 0xB67AE8584CAA73B2ull, 0xC6EF372FE94F82BEull,
	0x54FF53A5F1D36F1Cull, 0x10E527FADE682D1Dull, 0xB05688C2B3E6C1FDull,
};

static uint8_t ref_rotl8(uint8_t x, unsigned n) {
	return((uint8_t)((x << n) | (x >> (8u - n))));
}

static uint64_t ref_f(uint64_t x, uint64_t ke) {
	uint8_t t[8], y[8];
	uint64_t r = 0;
	unsigned int i;
	static const int kind[8] = { 1, 2, 3, 4, 2, 3, 4, 1 };

	x ^= ke;
	for(i = 0; i < 8u; i++) {
		uint8_t b = (uint8_t)(x >> (56u - 8u * i));
		uint8_t s;

		if(kind[i] == 4)
			b = ref_rotl8(b, 1);
		s = ref_sbox[b];
		if(kind[i] == 2)
			s = ref_rotl8(s, 1);
		else if(kind[i] == 3)
			s = ref_rotl8(s, 7);
		t[i] = s;
	}
	y[0] = (uint8_t)(t[0] ^ t[2] ^ t[3] ^ t[5] ^ t[6] ^ t[7]);
	y[1] = (uint8_t)(t[0] ^ t[1] ^ t[3] ^ t[4] ^ t[6] ^ t[7]);
	y[2] = (uint8_t)(t[0] ^ t[1] ^ t[2] ^ t[4] ^ t[5] ^ t[7]);
	y[3] = (uint8_t)(t[1] ^ t[2] ^ t[3] ^ t[4] ^ t[5] ^ t[6]);
	y[4] = (uint8_t)(t[0] ^ t[1] ^ t[5] ^ t[6] ^ t[7]);
	y[5] = (uint8_t)(t[1] ^ t[2] ^ t[4] ^ t[6] ^ t[7]);
	y[6] = (uint8_t)(t[2] ^ t[3] ^ t[4] ^ t[5] ^ t[7]);
	y[7] = (uint8_t)(t[0] ^ t[3] ^ t[4] ^ t[5] ^ t[6]);
	for(i = 0; i < 8u; i++)
		r |= (uint64_t)y[i] << (56u - 8u * i);
	return(r);
}

static uint64_t ref_fl(uint64_t x, uint64_t ke) {
	uint32_t x1 = (uint32_t)(x >> 32);
	uint32_t x2 = (uint32_t)x;
	uint32_t k1 = (uint32_t)(ke >> 32);
	uint32_t k2 = (uint32_t)ke;
	uint32_t t = x1 & k1;

	t = (t << 1) | (t >> 31);
	x2 ^= t;
	x1 ^= x2 | k2;
	return(((uint64_t)x1 << 32) | x2);
}

static uint64_t ref_flinv(uint64_t x, uint64_t ke) {
	uint32_t x1 = (uint32_t)(x >> 32);
	uint32_t x2 = (uint32_t)x;
	uint32_t k1 = (uint32_t)(ke >> 32);
	uint32_t k2 = (uint32_t)ke;
	uint32_t t;

	x1 ^= x2 | k2;
	t = x1 & k1;
	t = (t << 1) | (t >> 31);
	x2 ^= t;
	return(((uint64_t)x1 << 32) | x2);
}

static uint64_t ref_load(const uint8_t *p) {
	uint64_t x = 0;
	unsigned int i;

	for(i = 0; i < 8u; i++)
		x = (x << 8) | p[i];
	return(x);
}

static void ref_store(uint8_t *p, uint64_t x) {
	int i;

	for(i = 7; i >= 0; i--) {
		p[i] = (uint8_t)x;
		x >>= 8;
	}
}

static void ref_rot128(uint64_t *hi, uint64_t *lo, unsigned int n) {
	uint64_t h = *hi, l = *lo;

	if(n == 0)
		return;
	if(n >= 64u) {
		uint64_t t = h;

		h = l;
		l = t;
		n -= 64u;
		if(n == 0) {
			*hi = h;
			*lo = l;
			return;
		}
	}
	*hi = (h << n) | (l >> (64u - n));
	*lo = (l << n) | (h >> (64u - n));
}

static uint64_t ref_half(uint64_t h, uint64_t l, unsigned int n, int high) {
	ref_rot128(&h, &l, n);
	return(high ? h : l);
}

static void ref_sched(const uint8_t *key, unsigned int keylen, uint64_t kw[4], uint64_t k[24], uint64_t ke[6], unsigned int *rounds) {
	uint64_t kh, kl, rh, rl, ah, al, bh, bl, d1, d2;
	unsigned int i;

	kh = ref_load(key);
	kl = ref_load(key + 8);
	rh = rl = bh = bl = 0;
	if(keylen == 24u) {
		uint64_t kr = ref_load(key + 16);

		rh = kr;
		rl = ~kr;
	}
	else if(keylen == 32u) {
		rh = ref_load(key + 16);
		rl = ref_load(key + 24);
	}
	d1 = kh ^ rh;
	d2 = kl ^ rl;
	d2 ^= ref_f(d1, ref_sigma[0]);
	d1 ^= ref_f(d2, ref_sigma[1]);
	d1 ^= kh;
	d2 ^= kl;
	d2 ^= ref_f(d1, ref_sigma[2]);
	d1 ^= ref_f(d2, ref_sigma[3]);
	ah = d1;
	al = d2;
	if(keylen != 16u) {
		d1 ^= rh;
		d2 ^= rl;
		d2 ^= ref_f(d1, ref_sigma[4]);
		d1 ^= ref_f(d2, ref_sigma[5]);
		bh = d1;
		bl = d2;
	}
	for(i = 0; i < 6u; i++)
		ke[i] = 0;
	for(i = 0; i < 24u; i++)
		k[i] = 0;
	if(keylen == 16u) {
		*rounds = 18;
		kw[0] = ref_half(kh, kl, 0, 1);
		kw[1] = ref_half(kh, kl, 0, 0);
		k[0] = ref_half(ah, al, 0, 1);
		k[1] = ref_half(ah, al, 0, 0);
		k[2] = ref_half(kh, kl, 15, 1);
		k[3] = ref_half(kh, kl, 15, 0);
		k[4] = ref_half(ah, al, 15, 1);
		k[5] = ref_half(ah, al, 15, 0);
		ke[0] = ref_half(ah, al, 30, 1);
		ke[1] = ref_half(ah, al, 30, 0);
		k[6] = ref_half(kh, kl, 45, 1);
		k[7] = ref_half(kh, kl, 45, 0);
		k[8] = ref_half(ah, al, 45, 1);
		k[9] = ref_half(kh, kl, 60, 0);
		k[10] = ref_half(ah, al, 60, 1);
		k[11] = ref_half(ah, al, 60, 0);
		ke[2] = ref_half(kh, kl, 77, 1);
		ke[3] = ref_half(kh, kl, 77, 0);
		k[12] = ref_half(kh, kl, 94, 1);
		k[13] = ref_half(kh, kl, 94, 0);
		k[14] = ref_half(ah, al, 94, 1);
		k[15] = ref_half(ah, al, 94, 0);
		k[16] = ref_half(kh, kl, 111, 1);
		k[17] = ref_half(kh, kl, 111, 0);
		kw[2] = ref_half(ah, al, 111, 1);
		kw[3] = ref_half(ah, al, 111, 0);
	}
	else {
		*rounds = 24;
		kw[0] = ref_half(kh, kl, 0, 1);
		kw[1] = ref_half(kh, kl, 0, 0);
		k[0] = ref_half(bh, bl, 0, 1);
		k[1] = ref_half(bh, bl, 0, 0);
		k[2] = ref_half(rh, rl, 15, 1);
		k[3] = ref_half(rh, rl, 15, 0);
		k[4] = ref_half(ah, al, 15, 1);
		k[5] = ref_half(ah, al, 15, 0);
		ke[0] = ref_half(rh, rl, 30, 1);
		ke[1] = ref_half(rh, rl, 30, 0);
		k[6] = ref_half(bh, bl, 30, 1);
		k[7] = ref_half(bh, bl, 30, 0);
		k[8] = ref_half(kh, kl, 45, 1);
		k[9] = ref_half(kh, kl, 45, 0);
		k[10] = ref_half(ah, al, 45, 1);
		k[11] = ref_half(ah, al, 45, 0);
		ke[2] = ref_half(kh, kl, 60, 1);
		ke[3] = ref_half(kh, kl, 60, 0);
		k[12] = ref_half(rh, rl, 60, 1);
		k[13] = ref_half(rh, rl, 60, 0);
		k[14] = ref_half(bh, bl, 60, 1);
		k[15] = ref_half(bh, bl, 60, 0);
		k[16] = ref_half(kh, kl, 77, 1);
		k[17] = ref_half(kh, kl, 77, 0);
		ke[4] = ref_half(ah, al, 77, 1);
		ke[5] = ref_half(ah, al, 77, 0);
		k[18] = ref_half(rh, rl, 94, 1);
		k[19] = ref_half(rh, rl, 94, 0);
		k[20] = ref_half(ah, al, 94, 1);
		k[21] = ref_half(ah, al, 94, 0);
		k[22] = ref_half(kh, kl, 111, 1);
		k[23] = ref_half(kh, kl, 111, 0);
		kw[2] = ref_half(bh, bl, 111, 1);
		kw[3] = ref_half(bh, bl, 111, 0);
	}
}

static void ref_crypt(const uint8_t *key, unsigned int keylen, const uint8_t *in, uint8_t *out, int inv) {
	uint64_t kw[4], k[24], ke[6];
	uint64_t d1, d2;
	unsigned int rounds, groups, nke, g, step, r;

	ref_sched(key, keylen, kw, k, ke, &rounds);
	d1 = ref_load(in);
	d2 = ref_load(in + 8);
	if(!inv) {
		d1 ^= kw[0];
		d2 ^= kw[1];
	}
	else {
		d1 ^= kw[2];
		d2 ^= kw[3];
	}
	groups = rounds / 6u;
	nke = (groups - 1u) * 2u;
	r = 0;
	for(g = 0; g < groups; g++) {
		for(step = 0; step < 3u; step++) {
			unsigned int i0 = inv ? rounds - 1u - r : r;
			unsigned int i1;

			r++;
			i1 = inv ? rounds - 1u - r : r;
			r++;
			d2 ^= ref_f(d1, k[i0]);
			d1 ^= ref_f(d2, k[i1]);
		}
		if(g + 1u < groups) {
			unsigned int fl = inv ? nke - 1u - 2u * g : 2u * g;
			unsigned int fi = inv ? fl - 1u : fl + 1u;

			d1 = ref_fl(d1, ke[fl]);
			d2 = ref_flinv(d2, ke[fi]);
		}
	}
	if(!inv) {
		d2 ^= kw[2];
		d1 ^= kw[3];
	}
	else {
		d2 ^= kw[0];
		d1 ^= kw[1];
	}
	ref_store(out, d2);
	ref_store(out + 8, d1);
}

static const uint8_t kat_k128[16] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10
};
static const uint8_t kat_k192[24] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
	0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77
};
static const uint8_t kat_k256[32] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
	0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
};
static const uint8_t kat_pt[16] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10
};
static const uint8_t kat_c128[16] = {
	0x67, 0x67, 0x31, 0x38, 0x54, 0x96, 0x69, 0x73, 0x08, 0x57, 0x06, 0x56, 0x48, 0xea, 0xbe, 0x43
};
static const uint8_t kat_c192[16] = {
	0xb4, 0x99, 0x34, 0x01, 0xb3, 0xe9, 0x96, 0xf8, 0x4e, 0xe5, 0xce, 0xe7, 0xd7, 0x9b, 0x09, 0xb9
};
static const uint8_t kat_c256[16] = {
	0x9a, 0xcc, 0x23, 0x7d, 0xff, 0x16, 0xd7, 0x6c, 0x20, 0xef, 0x7c, 0x91, 0x9e, 0x3a, 0x75, 0x09
};

static int one_kat(const uint8_t *key, unsigned int keylen, const uint8_t *ct) {
	mp_crypto_camellia_t ctx;
	uint8_t got[16], back[16], ref[16];
	uint8_t ip[16];

	ref_crypt(key, keylen, kat_pt, ref, 0);
	if(memcmp(ref, ct, 16) != 0)
		return(host_fail("camellia oracle kat"));
	if(mp_crypto_camellia_init(&ctx, key, keylen) != TRUE)
		return(host_fail("camellia kat init"));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, got) != 16 || memcmp(got, ct, 16) != 0)
		return(host_fail("camellia kat enc"));
	if(mp_crypto_camellia_update_block_inv(&ctx, got, 16, back) != 16 || memcmp(back, kat_pt, 16) != 0)
		return(host_fail("camellia kat dec"));
	memcpy(ip, kat_pt, 16);
	if(mp_crypto_camellia_update_block(&ctx, ip, 16, ip) != 16 || memcmp(ip, ct, 16) != 0)
		return(host_fail("camellia inplace"));
	if(mp_crypto_camellia_update_block_inv(&ctx, ip, 16, ip) != 16 || memcmp(ip, kat_pt, 16) != 0)
		return(host_fail("camellia inplace dec"));
	mp_crypto_camellia_free(&ctx);
	host_valid_n++;
	return(0);
}

static uint32_t diff_state = 0xC0FFEEU;

static void diff_fill(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		diff_state = diff_state * 1664525u + 1013904223u;
		p[i] = (uint8_t)(diff_state >> 16);
	}
}

static int diff_one(unsigned int keylen) {
	mp_crypto_camellia_t ctx;
	uint8_t key[32], pt[16], ct[16], ref[16], got[16];
	unsigned int n;

	for(n = 0; n < DIFF_N; n++) {
		diff_fill(key, keylen);
		diff_fill(pt, 16);
		diff_fill(ct, 16);
		if(mp_crypto_camellia_init(&ctx, key, keylen) != TRUE)
			return(host_fail("camellia diff init"));
		ref_crypt(key, keylen, pt, ref, 0);
		if(mp_crypto_camellia_update_block(&ctx, pt, 16, got) != 16 || memcmp(got, ref, 16) != 0) {
			fprintf(stderr, "camellia diff enc %u at %u\n", keylen, n);
			return(1);
		}
		ref_crypt(key, keylen, ct, ref, 1);
		if(mp_crypto_camellia_update_block_inv(&ctx, ct, 16, got) != 16 || memcmp(got, ref, 16) != 0) {
			fprintf(stderr, "camellia diff dec %u at %u\n", keylen, n);
			return(1);
		}
		mp_crypto_camellia_free(&ctx);
	}
	return(0);
}

static int wiped(const mp_crypto_camellia_t *ctx) {
	const uint8_t *p = (const uint8_t *)ctx;
	unsigned int i;

	for(i = 0; i < sizeof(*ctx); i++) {
		if(p[i] != 0)
			return(0);
	}
	return(1);
}

#ifdef MP_CRYPTO_SCA
static int shares_one(const uint8_t *key, unsigned int keylen, const uint8_t *pt, const uint8_t *expect) {
	mp_crypto_camellia_t ctx;
	mp_crypto_mask_rng_t rng;
	uint8_t in0[16], in1[16], o0[16], o1[16], got[16], back0[16], back1[16], pt2[16];
	unsigned int i;

	if(mp_crypto_camellia_init(&ctx, key, keylen) != TRUE)
		return(host_fail("camellia shares init"));
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(host_fail("camellia shares rng"));
	for(i = 0; i < 16u; i++) {
		in1[i] = (uint8_t)(0xA5u ^ (uint8_t)i);
		in0[i] = (uint8_t)(pt[i] ^ in1[i]);
	}
	if(mp_crypto_camellia_block_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
		return(host_fail("camellia shares enc"));
	for(i = 0; i < 16u; i++)
		got[i] = (uint8_t)(o0[i] ^ o1[i]);
	if(memcmp(got, expect, 16) != 0)
		return(host_fail("camellia shares ct"));
	for(i = 0; i < 16u; i++) {
		back1[i] = (uint8_t)(0x3Cu + i);
		back0[i] = (uint8_t)(got[i] ^ back1[i]);
	}
	if(mp_crypto_camellia_block_inv_shares(&ctx, &rng, back0, back1, o0, o1) != 16)
		return(host_fail("camellia shares dec"));
	for(i = 0; i < 16u; i++)
		pt2[i] = (uint8_t)(o0[i] ^ o1[i]);
	if(memcmp(pt2, pt, 16) != 0)
		return(host_fail("camellia shares pt"));
	memset(o0, 0x11, sizeof(o0));
	if(mp_crypto_camellia_block_shares(&ctx, NULL, in0, in1, o0, o1) != 0 || o0[0] != 0x11)
		return(host_fail("camellia shares rng null"));
	mp_crypto_mask_stop(&rng);
	mp_crypto_camellia_free(&ctx);
	mp_crypto_wipe(in0, sizeof(in0));
	mp_crypto_wipe(in1, sizeof(in1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	host_valid_n++;
	return(0);
}
#endif

static int generic_api(void) {
	mp_crypto_cipher_t c;
	const mp_crypto_cipher_algo_t *algo = mp_crypto_cipher_find("camellia");
	const uint8_t *expected = MP_CRYPTO_CAMELLIA_KEY == 16 ? kat_c128 :
		(MP_CRYPTO_CAMELLIA_KEY == 24 ? kat_c192 : kat_c256);
	uint8_t got[MP_CRYPTO_CAMELLIA_BLOCK];

	if(!algo || algo->block != sizeof(got) || algo->keySize != MP_CRYPTO_CAMELLIA_KEY ||
		mp_crypto_selftest_camellia() != YES)
		return(host_fail("camellia generic metadata or self-test"));
	if(mp_crypto_cipher_init(&c, "CAMELLIA", kat_k256, MP_CRYPTO_CAMELLIA_KEY - 1) != FALSE ||
		mp_crypto_cipher_init(&c, "Camellia", kat_k256, MP_CRYPTO_CAMELLIA_KEY) != TRUE)
		return(host_fail("camellia generic init"));
	if(mp_crypto_cipher_update_block(&c, kat_pt, sizeof(kat_pt), got) != sizeof(got) ||
		memcmp(got, expected, sizeof(got)) != 0 ||
		mp_crypto_cipher_update_block_inv(&c, got, sizeof(got), got) != sizeof(got) ||
		memcmp(got, kat_pt, sizeof(got)) != 0)
		return(host_fail("camellia generic block"));
	mp_crypto_cipher_free(&c);
	return(0);
}

int main(void) {
	mp_crypto_camellia_t ctx;
	uint8_t bad[16], kept[16];
	uint8_t zero[32], ff[32], pt[16], ref[16], got[16];

	if(generic_api() || one_kat(kat_k128, 16, kat_c128) ||
		one_kat(kat_k192, 24, kat_c192) || one_kat(kat_k256, 32, kat_c256))
		return(1);
	memset(zero, 0, sizeof(zero));
	memset(ff, 0xff, sizeof(ff));
	memset(pt, 0, sizeof(pt));
	{
		unsigned int n;
		const uint8_t *keys[2];

		keys[0] = zero;
		keys[1] = ff;
		for(n = 16; n <= 32; n += 8) {
			unsigned int which;

			for(which = 0; which < 2u; which++) {
				if(mp_crypto_camellia_init(&ctx, keys[which], n) != TRUE)
					return(host_fail("camellia edge init"));
				ref_crypt(keys[which], n, pt, ref, 0);
				if(mp_crypto_camellia_update_block(&ctx, pt, 16, got) != 16 || memcmp(got, ref, 16) != 0)
					return(host_fail("camellia edge enc"));
				ref_crypt(keys[which], n, got, ref, 1);
				if(mp_crypto_camellia_update_block_inv(&ctx, got, 16, got) != 16 || memcmp(got, pt, 16) != 0)
					return(host_fail("camellia edge dec"));
				mp_crypto_camellia_free(&ctx);
				if(!wiped(&ctx))
					return(host_fail("camellia wipe"));
				host_valid_n++;
			}
		}
	}
	if(diff_one(16) || diff_one(24) || diff_one(32))
		return(1);
	host_valid_n += 3;
	printf("camellia diff %u x 3 keys enc+dec ok\n", DIFF_N);
	memset(bad, 1, sizeof(bad));
	if(mp_crypto_camellia_init(&ctx, bad, 0) != FALSE || mp_crypto_camellia_init(&ctx, bad, 15) != FALSE
		|| mp_crypto_camellia_init(&ctx, bad, 17) != FALSE || mp_crypto_camellia_init(&ctx, bad, 31) != FALSE
		|| mp_crypto_camellia_init(&ctx, bad, 33) != FALSE || mp_crypto_camellia_init(NULL, bad, 16) != FALSE
		|| mp_crypto_camellia_init(&ctx, NULL, 16) != FALSE)
		return(host_fail("camellia keylen"));
	host_invalid_n += 7;
	memset(kept, 0x5a, sizeof(kept));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia nostart"));
	if(mp_crypto_camellia_update_block_inv(&ctx, kat_pt, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia nostart inv"));
	if(mp_crypto_camellia_update_block(NULL, kat_pt, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia null ctx"));
	host_invalid_n += 3;
	if(mp_crypto_camellia_init(&ctx, kat_k128, 16) != TRUE)
		return(host_fail("camellia misuse init"));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 0, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia empty"));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 15, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia short"));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 17, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia long"));
	if(mp_crypto_camellia_update_block(&ctx, NULL, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia null in"));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, NULL) != 0)
		return(host_fail("camellia null out"));
	if(mp_crypto_camellia_update_block_inv(&ctx, kat_c128, 8, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia short inv"));
	mp_crypto_camellia_free(&ctx);
	mp_crypto_camellia_free(&ctx);
	mp_crypto_camellia_free(NULL);
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia after free"));
	host_invalid_n += 7;
	if(mp_crypto_camellia_init(&ctx, kat_k256, 32) != TRUE)
		return(host_fail("camellia reinit"));
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, got) != 16 || memcmp(got, kat_c256, 16) != 0)
		return(host_fail("camellia reinit enc"));
	mp_crypto_camellia_free(&ctx);
	host_valid_n++;
#ifdef MP_CRYPTO_SCA
	if(shares_one(kat_k128, 16, kat_pt, kat_c128) || shares_one(kat_k192, 24, kat_pt, kat_c192) || shares_one(kat_k256, 32, kat_pt, kat_c256))
		return(1);
	memset(kept, 0x5a, sizeof(kept));
	test_mask_entropy_fail = 1;
	if(mp_crypto_camellia_init(&ctx, kat_k128, 16) != FALSE || !wiped(&ctx))
		return(host_fail("camellia entropy init"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_camellia_init(&ctx, kat_k128, 16) != TRUE)
		return(host_fail("camellia entropy reinit"));
	test_mask_entropy_fail = 1;
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia entropy block"));
	if(mp_crypto_camellia_update_block_inv(&ctx, kat_c128, 16, kept) != 0 || kept[0] != 0x5a)
		return(host_fail("camellia entropy inv"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_camellia_update_block(&ctx, kat_pt, 16, got) != 16 || memcmp(got, kat_c128, 16) != 0)
		return(host_fail("camellia entropy resume"));
	mp_crypto_camellia_free(&ctx);
	host_invalid_n += 3;
	host_valid_n++;
#endif
	host_report("camellia");
	return(0);
}
