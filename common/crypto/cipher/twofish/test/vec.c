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
 * Known answers are the Twofish AES submission ECB tables
 * (ecb_tbl.txt I=1, I=2, I=3 and ecb_ival.txt), as published at
 * https://www.schneier.com/wp-content/uploads/2015/12/ecb_ival.txt
 * which embeds both files. One vector of each key length was also
 * checked against Niels Ferguson's twofish 0.3.0 (exp_Twofish_encrypt)
 * before these constants were copied in. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_TWOFISH
#ifndef MP_CRYPTO_TWOFISH_BITS
#define MP_CRYPTO_TWOFISH_BITS 128
#endif
#include <mp.h>
#include "../twofish.h"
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

#include "../twofish.c"
#include "../../index.c"
#include "../../../selftest/cipher/twofish.c"

/* ecb_tbl.txt I=1: zero key, zero plaintext. */
static const uint8_t z128_ct[16] = {
	0x9f, 0x58, 0x9f, 0x5c, 0xf6, 0x12, 0x2c, 0x32, 0xb6, 0xbf, 0xec, 0x2f, 0x2a, 0xe8, 0xc3, 0x5a
};
static const uint8_t z192_ct[16] = {
	0xef, 0xa7, 0x1f, 0x78, 0x89, 0x65, 0xbd, 0x44, 0x53, 0xf8, 0x60, 0x17, 0x8f, 0xc1, 0x91, 0x01
};
static const uint8_t z256_ct[16] = {
	0x57, 0xff, 0x73, 0x9d, 0x4d, 0xc9, 0x2c, 0x1b, 0xd7, 0xfc, 0x01, 0x70, 0x0c, 0xc8, 0x21, 0x6f
};
/* ecb_tbl.txt I=2: same zero key, plaintext is the I=1 ciphertext. */
static const uint8_t z128_ct2[16] = {
	0xd4, 0x91, 0xdb, 0x16, 0xe7, 0xb1, 0xc3, 0x9e, 0x86, 0xcb, 0x08, 0x6b, 0x78, 0x9f, 0x54, 0x19
};
static const uint8_t z192_ct2[16] = {
	0x88, 0xb2, 0xb2, 0x70, 0x6b, 0x10, 0x5e, 0x36, 0xb4, 0x46, 0xbb, 0x6d, 0x73, 0x1a, 0x1e, 0x88
};
static const uint8_t z256_ct2[16] = {
	0xd4, 0x3b, 0xb7, 0x55, 0x6e, 0xa3, 0x2e, 0x46, 0xf2, 0xa2, 0x82, 0xb7, 0xd4, 0x5b, 0x4e, 0x0d
};
/* ecb_tbl.txt I=3: non-zero key and non-zero plaintext.
 * 192-bit key is the 128-bit I=1 ciphertext followed by 8 zero bytes.
 * 256-bit key is the 128-bit I=1 ciphertext followed by 16 zero bytes. */
static const uint8_t i3_128_key[16] = {
	0x9f, 0x58, 0x9f, 0x5c, 0xf6, 0x12, 0x2c, 0x32, 0xb6, 0xbf, 0xec, 0x2f, 0x2a, 0xe8, 0xc3, 0x5a
};
static const uint8_t i3_128_pt[16] = {
	0xd4, 0x91, 0xdb, 0x16, 0xe7, 0xb1, 0xc3, 0x9e, 0x86, 0xcb, 0x08, 0x6b, 0x78, 0x9f, 0x54, 0x19
};
static const uint8_t i3_128_ct[16] = {
	0x01, 0x9f, 0x98, 0x09, 0xde, 0x17, 0x11, 0x85, 0x8f, 0xaa, 0xc3, 0xa3, 0xba, 0x20, 0xfb, 0xc3
};
static const uint8_t i3_192_key[24] = {
	0xef, 0xa7, 0x1f, 0x78, 0x89, 0x65, 0xbd, 0x44, 0x53, 0xf8, 0x60, 0x17, 0x8f, 0xc1, 0x91, 0x01,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t i3_192_pt[16] = {
	0x88, 0xb2, 0xb2, 0x70, 0x6b, 0x10, 0x5e, 0x36, 0xb4, 0x46, 0xbb, 0x6d, 0x73, 0x1a, 0x1e, 0x88
};
static const uint8_t i3_192_ct[16] = {
	0x39, 0xda, 0x69, 0xd6, 0xba, 0x49, 0x97, 0xd5, 0x85, 0xb6, 0xdc, 0x07, 0x3c, 0xa3, 0x41, 0xb2
};
static const uint8_t i3_256_key[32] = {
	0x57, 0xff, 0x73, 0x9d, 0x4d, 0xc9, 0x2c, 0x1b, 0xd7, 0xfc, 0x01, 0x70, 0x0c, 0xc8, 0x21, 0x6f,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t i3_256_pt[16] = {
	0xd4, 0x3b, 0xb7, 0x55, 0x6e, 0xa3, 0x2e, 0x46, 0xf2, 0xa2, 0x82, 0xb7, 0xd4, 0x5b, 0x4e, 0x0d
};
static const uint8_t i3_256_ct[16] = {
	0x90, 0xaf, 0xe9, 0x1b, 0xb2, 0x88, 0x54, 0x4f, 0x2c, 0x32, 0xdc, 0x23, 0x9b, 0x26, 0x35, 0xe6
};
/* ecb_ival.txt: non-zero key, zero plaintext. */
static const uint8_t ival_192_key[24] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
	0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77
};
static const uint8_t ival_192_ct[16] = {
	0xcf, 0xd1, 0xd2, 0xe5, 0xa9, 0xbe, 0x9c, 0xdf, 0x50, 0x1f, 0x13, 0xb8, 0x92, 0xbd, 0x22, 0x48
};
static const uint8_t ival_256_key[32] = {
	0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
	0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
};
static const uint8_t ival_256_ct[16] = {
	0x37, 0x52, 0x7b, 0xe0, 0x05, 0x23, 0x34, 0xb8, 0x9f, 0x0c, 0xfc, 0xca, 0xe8, 0x7c, 0xfa, 0x20
};

static int wiped(const mp_crypto_twofish_t *ctx) {
	const uint8_t *p = (const uint8_t *)ctx;
	unsigned int i;

	for(i = 0; i < sizeof(*ctx); i++) {
		if(p[i])
			return(0);
	}
	return(1);
}

static int kat_pair(const char *name, const uint8_t *key, unsigned int keylen, const uint8_t *pt, const uint8_t *ct) {
	mp_crypto_twofish_t ctx;
	uint8_t out[16], back[16];

	if(mp_crypto_twofish_init(&ctx, key, keylen) != TRUE)
		return(host_fail(name));
	if(mp_crypto_twofish_update_block(&ctx, pt, 16, out) != 16 || !host_mem(out, ct, 16))
		return(host_fail(name));
	if(mp_crypto_twofish_update_block_inv(&ctx, ct, 16, back) != 16 || !host_mem(back, pt, 16))
		return(host_fail(name));
	mp_crypto_twofish_free(&ctx);
	host_valid_n++;
	return(0);
}

static int generic_api(void) {
	mp_crypto_cipher_t c;
	uint8_t ct[16], pt[16], zero[16];
	const mp_crypto_cipher_algo_t *algo = mp_crypto_cipher_find("twofish");

	memset(zero, 0, sizeof(zero));
	if(!algo || strcmp(algo->name, "TWOFISH") != 0 || algo->block != 16 ||
		algo->keySize != MP_CRYPTO_TWOFISH_KEY || mp_crypto_selftest_twofish() != YES)
		return(host_fail("twofish generic metadata or self-test"));
	if(!mp_crypto_cipher_find("TWOFISH") || !mp_crypto_cipher_find("Twofish"))
		return(host_fail("twofish generic names"));
	memset(ct, 0x5a, sizeof(ct));
	if(mp_crypto_cipher_init(&c, "TWOFISH", zero, MP_CRYPTO_TWOFISH_KEY - 1) != FALSE ||
		mp_crypto_cipher_update_block(&c, zero, 16, ct) != 0 || ct[0] != 0x5a)
		return(host_fail("twofish generic bad length"));
	if(mp_crypto_cipher_init(&c, "twofish", zero, MP_CRYPTO_TWOFISH_KEY) != TRUE)
		return(host_fail("twofish generic init"));
	if(mp_crypto_cipher_update_block(&c, zero, 16, ct) != 16 || !host_mem(ct, z128_ct, 16) ||
		mp_crypto_cipher_update_block_inv(&c, ct, 16, pt) != 16 || !host_mem(pt, zero, 16))
		return(host_fail("twofish generic block"));
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	memset(ct, 0xa5, sizeof(ct));
	if(mp_crypto_cipher_update_block(&c, zero, 16, ct) != 0 || ct[0] != 0xa5 ||
		mp_crypto_cipher_init(&c, "twofish", zero, MP_CRYPTO_TWOFISH_KEY) != FALSE)
		return(host_fail("twofish generic entropy failure"));
	test_mask_entropy_fail = 0;
#endif
	mp_crypto_cipher_free(&c);
	host_valid_n++;
	return(0);
}

int main(void) {
	mp_crypto_twofish_t ctx, other;
	uint8_t zero[32], ct[16], pt[16], buf[16], bad[16], again[16];

	memset(zero, 0, sizeof(zero));
	if(generic_api())
		return(1);
	if(kat_pair("twofish z128", zero, 16, zero, z128_ct))
		return(1);
	if(kat_pair("twofish z192", zero, 24, zero, z192_ct))
		return(1);
	if(kat_pair("twofish z256", zero, 32, zero, z256_ct))
		return(1);
	if(kat_pair("twofish z128 second", zero, 16, z128_ct, z128_ct2))
		return(1);
	if(kat_pair("twofish z192 second", zero, 24, z192_ct, z192_ct2))
		return(1);
	if(kat_pair("twofish z256 second", zero, 32, z256_ct, z256_ct2))
		return(1);
	if(kat_pair("twofish i3-128", i3_128_key, 16, i3_128_pt, i3_128_ct))
		return(1);
	if(kat_pair("twofish i3-192", i3_192_key, 24, i3_192_pt, i3_192_ct))
		return(1);
	if(kat_pair("twofish i3-256", i3_256_key, 32, i3_256_pt, i3_256_ct))
		return(1);
	if(kat_pair("twofish ival-192", ival_192_key, 24, zero, ival_192_ct))
		return(1);
	if(kat_pair("twofish ival-256", ival_256_key, 32, zero, ival_256_ct))
		return(1);
	if(mp_crypto_twofish_init(&ctx, zero, 16) != TRUE)
		return(host_fail("twofish second init"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 16, ct) != 16 || !host_mem(ct, z128_ct, 16))
		return(host_fail("twofish first block"));
	if(mp_crypto_twofish_update_block(&ctx, ct, 16, again) != 16 || !host_mem(again, z128_ct2, 16))
		return(host_fail("twofish second block"));
	if(mp_crypto_twofish_update_block_inv(&ctx, again, 16, pt) != 16 || !host_mem(pt, ct, 16))
		return(host_fail("twofish second back"));
	memcpy(buf, zero, 16);
	if(mp_crypto_twofish_update_block(&ctx, buf, 16, buf) != 16 || !host_mem(buf, z128_ct, 16))
		return(host_fail("twofish inplace"));
	host_valid_n += 2;
	memset(bad, 0x11, sizeof(bad));
	if(mp_crypto_twofish_init(&ctx, bad, 15) != FALSE)
		return(host_fail("twofish reinit keeps"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 16, ct) != 16 || !host_mem(ct, z128_ct, 16))
		return(host_fail("twofish kept key"));
	host_invalid_n++;
	mp_crypto_twofish_free(&ctx);
	if(!wiped(&ctx))
		return(host_fail("twofish wipe"));
	memset(bad, 0x5a, sizeof(bad));
	if(mp_crypto_twofish_update_block(&ctx, zero, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish after free"));
	host_valid_n++;
	mp_crypto_twofish_free(&ctx);
	mp_crypto_twofish_free(NULL);
	if(mp_crypto_twofish_init(NULL, zero, 16) != FALSE)
		return(host_fail("twofish null ctx"));
	if(mp_crypto_twofish_init(&ctx, NULL, 16) != FALSE)
		return(host_fail("twofish null key"));
	if(mp_crypto_twofish_init(&ctx, bad, 0) != FALSE || mp_crypto_twofish_init(&ctx, bad, 15) != FALSE
		|| mp_crypto_twofish_init(&ctx, bad, 17) != FALSE || mp_crypto_twofish_init(&ctx, bad, 31) != FALSE
		|| mp_crypto_twofish_init(&ctx, bad, 33) != FALSE)
		return(host_fail("twofish keylen"));
	host_invalid_n += 7;
	memset(&ctx, 0, sizeof(ctx));
	memset(bad, 0x5a, sizeof(bad));
	if(mp_crypto_twofish_update_block(&ctx, zero, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish idle"));
	if(mp_crypto_twofish_update_block_inv(&ctx, zero, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish idle inv"));
	host_invalid_n += 2;
	if(mp_crypto_twofish_init(&ctx, zero, 16) != TRUE)
		return(host_fail("twofish neg init"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 15, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish short"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 0, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish empty"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 17, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish long"));
	if(mp_crypto_twofish_update_block(NULL, zero, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish null upd"));
	if(mp_crypto_twofish_update_block(&ctx, NULL, 16, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish null in"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 16, NULL) != 0)
		return(host_fail("twofish null out"));
	if(mp_crypto_twofish_update_block_inv(&ctx, z128_ct, 8, bad) != 0 || bad[0] != 0x5a)
		return(host_fail("twofish short inv"));
	host_invalid_n += 7;
	if(mp_crypto_twofish_init(&other, i3_128_key, 16) != TRUE)
		return(host_fail("twofish other"));
	if(mp_crypto_twofish_update_block(&ctx, zero, 16, ct) != 16 || !host_mem(ct, z128_ct, 16))
		return(host_fail("twofish both"));
	if(mp_crypto_twofish_update_block(&other, i3_128_pt, 16, ct) != 16 || !host_mem(ct, i3_128_ct, 16))
		return(host_fail("twofish other enc"));
	/* A second block under the non-zero key, then the inverse. The ciphertext
	 * of that second block is not a published vector. */
	if(mp_crypto_twofish_update_block(&other, i3_128_ct, 16, buf) != 16)
		return(host_fail("twofish other second"));
	if(mp_crypto_twofish_update_block_inv(&other, buf, 16, again) != 16 || !host_mem(again, i3_128_ct, 16))
		return(host_fail("twofish other second back"));
	mp_crypto_twofish_free(&other);
	host_valid_n++;
#ifdef MP_CRYPTO_SCA
	{
		uint8_t in0[16], in1[16], o0[16], o1[16], got[16];
		mp_crypto_mask_rng_t rng;
		unsigned int i;

		memset(bad, 0x5a, sizeof(bad));
		memset(&other, 0xa5, sizeof(other));
		test_mask_entropy_fail = 1;
		if(mp_crypto_twofish_init(&other, zero, 16) != FALSE || !wiped(&other))
			return(host_fail("twofish entropy init"));
		if(mp_crypto_twofish_update_block(&other, zero, 16, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("twofish entropy idle"));
		test_mask_entropy_fail = 0;
		host_invalid_n += 2;
		test_mask_entropy_fail = 1;
		if(mp_crypto_twofish_update_block(&ctx, zero, 16, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("twofish entropy block"));
		if(mp_crypto_twofish_update_block_inv(&ctx, z128_ct, 16, bad) != 0 || bad[0] != 0x5a)
			return(host_fail("twofish entropy inv"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_twofish_update_block(&ctx, zero, 16, ct) != 16 || !host_mem(ct, z128_ct, 16))
			return(host_fail("twofish entropy resume"));
		host_invalid_n += 2;
		host_valid_n++;
		if(mp_crypto_mask_start(&rng) != TRUE)
			return(host_fail("twofish share rng"));
		memset(o0, 0x5a, sizeof(o0));
		memset(o1, 0x5a, sizeof(o1));
		if(mp_crypto_twofish_block_shares(&ctx, NULL, zero, NULL, o0, o1) != 0 || o0[0] != 0x5a || o1[0] != 0x5a)
			return(host_fail("twofish share null rng"));
		host_invalid_n++;
		if(mp_crypto_twofish_block_shares(&ctx, &rng, zero, NULL, o0, o1) != 16)
			return(host_fail("twofish share pub"));
		for(i = 0; i < 16u; i++)
			got[i] = (uint8_t)(o0[i] ^ o1[i]);
		if(!host_mem(got, z128_ct, 16))
			return(host_fail("twofish share open"));
		for(i = 0; i < 16u; i++)
			in1[i] = (uint8_t)(0xa5u + i * 17u);
		for(i = 0; i < 16u; i++)
			in0[i] = (uint8_t)(zero[i] ^ in1[i]);
		if(mp_crypto_twofish_block_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
			return(host_fail("twofish share both"));
		for(i = 0; i < 16u; i++)
			got[i] = (uint8_t)(o0[i] ^ o1[i]);
		if(!host_mem(got, z128_ct, 16))
			return(host_fail("twofish share both open"));
		for(i = 0; i < 16u; i++)
			in0[i] = (uint8_t)(z128_ct[i] ^ in1[i]);
		if(mp_crypto_twofish_block_inv_shares(&ctx, &rng, in0, in1, o0, o1) != 16)
			return(host_fail("twofish share inv"));
		for(i = 0; i < 16u; i++)
			got[i] = (uint8_t)(o0[i] ^ o1[i]);
		if(!host_mem(got, zero, 16))
			return(host_fail("twofish share inv open"));
		mp_crypto_mask_stop(&rng);
		host_valid_n += 3;
	}
#endif
	mp_crypto_twofish_free(&ctx);
	host_report("twofish");
	return(0);
}
