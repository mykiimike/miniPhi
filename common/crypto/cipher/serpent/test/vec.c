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
 * The oracle is the AES submission with S-box tables. The firmware circuit
 * has no table. KATs are ecb_vk.txt from the submission package
 * (Anderson, Biham, Knudsen): plaintext 0000..00, keys 8000..00 and
 * 4000..00, for 128, 192 and 256 bits. Byte 0 is the most significant
 * byte. A second plaintext is checked against the same oracle. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_SERPENT
#ifndef MP_CRYPTO_SERPENT_BITS
#define MP_CRYPTO_SERPENT_BITS 128
#endif
#include <mp.h>
#include "../serpent.h"
#include <crypto/cipher.h>
#include <crypto/selftest.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../serpent.c"
#include "../../index.c"
#include "../../../selftest/cipher/serpent.c"

#ifdef MP_CRYPTO_SCA
#define DIFF_N 16u
#else
#define DIFF_N 128u
#endif

static const uint8_t ref_sbox[8][16] = {
	{ 3, 8, 15, 1, 10, 6, 5, 11, 14, 13, 4, 2, 7, 0, 9, 12 },
	{ 15, 12, 2, 7, 9, 0, 5, 10, 1, 11, 14, 8, 6, 13, 3, 4 },
	{ 8, 6, 7, 9, 3, 12, 10, 15, 13, 1, 14, 4, 0, 11, 5, 2 },
	{ 0, 15, 11, 8, 12, 9, 6, 3, 13, 1, 2, 4, 10, 7, 5, 14 },
	{ 1, 15, 8, 3, 12, 0, 11, 6, 2, 5, 4, 10, 9, 14, 7, 13 },
	{ 15, 5, 2, 11, 4, 10, 9, 12, 0, 3, 14, 8, 13, 6, 7, 1 },
	{ 7, 2, 12, 5, 8, 4, 6, 11, 14, 9, 1, 15, 13, 3, 10, 0 },
	{ 1, 13, 15, 0, 14, 8, 2, 11, 7, 4, 12, 10, 9, 3, 5, 6 },
};
static uint8_t ref_isbox[8][16];

static const uint8_t kat_pt[16] = { 0 };
static const uint8_t kat_pt2[16] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10
};
static const uint8_t kat_k128[16] = { 0x80 };
static const uint8_t kat_k192[24] = { 0x80 };
static const uint8_t kat_k256[32] = { 0x80 };
static const uint8_t kat_k128b[16] = { 0x40 };
static const uint8_t kat_k192b[24] = { 0x40 };
static const uint8_t kat_k256b[32] = { 0x40 };
static const uint8_t kat_c128[16] = {
	0x49, 0xaf, 0xbf, 0xad, 0x9d, 0x5a, 0x34, 0x05, 0x2c, 0xd8, 0xff, 0xa5, 0x98, 0x6b, 0xd2, 0xdd
};
static const uint8_t kat_c192[16] = {
	0xe7, 0x8e, 0x54, 0x02, 0xc7, 0x19, 0x55, 0x68, 0xac, 0x36, 0x78, 0xf7, 0xa3, 0xf6, 0x0c, 0x66
};
static const uint8_t kat_c256[16] = {
	0xab, 0xed, 0x96, 0xe7, 0x66, 0xbf, 0x28, 0xcb, 0xc0, 0xeb, 0xd2, 0x1a, 0x82, 0xef, 0x08, 0x19
};
static const uint8_t kat_c128b[16] = {
	0x0c, 0x1e, 0x2e, 0x4e, 0x79, 0xbd, 0x02, 0xc2, 0x50, 0x10, 0x96, 0xe7, 0x9b, 0x5e, 0x73, 0xfa
};
static const uint8_t kat_c192b[16] = {
	0x23, 0x64, 0x5a, 0x0d, 0xdd, 0x4b, 0x0f, 0x8b, 0x73, 0xb6, 0x21, 0x5e, 0xa9, 0x38, 0xa5, 0x9e
};
static const uint8_t kat_c256b[16] = {
	0x95, 0x96, 0x58, 0xcd, 0xfc, 0xd8, 0x03, 0x56, 0xdd, 0xe0, 0x45, 0xbb, 0xe7, 0xb1, 0x88, 0x8d
};
static const uint8_t kat2_c128[16] = {
	0xcc, 0x62, 0x76, 0xc0, 0x2c, 0x73, 0x4b, 0xf3, 0x68, 0xdf, 0xbd, 0xde, 0xd3, 0x53, 0x28, 0x02
};
static const uint8_t kat2_c192[16] = {
	0xd6, 0x3b, 0x8f, 0x50, 0xe1, 0x90, 0x60, 0xa0, 0x49, 0xc7, 0x86, 0x44, 0xdb, 0x89, 0x73, 0xb1
};
static const uint8_t kat2_c256[16] = {
	0x39, 0x4b, 0x93, 0x5a, 0x83, 0xc6, 0x76, 0x03, 0xb9, 0xa2, 0x91, 0x95, 0x2f, 0x52, 0xe3, 0x93
};

static uint32_t ref_rotl(uint32_t x, unsigned int n) {
	return((x << n) | (x >> (32u - n)));
}

static uint32_t ref_rotr(uint32_t x, unsigned int n) {
	return((x >> n) | (x << (32u - n)));
}

static void ref_sb(const uint8_t box[16], uint32_t w[4]) {
	uint32_t y[4] = { 0, 0, 0, 0 };
	unsigned int i, b;

	for(i = 0u; i < 32u; i++) {
		unsigned int n = ((w[0] >> i) & 1u) | (((w[1] >> i) & 1u) << 1) | (((w[2] >> i) & 1u) << 2) | (((w[3] >> i) & 1u) << 3);
		unsigned int o = box[n];

		for(b = 0u; b < 4u; b++)
			y[b] |= ((o >> b) & 1u) << i;
	}
	memcpy(w, y, sizeof(y));
}

static void ref_lt(uint32_t x[4]) {
	uint32_t x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3];

	x0 = ref_rotl(x0, 13);
	x2 = ref_rotl(x2, 3);
	x1 ^= x0 ^ x2;
	x3 ^= x2 ^ (x0 << 3);
	x1 = ref_rotl(x1, 1);
	x3 = ref_rotl(x3, 7);
	x0 ^= x1 ^ x3;
	x2 ^= x3 ^ (x1 << 7);
	x[0] = ref_rotl(x0, 5);
	x[1] = x1;
	x[2] = ref_rotl(x2, 22);
	x[3] = x3;
}

static void ref_ilt(uint32_t x[4]) {
	uint32_t x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3];

	x2 = ref_rotr(x2, 22);
	x0 = ref_rotr(x0, 5);
	x2 ^= x3 ^ (x1 << 7);
	x0 ^= x1 ^ x3;
	x3 = ref_rotr(x3, 7);
	x1 = ref_rotr(x1, 1);
	x3 ^= x2 ^ (x0 << 3);
	x1 ^= x0 ^ x2;
	x[0] = ref_rotr(x0, 13);
	x[1] = x1;
	x[2] = ref_rotr(x2, 3);
	x[3] = x3;
}

static void ref_perm(uint32_t x[4], int ip) {
	uint32_t y[4] = { 0, 0, 0, 0 };
	unsigned int p;

	for(p = 0u; p < 128u; p++) {
		unsigned int src = ip ? (((p & 3u) << 5) + (p >> 2)) : (((p & 31u) << 2) + (p >> 5));
		uint32_t bit = (x[src >> 5] >> (src & 31u)) & 1u;

		y[p >> 5] |= bit << (p & 31u);
	}
	memcpy(x, y, sizeof(y));
}

static void ref_load_key(const uint8_t *key, unsigned int keylen, uint32_t w[8]) {
	uint8_t raw[32];
	unsigned int i;

	memset(raw, 0, sizeof(raw));
	for(i = 0u; i < keylen; i++)
		raw[i] = key[keylen - 1u - i];
	if(keylen < 32u)
		raw[keylen] = 1u;
	for(i = 0u; i < 8u; i++)
		w[i] = (uint32_t)raw[i << 2] | ((uint32_t)raw[(i << 2) + 1] << 8) | ((uint32_t)raw[(i << 2) + 2] << 16) | ((uint32_t)raw[(i << 2) + 3] << 24);
}

static void ref_load_block(const uint8_t *in, uint32_t x[4]) {
	uint8_t raw[16];
	unsigned int i;

	for(i = 0u; i < 16u; i++)
		raw[i] = in[15u - i];
	for(i = 0u; i < 4u; i++)
		x[i] = (uint32_t)raw[i << 2] | ((uint32_t)raw[(i << 2) + 1] << 8) | ((uint32_t)raw[(i << 2) + 2] << 16) | ((uint32_t)raw[(i << 2) + 3] << 24);
}

static void ref_store(const uint32_t x[4], uint8_t *out) {
	uint8_t raw[16];
	unsigned int i;

	for(i = 0u; i < 4u; i++) {
		raw[i << 2] = (uint8_t)x[i];
		raw[(i << 2) + 1] = (uint8_t)(x[i] >> 8);
		raw[(i << 2) + 2] = (uint8_t)(x[i] >> 16);
		raw[(i << 2) + 3] = (uint8_t)(x[i] >> 24);
	}
	for(i = 0u; i < 16u; i++)
		out[i] = raw[15u - i];
}

static void ref_xor_ip(uint32_t x[4], const uint32_t k[4]) {
	uint32_t t[4];
	unsigned int i;

	for(i = 0u; i < 4u; i++)
		t[i] = k[i];
	ref_perm(t, 1);
	for(i = 0u; i < 4u; i++)
		x[i] ^= t[i];
}

static void ref_run(const uint8_t *key, unsigned int keylen, const uint8_t *in, uint8_t *out, int inv) {
	uint32_t w[8], ks[33][4], x[4];
	unsigned int round, j, r;

	ref_load_key(key, keylen, w);
	for(round = 0u; round < 33u; round++) {
		uint32_t p[4];

		for(j = 0u; j < 4u; j++) {
			unsigned int n = (round << 2) + j;
			uint32_t t = w[0] ^ w[3] ^ w[5] ^ w[7] ^ 0x9e3779b9u ^ (uint32_t)n;

			t = ref_rotl(t, 11);
			w[0] = w[1];
			w[1] = w[2];
			w[2] = w[3];
			w[3] = w[4];
			w[4] = w[5];
			w[5] = w[6];
			w[6] = w[7];
			w[7] = t;
			p[j] = t;
		}
		ref_sb(ref_sbox[(3u - round) & 7u], p);
		for(j = 0u; j < 4u; j++)
			ks[round][j] = p[j];
	}
	ref_load_block(in, x);
	ref_perm(x, 1);
	if(!inv) {
		for(r = 0u; r < 31u; r++) {
			ref_xor_ip(x, ks[r]);
			ref_perm(x, 0);
			ref_sb(ref_sbox[r & 7u], x);
			ref_perm(x, 1);
			ref_perm(x, 0);
			ref_lt(x);
			ref_perm(x, 1);
		}
		ref_xor_ip(x, ks[31]);
		ref_perm(x, 0);
		ref_sb(ref_sbox[7], x);
		ref_perm(x, 1);
		ref_xor_ip(x, ks[32]);
	} else {
		ref_xor_ip(x, ks[32]);
		ref_perm(x, 0);
		ref_sb(ref_isbox[7], x);
		ref_perm(x, 1);
		ref_xor_ip(x, ks[31]);
		r = 31u;
		while(r-- != 0u) {
			ref_perm(x, 0);
			ref_ilt(x);
			ref_perm(x, 1);
			ref_perm(x, 0);
			ref_sb(ref_isbox[r & 7u], x);
			ref_perm(x, 1);
			ref_xor_ip(x, ks[r]);
		}
	}
	ref_perm(x, 0);
	ref_store(x, out);
}

static int wiped(const mp_crypto_serpent_t *ctx) {
	const uint8_t *p = (const uint8_t *)ctx;
	unsigned int i;

	for(i = 0u; i < sizeof(*ctx); i++) {
		if(p[i])
			return(0);
	}
	return(1);
}

static uint32_t diff_state = 0x12345678u;

static unsigned int diff_rand(void) {
	uint32_t x = diff_state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	diff_state = x;
	return(x);
}

static int one_kat(const uint8_t *key, unsigned int keylen, const uint8_t *pt, const uint8_t *expect) {
	mp_crypto_serpent_t ctx;
	uint8_t ct[16], back[16], ref[16], inplace[16];

	ref_run(key, keylen, pt, ref, 0);
	if(!host_mem(ref, expect, 16))
		return(host_fail("serpent oracle kat"));
	if(mp_crypto_serpent_init(&ctx, key, keylen) != TRUE)
		return(host_fail("serpent kat init"));
	if(mp_crypto_serpent_update_block(&ctx, pt, 16, ct) != 16 || !host_mem(ct, expect, 16))
		return(host_fail("serpent kat enc"));
	if(mp_crypto_serpent_update_block_inv(&ctx, ct, 16, back) != 16 || !host_mem(back, pt, 16))
		return(host_fail("serpent kat dec"));
	memcpy(inplace, pt, 16);
	if(mp_crypto_serpent_update_block(&ctx, inplace, 16, inplace) != 16 || !host_mem(inplace, expect, 16))
		return(host_fail("serpent inplace"));
	if(mp_crypto_serpent_update_block_inv(&ctx, inplace, 16, inplace) != 16 || !host_mem(inplace, pt, 16))
		return(host_fail("serpent inplace dec"));
	ref_run(key, keylen, expect, ref, 1);
	if(!host_mem(ref, pt, 16))
		return(host_fail("serpent oracle dec"));
	mp_crypto_serpent_free(&ctx);
	return(0);
}

static int diff_one(unsigned int keylen) {
	unsigned int n;

	for(n = 0u; n < DIFF_N; n++) {
		uint8_t key[32], pt[16], ct[16], got[16], ref[16];
		mp_crypto_serpent_t ctx;
		unsigned int i;

		for(i = 0u; i < keylen; i++)
			key[i] = (uint8_t)diff_rand();
		for(i = 0u; i < 16u; i++) {
			pt[i] = (uint8_t)diff_rand();
			ct[i] = (uint8_t)diff_rand();
		}
		if(mp_crypto_serpent_init(&ctx, key, keylen) != TRUE)
			return(host_fail("serpent diff init"));
		ref_run(key, keylen, pt, ref, 0);
		if(mp_crypto_serpent_update_block(&ctx, pt, 16, got) != 16 || !host_mem(got, ref, 16))
			return(host_fail("serpent diff enc"));
		ref_run(key, keylen, ct, ref, 1);
		if(mp_crypto_serpent_update_block_inv(&ctx, ct, 16, got) != 16 || !host_mem(got, ref, 16))
			return(host_fail("serpent diff dec"));
		mp_crypto_serpent_free(&ctx);
	}
	return(0);
}

static int generic_api(void) {
	mp_crypto_cipher_t c;
	uint8_t ct[16], pt[16];
	const mp_crypto_cipher_algo_t *algo = mp_crypto_cipher_find("serpent");
	const uint8_t *gkey = MP_CRYPTO_SERPENT_KEY == 16 ? kat_k128 : MP_CRYPTO_SERPENT_KEY == 24 ? kat_k192 : kat_k256;
	const uint8_t *gct = MP_CRYPTO_SERPENT_KEY == 16 ? kat_c128 : MP_CRYPTO_SERPENT_KEY == 24 ? kat_c192 : kat_c256;

	if(!algo || strcmp(algo->name, "SERPENT") != 0 || algo->block != 16 || algo->keySize != MP_CRYPTO_SERPENT_KEY)
		return(host_fail("serpent generic metadata"));
	if(mp_crypto_selftest_serpent() != YES)
		return(host_fail("serpent self-test"));
	if(mp_crypto_cipher_init(&c, "serpent", gkey, MP_CRYPTO_SERPENT_KEY - 1) != FALSE ||
		mp_crypto_cipher_update_block(&c, kat_pt, 16, ct) != 0 ||
		mp_crypto_cipher_init(&c, "SERPENT", gkey, MP_CRYPTO_SERPENT_KEY) != TRUE)
		return(host_fail("serpent generic init"));
	if(mp_crypto_cipher_update_block(&c, kat_pt, 16, ct) != 16 || !host_mem(ct, gct, 16) ||
		mp_crypto_cipher_update_block_inv(&c, ct, 16, pt) != 16 || !host_mem(pt, kat_pt, 16))
		return(host_fail("serpent generic block"));
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	memset(ct, 0xa5, sizeof(ct));
	if(mp_crypto_cipher_update_block(&c, kat_pt, 16, ct) != 0 || ct[0] != 0xa5 ||
		mp_crypto_cipher_init(&c, "SERPENT", gkey, MP_CRYPTO_SERPENT_KEY) != FALSE)
		return(host_fail("serpent generic entropy failure"));
	test_mask_entropy_fail = 0;
#endif
	mp_crypto_cipher_free(&c);
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int shares_one(const uint8_t *key, unsigned int keylen, const uint8_t *pt, const uint8_t *expect) {
	mp_crypto_serpent_t ctx;
	mp_crypto_mask_rng_t rng;
	uint8_t in0[16], in1[16], o0[16], o1[16], got[16];
	unsigned int i;

	if(mp_crypto_serpent_init(&ctx, key, keylen) != TRUE)
		return(host_fail("serpent share init"));
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(host_fail("serpent share rng"));
	memset(o0, 0x5a, sizeof(o0));
	memset(o1, 0x5a, sizeof(o1));
	if(mp_crypto_serpent_block_shares(&ctx, NULL, pt, NULL, o0, o1) != 0 || o0[0] != 0x5a || o1[0] != 0x5a)
		return(host_fail("serpent share null rng"));
	if(mp_crypto_serpent_block_shares(&ctx, &rng, pt, NULL, o0, o1) != 16)
		return(host_fail("serpent share pub"));
	for(i = 0u; i < 16u; i++)
		got[i] = (uint8_t)(o0[i] ^ o1[i]);
	if(!host_mem(got, expect, 16))
		return(host_fail("serpent share open"));
	for(i = 0u; i < 16u; i++)
		in1[i] = (uint8_t)(0xa5u + i * 17u);
	for(i = 0u; i < 16u; i++)
		in0[i] = (uint8_t)(pt[i] ^ in1[i]);
	if(mp_crypto_serpent_block_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
		return(host_fail("serpent share both"));
	for(i = 0u; i < 16u; i++)
		got[i] = (uint8_t)(o0[i] ^ o1[i]);
	if(!host_mem(got, expect, 16))
		return(host_fail("serpent share both open"));
	for(i = 0u; i < 16u; i++)
		in0[i] = (uint8_t)(expect[i] ^ in1[i]);
	if(mp_crypto_serpent_block_inv_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
		return(host_fail("serpent share inv"));
	for(i = 0u; i < 16u; i++)
		got[i] = (uint8_t)(o0[i] ^ o1[i]);
	if(!host_mem(got, pt, 16))
		return(host_fail("serpent share inv open"));
	mp_crypto_mask_stop(&rng);
	mp_crypto_serpent_free(&ctx);
	return(0);
}
#endif

int main(void) {
	mp_crypto_serpent_t ctx, other;
	uint8_t bad[16];
	unsigned int s, n;

	for(s = 0u; s < 8u; s++) {
		for(n = 0u; n < 16u; n++)
			ref_isbox[s][ref_sbox[s][n]] = (uint8_t)n;
	}
	if(generic_api())
		return(1);
	host_valid_n++;
	if(one_kat(kat_k128, 16, kat_pt, kat_c128) ||
		one_kat(kat_k192, 24, kat_pt, kat_c192) ||
		one_kat(kat_k256, 32, kat_pt, kat_c256))
		return(1);
	if(one_kat(kat_k128b, 16, kat_pt, kat_c128b) ||
		one_kat(kat_k192b, 24, kat_pt, kat_c192b) ||
		one_kat(kat_k256b, 32, kat_pt, kat_c256b))
		return(1);
	if(one_kat(kat_k128, 16, kat_pt2, kat2_c128) ||
		one_kat(kat_k192, 24, kat_pt2, kat2_c192) ||
		one_kat(kat_k256, 32, kat_pt2, kat2_c256))
		return(1);
	host_valid_n += 9;
	if(mp_crypto_serpent_init(&ctx, kat_k128, 16) != TRUE)
		return(host_fail("serpent keep init"));
	if(mp_crypto_serpent_init(&ctx, kat_k128, 15) != FALSE)
		return(host_fail("serpent reinit keeps"));
	{
		uint8_t ct[16];

		if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, ct) != 16 || !host_mem(ct, kat_c128, 16))
			return(host_fail("serpent kept key"));
	}
	host_invalid_n++;
	mp_crypto_serpent_free(&ctx);
	if(!wiped(&ctx))
		return(host_fail("serpent wipe"));
	memset(bad, 0x5a, sizeof(bad));
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent after free"));
	mp_crypto_serpent_free(&ctx);
	mp_crypto_serpent_free(NULL);
	host_valid_n++;
	if(mp_crypto_serpent_init(NULL, kat_k128, 16) != FALSE ||
		mp_crypto_serpent_init(&ctx, NULL, 16) != FALSE ||
		mp_crypto_serpent_init(&ctx, kat_k128, 0) != FALSE ||
		mp_crypto_serpent_init(&ctx, kat_k128, 15) != FALSE ||
		mp_crypto_serpent_init(&ctx, kat_k128, 17) != FALSE ||
		mp_crypto_serpent_init(&ctx, kat_k256, 31) != FALSE ||
		mp_crypto_serpent_init(&ctx, kat_k256, 33) != FALSE)
		return(host_fail("serpent keylen"));
	host_invalid_n += 7;
	memset(&ctx, 0, sizeof(ctx));
	memset(bad, 0x5a, sizeof(bad));
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent idle"));
	if(mp_crypto_serpent_update_block_inv(&ctx, kat_pt, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent idle inv"));
	host_invalid_n += 2;
	if(mp_crypto_serpent_init(&ctx, kat_k128, 16) != TRUE)
		return(host_fail("serpent neg init"));
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 15, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent short"));
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 0, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent empty"));
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 17, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent long"));
	if(mp_crypto_serpent_update_block(NULL, kat_pt, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent null upd"));
	if(mp_crypto_serpent_update_block(&ctx, NULL, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent null in"));
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, NULL) != 0)
		return(host_fail("serpent null out"));
	if(mp_crypto_serpent_update_block_inv(&ctx, kat_c128, 8, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent short inv"));
	host_invalid_n += 7;
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	if(mp_crypto_serpent_init(&other, kat_k128, 16) != FALSE || !wiped(&other))
		return(host_fail("serpent entropy init"));
	if(mp_crypto_serpent_update_block(&other, kat_pt, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent entropy idle"));
	test_mask_entropy_fail = 0;
	host_invalid_n += 2;
	test_mask_entropy_fail = 1;
	if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent entropy block"));
	if(mp_crypto_serpent_update_block_inv(&ctx, kat_c128, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("serpent entropy inv"));
	test_mask_entropy_fail = 0;
	{
		uint8_t ct[16];

		if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, ct) != 16 || !host_mem(ct, kat_c128, 16))
			return(host_fail("serpent entropy resume"));
	}
	host_invalid_n += 2;
	host_valid_n++;
	if(shares_one(kat_k128, 16, kat_pt, kat_c128) ||
		shares_one(kat_k192, 24, kat_pt, kat_c192) ||
		shares_one(kat_k256, 32, kat_pt, kat_c256) ||
		shares_one(kat_k128, 16, kat_pt2, kat2_c128))
		return(1);
	host_valid_n += 4;
#endif
	mp_crypto_serpent_free(&ctx);
	if(mp_crypto_serpent_init(&other, kat_k256, 32) != TRUE)
		return(host_fail("serpent other"));
	if(mp_crypto_serpent_init(&ctx, kat_k128, 16) != TRUE)
		return(host_fail("serpent both"));
	{
		uint8_t ct[16];

		if(mp_crypto_serpent_update_block(&ctx, kat_pt, 16, ct) != 16 || !host_mem(ct, kat_c128, 16))
			return(host_fail("serpent both enc"));
	}
	mp_crypto_serpent_free(&ctx);
	mp_crypto_serpent_free(&other);
	host_valid_n++;
	if(diff_one(16) || diff_one(24) || diff_one(32))
		return(1);
	host_valid_n++;
	printf("serpent diff %u enc+dec x3 ok\n", DIFF_N);
	host_report("serpent");
	return(0);
}
