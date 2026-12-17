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
 * SM4 is one block per call. The table below is the GB/T 32907 oracle.
 * The firmware does not contain it. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_SM4
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_SM4
#include <mp.h>
#include "../sm4.h"
#include <crypto/cipher.h>
#include <crypto/ct.h>
#include <crypto/selftest.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../sm4.c"
#include "../../index.c"
#include "../../../selftest/cipher/sm4.c"

static const uint8_t kat_key[16] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef,
	0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10
};
static const uint8_t kat_ct[16] = {
	0x68, 0x1e, 0xdf, 0x34, 0xd2, 0x06, 0x96, 0x5e,
	0x86, 0xb3, 0xe9, 0x4f, 0x53, 0x6e, 0x42, 0x46
};
#if !defined(MP_CRYPTO_SCA) && !defined(__SANITIZE_ADDRESS__)
static const uint8_t kat_million[16] = {
	0x59, 0x52, 0x98, 0xc7, 0xc6, 0xfd, 0x27, 0x1f,
	0x04, 0x02, 0xf8, 0x04, 0xc3, 0x3d, 0x3f, 0x66
};
#endif

/* GB/T 32907 S-box. Oracle only. */
static const uint8_t ref_sbox[256] = {
	0xd6,0x90,0xe9,0xfe,0xcc,0xe1,0x3d,0xb7,0x16,0xb6,0x14,0xc2,0x28,0xfb,0x2c,0x05,
	0x2b,0x67,0x9a,0x76,0x2a,0xbe,0x04,0xc3,0xaa,0x44,0x13,0x26,0x49,0x86,0x06,0x99,
	0x9c,0x42,0x50,0xf4,0x91,0xef,0x98,0x7a,0x33,0x54,0x0b,0x43,0xed,0xcf,0xac,0x62,
	0xe4,0xb3,0x1c,0xa9,0xc9,0x08,0xe8,0x95,0x80,0xdf,0x94,0xfa,0x75,0x8f,0x3f,0xa6,
	0x47,0x07,0xa7,0xfc,0xf3,0x73,0x17,0xba,0x83,0x59,0x3c,0x19,0xe6,0x85,0x4f,0xa8,
	0x68,0x6b,0x81,0xb2,0x71,0x64,0xda,0x8b,0xf8,0xeb,0x0f,0x4b,0x70,0x56,0x9d,0x35,
	0x1e,0x24,0x0e,0x5e,0x63,0x58,0xd1,0xa2,0x25,0x22,0x7c,0x3b,0x01,0x21,0x78,0x87,
	0xd4,0x00,0x46,0x57,0x9f,0xd3,0x27,0x52,0x4c,0x36,0x02,0xe7,0xa0,0xc4,0xc8,0x9e,
	0xea,0xbf,0x8a,0xd2,0x40,0xc7,0x38,0xb5,0xa3,0xf7,0xf2,0xce,0xf9,0x61,0x15,0xa1,
	0xe0,0xae,0x5d,0xa4,0x9b,0x34,0x1a,0x55,0xad,0x93,0x32,0x30,0xf5,0x8c,0xb1,0xe3,
	0x1d,0xf6,0xe2,0x2e,0x82,0x66,0xca,0x60,0xc0,0x29,0x23,0xab,0x0d,0x53,0x4e,0x6f,
	0xd5,0xdb,0x37,0x45,0xde,0xfd,0x8e,0x2f,0x03,0xff,0x6a,0x72,0x6d,0x6c,0x5b,0x51,
	0x8d,0x1b,0xaf,0x92,0xbb,0xdd,0xbc,0x7f,0x11,0xd9,0x5c,0x41,0x1f,0x10,0x5a,0xd8,
	0x0a,0xc1,0x31,0x88,0xa5,0xcd,0x7b,0xbd,0x2d,0x74,0xd0,0x12,0xb8,0xe5,0xb4,0xb0,
	0x89,0x69,0x97,0x4a,0x0c,0x96,0x77,0x7e,0x65,0xb9,0xf1,0x09,0xc5,0x6e,0xc6,0x84,
	0x18,0xf0,0x7d,0xec,0x3a,0xdc,0x4d,0x20,0x79,0xee,0x5f,0x3e,0xd7,0xcb,0x39,0x48
};

static const uint8_t ref_pre[8] = { 0x4c, 0x28, 0x7d, 0xb9, 0x1a, 0x22, 0x50, 0x5d };
static const uint8_t ref_post[8] = { 0x48, 0x0e, 0x4c, 0x47, 0x65, 0x1d, 0xba, 0xd3 };
static const uint32_t ref_fk[4] = {
	0xa3b1bac6u, 0x56aa3350u, 0x677d9197u, 0xb27022dcu
};

static uint8_t ref_xtime(uint8_t a) {
	return((uint8_t)((a << 1) ^ ((a & 0x80u) ? 0x1bu : 0)));
}

static uint8_t ref_gmul(uint8_t a, uint8_t b) {
	uint8_t r = 0;
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		if(b & 1u)
			r ^= a;
		a = ref_xtime(a);
		b >>= 1;
	}
	return(r);
}

static uint8_t ref_inv(uint8_t a) {
	uint8_t r = 1, base = a;
	unsigned int e = 254;

	if(!a)
		return(0);
	while(e) {
		if(e & 1u)
			r = ref_gmul(r, base);
		base = ref_gmul(base, base);
		e >>= 1;
	}
	return(r);
}

static uint8_t ref_rotl8(uint8_t x, unsigned int n) {
	return((uint8_t)((x << n) | (x >> (8u - n))));
}

/* FIPS 197 S-box from the field, not from the Boyar-Peralta circuit. */
static uint8_t ref_aes(uint8_t x) {
	uint8_t y = ref_inv(x);

	return((uint8_t)(y ^ ref_rotl8(y, 1) ^ ref_rotl8(y, 2) ^ ref_rotl8(y, 3) ^ ref_rotl8(y, 4) ^ 0x63u));
}

static uint8_t ref_aff(const uint8_t *rows, uint8_t c, uint8_t x) {
	uint8_t y = c;
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		uint8_t v = (uint8_t)(rows[i] & x);

		v ^= (uint8_t)(v >> 4);
		v ^= (uint8_t)(v >> 2);
		v ^= (uint8_t)(v >> 1);
		y ^= (uint8_t)((v & 1u) << i);
	}
	return(y);
}

static int affines_match_table(void) {
	unsigned int x;

	for(x = 0; x < 256u; x++) {
		uint8_t y = ref_aff(ref_post, 0x6c, ref_aes(ref_aff(ref_pre, 0x3e, (uint8_t)x)));

		if(y != ref_sbox[x]) {
			fprintf(stderr, "sm4 affine %u -> %02x want %02x\n", x, y, ref_sbox[x]);
			return(1);
		}
	}
	return(0);
}

static uint32_t ref_ck(unsigned int i) {
	uint32_t w = 0;
	unsigned int j;

	for(j = 0; j < 4u; j++) {
		unsigned int n = (i << 2) + j;
		unsigned int b = (n << 2) + (n << 1) + n;

		w = (w << 8) | (b & 0xffu);
	}
	return(w);
}

static uint32_t ref_be(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void ref_put(uint8_t *p, uint32_t w) {
	p[0] = (uint8_t)(w >> 24);
	p[1] = (uint8_t)(w >> 16);
	p[2] = (uint8_t)(w >> 8);
	p[3] = (uint8_t)w;
}

static uint32_t ref_tau(uint32_t x) {
	return(((uint32_t)ref_sbox[x >> 24] << 24)
		| ((uint32_t)ref_sbox[(x >> 16) & 0xffu] << 16)
		| ((uint32_t)ref_sbox[(x >> 8) & 0xffu] << 8)
		| (uint32_t)ref_sbox[x & 0xffu]);
}

static uint32_t ref_l(uint32_t b) {
	return(b ^ ((b << 2) | (b >> 30)) ^ ((b << 10) | (b >> 22)) ^ ((b << 18) | (b >> 14)) ^ ((b << 24) | (b >> 8)));
}

static uint32_t ref_lp(uint32_t b) {
	return(b ^ ((b << 13) | (b >> 19)) ^ ((b << 23) | (b >> 9)));
}

static void ref_expand(uint32_t *rk, const uint8_t *key) {
	uint32_t k[4];
	unsigned int i;

	for(i = 0; i < 4u; i++)
		k[i] = ref_be(key + 4u * i) ^ ref_fk[i];
	for(i = 0; i < 32u; i++) {
		uint32_t t = k[0] ^ ref_lp(ref_tau(k[1] ^ k[2] ^ k[3] ^ ref_ck(i)));

		rk[i] = t;
		k[0] = k[1];
		k[1] = k[2];
		k[2] = k[3];
		k[3] = t;
	}
}

static void ref_crypt(const uint32_t *rk, const uint8_t *in, uint8_t *out, int inv) {
	uint32_t x[4];
	unsigned int r, i;

	for(i = 0; i < 4u; i++)
		x[i] = ref_be(in + 4u * i);
	for(r = 0; r < 32u; r++) {
		uint32_t key = inv ? rk[31u - r] : rk[r];
		uint32_t t = x[0] ^ ref_l(ref_tau(x[1] ^ x[2] ^ x[3] ^ key));

		x[0] = x[1];
		x[1] = x[2];
		x[2] = x[3];
		x[3] = t;
	}
	ref_put(out, x[3]);
	ref_put(out + 4, x[2]);
	ref_put(out + 8, x[1]);
	ref_put(out + 12, x[0]);
}

static uint32_t diff_state = 0x6D6F6E61u;

static uint32_t diff_rand(void) {
	uint32_t x = diff_state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	diff_state = x;
	return(x);
}

static void diff_fill(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)diff_rand();
}

#define DIFF_N 10000u

static int diff_one(void) {
	unsigned int n;
	uint32_t rk[32];
	uint8_t key[16], pt[16], ct[16], got[16], ref[16];
	mp_crypto_sm4_t ctx;

	memset(key, 0, sizeof(key));
	memset(pt, 0, sizeof(pt));
	ref_expand(rk, key);
	if(mp_crypto_sm4_init(&ctx, key, 16) != TRUE)
		return(host_fail("sm4 zero init"));
	ref_crypt(rk, pt, ref, 0);
	if(mp_crypto_sm4_update_block(&ctx, pt, 16, got) != 16 || memcmp(got, ref, 16) != 0)
		return(host_fail("sm4 zero enc"));
	ref_crypt(rk, got, ref, 1);
	if(mp_crypto_sm4_update_block_inv(&ctx, got, 16, pt) != 16 || memcmp(pt, key, 16) != 0)
		return(host_fail("sm4 zero dec"));
	mp_crypto_sm4_free(&ctx);
	for(n = 0; n < DIFF_N; n++) {
		diff_fill(key, 16);
		diff_fill(pt, 16);
		diff_fill(ct, 16);
		ref_expand(rk, key);
		if(mp_crypto_sm4_init(&ctx, key, 16) != TRUE)
			return(host_fail("sm4 diff init"));
		ref_crypt(rk, pt, ref, 0);
		if(mp_crypto_sm4_update_block(&ctx, pt, 16, got) != 16 || memcmp(got, ref, 16) != 0) {
			fprintf(stderr, "sm4 diff enc at %u\n", n);
			return(1);
		}
		ref_crypt(rk, ct, ref, 1);
		if(mp_crypto_sm4_update_block_inv(&ctx, ct, 16, got) != 16 || memcmp(got, ref, 16) != 0) {
			fprintf(stderr, "sm4 diff dec at %u\n", n);
			return(1);
		}
		mp_crypto_sm4_free(&ctx);
	}
	return(0);
}

static int wiped(const mp_crypto_sm4_t *ctx) {
	const uint8_t *p = (const uint8_t *)ctx;
	unsigned int i;

	for(i = 0; i < sizeof(*ctx); i++) {
		if(p[i])
			return(0);
	}
	return(1);
}

static int generic_api(void) {
	mp_crypto_cipher_t c;
	uint8_t ct[MP_CRYPTO_SM4_BLOCK], pt[MP_CRYPTO_SM4_BLOCK];
	const mp_crypto_cipher_algo_t *algo = mp_crypto_cipher_find("sm4");

	if(!algo || algo->block != sizeof(ct) || algo->keySize != sizeof(kat_key) ||
		mp_crypto_selftest_sm4() != YES)
		return(host_fail("sm4 generic metadata or self-test"));
	if(mp_crypto_cipher_init(&c, "SM4", kat_key, sizeof(kat_key) - 1) != FALSE ||
		mp_crypto_cipher_update_block(&c, kat_key, sizeof(kat_key), ct) != 0 ||
		mp_crypto_cipher_init(&c, "SM4", kat_key, sizeof(kat_key)) != TRUE)
		return(host_fail("sm4 generic init"));
	if(mp_crypto_cipher_update_block(&c, kat_key, sizeof(kat_key), ct) != sizeof(ct) ||
		!host_mem(ct, kat_ct, sizeof(ct)) ||
		mp_crypto_cipher_update_block_inv(&c, ct, sizeof(ct), pt) != sizeof(pt) ||
		!host_mem(pt, kat_key, sizeof(pt)))
		return(host_fail("sm4 generic block"));
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	memset(ct, 0xa5, sizeof(ct));
	if(mp_crypto_cipher_update_block(&c, kat_key, sizeof(kat_key), ct) != 0 || ct[0] != 0xa5 ||
		mp_crypto_cipher_init(&c, "SM4", kat_key, sizeof(kat_key)) != FALSE)
		return(host_fail("sm4 generic entropy failure"));
	test_mask_entropy_fail = 0;
#endif
	mp_crypto_cipher_free(&c);
	return(0);
}

int main(void) {
	mp_crypto_sm4_t ctx, other;
	uint8_t ct[16], pt[16], again[16], buf[16], bad[16];
	unsigned int i;
	uint32_t rk[32];
	uint8_t ref[16];

	if(generic_api() || affines_match_table())
		return(1);
	host_valid_n++;
	if(mp_crypto_sm4_init(&ctx, kat_key, 16) != TRUE)
		return(host_fail("sm4 kat init"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, ct) != 16 || !host_mem(ct, kat_ct, 16))
		return(host_fail("sm4 kat enc"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, again) != 16 || !host_mem(again, ct, 16))
		return(host_fail("sm4 kat repeat"));
	if(mp_crypto_sm4_update_block_inv(&ctx, ct, 16, pt) != 16 || !host_mem(pt, kat_key, 16))
		return(host_fail("sm4 kat dec"));
	memcpy(buf, kat_key, 16);
	if(mp_crypto_sm4_update_block(&ctx, buf, 16, buf) != 16 || !host_mem(buf, kat_ct, 16))
		return(host_fail("sm4 inplace"));
	host_valid_n += 4;
	memset(bad, 0x11, sizeof(bad));
	if(mp_crypto_sm4_init(&ctx, bad, 15) != FALSE)
		return(host_fail("sm4 reinit keeps"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, ct) != 16 || !host_mem(ct, kat_ct, 16))
		return(host_fail("sm4 kept key"));
	host_invalid_n++;
	mp_crypto_sm4_free(&ctx);
	if(!wiped(&ctx))
		return(host_fail("sm4 wipe"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, ct) != 0)
		return(host_fail("sm4 after free"));
	host_valid_n++;
	mp_crypto_sm4_free(&ctx);
	mp_crypto_sm4_free(NULL);
#if !defined(MP_CRYPTO_SCA) && !defined(__SANITIZE_ADDRESS__)
	if(mp_crypto_sm4_init(&ctx, kat_key, 16) != TRUE)
		return(host_fail("sm4 million init"));
	memcpy(buf, kat_key, 16);
	for(i = 0; i < 1000000u; i++) {
		if(mp_crypto_sm4_update_block(&ctx, buf, 16, buf) != 16)
			return(host_fail("sm4 million step"));
	}
	if(!host_mem(buf, kat_million, 16))
		return(host_fail("sm4 million"));
	mp_crypto_sm4_free(&ctx);
	host_valid_n++;
	printf("sm4 gbt million ok\n");
#else
	printf("sm4 gbt million skipped\n");
#endif
	if(mp_crypto_sm4_init(&ctx, kat_key, 16) != TRUE)
		return(host_fail("sm4 iter init"));
	memcpy(buf, kat_key, 16);
	for(i = 0; i < 32u; i++) {
		if(mp_crypto_sm4_update_block(&ctx, buf, 16, buf) != 16)
			return(host_fail("sm4 iter enc"));
	}
	for(i = 0; i < 32u; i++) {
		if(mp_crypto_sm4_update_block_inv(&ctx, buf, 16, buf) != 16)
			return(host_fail("sm4 iter dec"));
	}
	if(!host_mem(buf, kat_key, 16))
		return(host_fail("sm4 iter round"));
	mp_crypto_sm4_free(&ctx);
	host_valid_n++;
	if(mp_crypto_sm4_init(&other, kat_ct, 16) != TRUE)
		return(host_fail("sm4 other"));
	if(mp_crypto_sm4_init(&ctx, kat_key, 16) != TRUE)
		return(host_fail("sm4 both"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, ct) != 16 || !host_mem(ct, kat_ct, 16))
		return(host_fail("sm4 both enc"));
	mp_crypto_sm4_free(&ctx);
	mp_crypto_sm4_free(&other);
	host_valid_n++;
	ref_expand(rk, kat_key);
	ref_crypt(rk, kat_key, ref, 0);
	if(!host_mem(ref, kat_ct, 16))
		return(host_fail("sm4 ref kat"));
	host_valid_n++;
	if(diff_one())
		return(1);
	host_valid_n++;
	printf("sm4 diff %u enc+dec ok\n", DIFF_N);
	memset(bad, 0x11, sizeof(bad));
	if(mp_crypto_sm4_init(NULL, kat_key, 16) != FALSE)
		return(host_fail("sm4 null ctx"));
	if(mp_crypto_sm4_init(&ctx, NULL, 16) != FALSE)
		return(host_fail("sm4 null key"));
	if(mp_crypto_sm4_init(&ctx, bad, 0) != FALSE || mp_crypto_sm4_init(&ctx, bad, 15) != FALSE
		|| mp_crypto_sm4_init(&ctx, bad, 17) != FALSE || mp_crypto_sm4_init(&ctx, bad, 32) != FALSE)
		return(host_fail("sm4 keylen"));
	host_invalid_n += 6;
	memset(&ctx, 0, sizeof(ctx));
	memset(bad, 0x5a, sizeof(bad));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 idle"));
	if(mp_crypto_sm4_update_block_inv(&ctx, kat_key, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 idle inv"));
	host_invalid_n += 2;
	if(mp_crypto_sm4_init(&ctx, kat_key, 16) != TRUE)
		return(host_fail("sm4 neg init"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 15, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 short"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 0, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 empty"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 17, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 long"));
	if(mp_crypto_sm4_update_block(NULL, kat_key, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 null upd"));
	if(mp_crypto_sm4_update_block(&ctx, NULL, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 null in"));
	if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, NULL) != 0)
		return(host_fail("sm4 null out"));
	if(mp_crypto_sm4_update_block_inv(&ctx, kat_ct, 8, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("sm4 short inv"));
	host_invalid_n += 7;
#ifdef MP_CRYPTO_SCA
	{
		uint8_t in0[16], in1[16], o0[16], o1[16], got[16];
		mp_crypto_mask_rng_t rng;

		memset(bad, 0x5a, sizeof(bad));
		test_mask_entropy_fail = 1;
		if(mp_crypto_sm4_init(&other, kat_key, 16) != FALSE || !wiped(&other))
			return(host_fail("sm4 entropy init"));
		if(mp_crypto_sm4_update_block(&other, kat_key, 16, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("sm4 entropy idle"));
		test_mask_entropy_fail = 0;
		host_invalid_n += 2;
		test_mask_entropy_fail = 1;
		if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("sm4 entropy block"));
		if(mp_crypto_sm4_update_block_inv(&ctx, kat_ct, 16, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("sm4 entropy inv"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_sm4_update_block(&ctx, kat_key, 16, ct) != 16 || !host_mem(ct, kat_ct, 16))
			return(host_fail("sm4 entropy resume"));
		host_invalid_n += 2;
		host_valid_n++;
		if(mp_crypto_mask_start(&rng) != TRUE)
			return(host_fail("sm4 share rng"));
		if(mp_crypto_sm4_block_shares(&ctx, NULL, kat_key, NULL, o0, o1) != 0)
			return(host_fail("sm4 share null rng"));
		memset(o0, 0x5a, sizeof(o0));
		memset(o1, 0x5a, sizeof(o1));
		if(mp_crypto_sm4_block_shares(&ctx, NULL, kat_key, NULL, o0, o1) != 0 || o0[0] != 0x5a || o1[0] != 0x5a)
			return(host_fail("sm4 share null keep"));
		host_invalid_n++;
		if(mp_crypto_sm4_block_shares(&ctx, &rng, kat_key, NULL, o0, o1) != 16)
			return(host_fail("sm4 share pub"));
		for(i = 0; i < 16u; i++)
			got[i] = (uint8_t)(o0[i] ^ o1[i]);
		if(!host_mem(got, kat_ct, 16))
			return(host_fail("sm4 share open"));
		for(i = 0; i < 16u; i++)
			in1[i] = (uint8_t)(0xa5u + i * 17u);
		for(i = 0; i < 16u; i++)
			in0[i] = (uint8_t)(kat_key[i] ^ in1[i]);
		if(mp_crypto_sm4_block_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
			return(host_fail("sm4 share both"));
		for(i = 0; i < 16u; i++)
			got[i] = (uint8_t)(o0[i] ^ o1[i]);
		if(!host_mem(got, kat_ct, 16))
			return(host_fail("sm4 share both open"));
		for(i = 0; i < 16u; i++)
			in0[i] = (uint8_t)(kat_ct[i] ^ in1[i]);
		if(mp_crypto_sm4_block_inv_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
			return(host_fail("sm4 share inv"));
		for(i = 0; i < 16u; i++)
			got[i] = (uint8_t)(o0[i] ^ o1[i]);
		if(!host_mem(got, kat_key, 16))
			return(host_fail("sm4 share inv open"));
		mp_crypto_mask_stop(&rng);
		host_valid_n += 3;
	}
#endif
	mp_crypto_sm4_free(&ctx);
	host_report("sm4");
	return(0);
}
