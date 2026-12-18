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
 * Includes ascon_aead.c (and the shared permutation) for ctlint.
 * Ciphertexts are NIST SP 800-232 Ascon-AEAD128, LWC_AEAD_KAT,
 * key 000102030405060708090A0B0C0D0E0F, nonce 101112131415161718191A1B1C1D1E1F.
 * The CT field is ciphertext concatenated with the 16-byte tag. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MODE_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../ascon_aead.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../permutation/ascon/asconp.c"
#ifdef MP_CRYPTO_SCA
static unsigned int mask_starts;
static unsigned int fail_at_start;

static mp_ret_t count_mask_start(mp_crypto_mask_rng_t *rng) {
	mask_starts++;
	if(mask_starts == fail_at_start)
		return(FALSE);
	return(mp_crypto_mask_start(rng));
}

#define mp_crypto_mask_start count_mask_start
#endif
#include "../ascon_aead.c"
#ifdef MP_CRYPTO_SCA
#undef mp_crypto_mask_start
#endif

static int fail(const char *what) {
	fprintf(stderr, "ascon-aead %s\n", what);
	return(1);
}

static int from_hex(const char *s, uint8_t *out, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		unsigned int v = 0;
		char a = s[i * 2u];
		char b = s[i * 2u + 1u];
		if(a >= '0' && a <= '9')
			v = (unsigned int)(a - '0') << 4;
		else if(a >= 'a' && a <= 'f')
			v = (unsigned int)(a - 'a' + 10) << 4;
		else
			return(0);
		if(b >= '0' && b <= '9')
			v |= (unsigned int)(b - '0');
		else if(b >= 'a' && b <= 'f')
			v |= (unsigned int)(b - 'a' + 10);
		else
			return(0);
		out[i] = (uint8_t)v;
	}
	return(s[n * 2u] == 0);
}

static void ids(uint8_t key[16], uint8_t nonce[16]) {
	unsigned int i;

	for(i = 0; i < 16u; i++) {
		key[i] = (uint8_t)i;
		nonce[i] = (uint8_t)(0x10u + i);
	}
}

static int untouched(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		if(p[i] != 0xa5)
			return(0);
	}
	return(1);
}

static int kat(const char *name, const uint8_t *ad, unsigned int adlen, const uint8_t *pt, unsigned int ptlen, const char *cthex) {
	uint8_t key[16], nonce[16], ct[80], tag[16], back[80], expect[80];
	unsigned int n = (unsigned int)strlen(cthex) / 2u;

	if(n != ptlen + 16u || n > sizeof(expect) || !from_hex(cthex, expect, n))
		return(fail(name));
	ids(key, nonce);
	memset(ct, 0xa5, sizeof(ct));
	memset(tag, 0xa5, sizeof(tag));
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, ad, adlen, pt, ptlen, ptlen ? ct : NULL, tag, 16) != TRUE)
		return(fail(name));
	if(memcmp(ct, expect, ptlen) != 0 || memcmp(tag, expect + ptlen, 16) != 0)
		return(fail(name));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, ad, adlen, ptlen ? ct : NULL, ptlen, tag, 16, ptlen ? back : NULL) != TRUE)
		return(fail(name));
	if(ptlen && memcmp(back, pt, ptlen) != 0)
		return(fail(name));
	tag[15] ^= 1;
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, ad, adlen, ptlen ? ct : NULL, ptlen, tag, 16, ptlen ? back : NULL) != FALSE)
		return(fail(name));
	if(ptlen && !untouched(back, ptlen))
		return(fail(name));
	return(0);
}

static int roundtrip(unsigned int ptlen, unsigned int adlen, unsigned int taglen) {
	uint8_t key[16], nonce[16], ad[40], pt[40], ct[40], tag[16], back[40];
	unsigned int i;

	ids(key, nonce);
	for(i = 0; i < adlen; i++)
		ad[i] = (uint8_t)(0x30u + i);
	for(i = 0; i < ptlen; i++)
		pt[i] = (uint8_t)(0x20u + i);
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, adlen ? ad : NULL, adlen, ptlen ? pt : NULL, ptlen, ptlen ? ct : NULL, tag, taglen) != TRUE)
		return(fail("round"));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, adlen ? ad : NULL, adlen, ptlen ? ct : NULL, ptlen, tag, taglen, ptlen ? back : NULL) != TRUE)
		return(fail("round"));
	if(ptlen && memcmp(back, pt, ptlen) != 0)
		return(fail("round"));
	if(taglen < 16u)
		tag[taglen] = 0;
	tag[0] ^= 1;
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, adlen ? ad : NULL, adlen, ptlen ? ct : NULL, ptlen, tag, taglen, ptlen ? back : NULL) != FALSE)
		return(fail("round-tag"));
	if(ptlen && !untouched(back, ptlen))
		return(fail("round-tag"));
	return(0);
}

static int limits(void) {
	uint8_t key[32], nonce[16], pt[32], ct[32], tag[16], back[32], buf[48];
	unsigned int i;
	uint8_t one = 0xa5;

	ids(key, nonce);
	for(i = 16; i < 32u; i++)
		key[i] = 0xff;
	memset(pt, 0x20, sizeof(pt));
	memset(ct, 0xa5, sizeof(ct));
	memset(tag, 0xa5, sizeof(tag));
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_encrypt(NULL, 16, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("null-key"));
	if(mp_crypto_ascon_aead128_encrypt(key, 15, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("key-15"));
	if(mp_crypto_ascon_aead128_encrypt(key, 17, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("key-17"));
	if(mp_crypto_ascon_aead128_encrypt(key, 32, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("key-32"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 15, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("nonce"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, ct, tag, 3) != FALSE)
		return(fail("tag-3"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, ct, tag, 17) != FALSE)
		return(fail("tag-17"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 1, pt, 16, ct, tag, 16) != FALSE)
		return(fail("null-ad"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, NULL, 1, ct, tag, 16) != FALSE)
		return(fail("null-pt"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, NULL, tag, 16) != FALSE)
		return(fail("null-ct"));
	if(mp_crypto_ascon_aead128_nmask_encrypt(key, 16, key, 15, nonce, 16, NULL, 0, pt, 8, ct, tag, 16) != FALSE)
		return(fail("nmask-15"));
	if(mp_crypto_ascon_aead128_nmask_encrypt(key, 16, key, 0, nonce, 16, NULL, 0, pt, 8, ct, tag, 16) != FALSE)
		return(fail("nmask-0"));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 4, NULL) != FALSE)
		return(fail("null-open"));
	if(!untouched(ct, 32) || !untouched(tag, 16))
		return(fail("untouched"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, &one, (UINT64_C(1) << 54) + 1u, &one, tag, 16) != FALSE)
		return(fail("limit"));
	if(one != 0xa5 || !untouched(tag, 16))
		return(fail("limit"));
	memset(buf, 0xa5, sizeof(buf));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, buf, 16, buf + 1, tag, 16) != FALSE)
		return(fail("overlap"));
	if(!untouched(buf, sizeof(buf)) || !untouched(tag, 16))
		return(fail("overlap"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, buf, 16, buf, buf + 8, 16) != FALSE)
		return(fail("tag-overlap"));
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, key, tag, 16) != FALSE ||
		mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, ct, nonce, 16) != FALSE ||
		!untouched(ct, sizeof(ct)) || !untouched(tag, sizeof(tag)))
		return(fail("output overlaps key or nonce"));
	memcpy(buf, pt, 16);
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, buf, 16, buf, tag, 16) != TRUE)
		return(fail("inplace"));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, buf, 16, tag, 16, buf) != TRUE)
		return(fail("inplace"));
	if(memcmp(buf, pt, 16) != 0)
		return(fail("inplace"));
	if(mp_crypto_ascon_aead128_nmask_encrypt(key, 16, NULL, 16, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("nmask-null"));
	return(0);
}

static int nmask(void) {
	uint8_t key[16], mask[16], nonce[16], ad[1], pt[2], ct[2], tag[16], back[2];
	const char *thex = "02545daf06f8ded885143f1eb8617666";
	uint8_t expect[16];
	unsigned int i;

	ids(key, nonce);
	for(i = 0; i < 16u; i++)
		mask[i] = (uint8_t)(0xa0u + i);
	ad[0] = 0x30;
	pt[0] = 0x20;
	pt[1] = 0x21;
	if(!from_hex(thex, expect, 16))
		return(fail("nmask-hex"));
	if(mp_crypto_ascon_aead128_nmask_encrypt(key, 16, mask, 16, nonce, 16, ad, 1, pt, 2, ct, tag, 16) != TRUE)
		return(fail("nmask"));
	if(ct[0] != 0x06 || ct[1] != 0x6b || memcmp(tag, expect, 16) != 0)
		return(fail("nmask"));
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_nmask_decrypt(key, 16, mask, 16, nonce, 16, ad, 1, ct, 2, tag, 16, back) != TRUE)
		return(fail("nmask"));
	if(memcmp(back, pt, 2) != 0)
		return(fail("nmask"));
	tag[0] ^= 1;
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_ascon_aead128_nmask_decrypt(key, 16, mask, 16, nonce, 16, ad, 1, ct, 2, tag, 16, back) != FALSE)
		return(fail("nmask-tag"));
	if(!untouched(back, 2))
		return(fail("nmask-tag"));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, ad, 1, ct, 2, expect, 16, back) != FALSE)
		return(fail("nmask-plain"));
	if(!untouched(back, 2))
		return(fail("nmask-plain"));
	return(0);
}

static int trunc_tag(void) {
	uint8_t key[16], nonce[16], pt[17], ct[17], tag[16], shortt[16], back[17];
	unsigned int lens[7] = { 4u, 5u, 7u, 8u, 9u, 15u, 16u };
	unsigned int i;
	unsigned int n;

	ids(key, nonce);
	for(i = 0; i < sizeof(pt); i++)
		pt[i] = (uint8_t)(0x20u + i);
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 7, ct, tag, 16) != TRUE)
		return(fail("trunc-full"));
	for(i = 0; i < 7u; i++) {
		n = lens[i];
		memset(shortt, 0xa5, sizeof(shortt));
		memset(back, 0xa5, sizeof(back));
		if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 7, ct, shortt, n) != TRUE)
			return(fail("trunc"));
		if(memcmp(shortt, tag, n) != 0 || (n < 16u && shortt[n] != 0xa5))
			return(fail("trunc-prefix"));
		if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, shortt, n, back) != TRUE)
			return(fail("trunc-open"));
		if(memcmp(back, pt, 7) != 0)
			return(fail("trunc-open"));
		shortt[n - 1u] ^= 1u;
		memset(back, 0xa5, sizeof(back));
		if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, shortt, n, back) != FALSE)
			return(fail("trunc-bad"));
		if(!untouched(back, 7))
			return(fail("trunc-bad"));
	}
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int entropy(void) {
	uint8_t key[16], mask[16], nonce[16], pt[8], ct[8], tag[16], back[8];
	unsigned int i;

	ids(key, nonce);
	for(i = 0; i < 16u; i++)
		mask[i] = (uint8_t)(0xa0u + i);
	memset(pt, 0x20, sizeof(pt));
	memset(ct, 0xa5, sizeof(ct));
	memset(tag, 0xa5, sizeof(tag));
	memset(back, 0xa5, sizeof(back));
	test_mask_entropy_fail = 1;
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 7, ct, tag, 5) != FALSE)
		return(fail("entropy"));
	if(!untouched(ct, 8) || !untouched(tag, 16))
		return(fail("entropy"));
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 5, back) != FALSE)
		return(fail("entropy"));
	if(!untouched(back, 8))
		return(fail("entropy"));
	if(mp_crypto_ascon_aead128_nmask_encrypt(key, 16, mask, 16, nonce, 16, NULL, 0, pt, 7, ct, tag, 4) != FALSE)
		return(fail("entropy-nmask"));
	if(!untouched(ct, 8) || !untouched(tag, 16))
		return(fail("entropy-nmask"));
	if(mp_crypto_ascon_aead128_nmask_decrypt(key, 16, mask, 16, nonce, 16, NULL, 0, ct, 7, tag, 4, back) != FALSE)
		return(fail("entropy-nmask"));
	if(!untouched(back, 8))
		return(fail("entropy-nmask"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, NULL, 0, pt, 7, ct, tag, 5) != TRUE)
		return(fail("entropy-second-seal"));
	mask_starts = 0;
	fail_at_start = 2;
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 5, back) != FALSE ||
		mask_starts != 2 || !untouched(back, sizeof(back)))
		return(fail("entropy-second-open"));
	fail_at_start = 0;
	if(mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 5, back) != TRUE ||
		memcmp(pt, back, 7) != 0 || back[7] != 0xa5)
		return(fail("entropy-second-retry"));
	return(0);
}
#endif

int main(void) {
	uint8_t ad32[32], pt17[17];
	unsigned int i;
	const unsigned int lens[] = { 0, 1, 15, 16, 17, 31, 32, 33 };
	const uint8_t ad1 = 0x30;
	const uint8_t pt1 = 0x20;

	for(i = 0; i < 32u; i++)
		ad32[i] = (uint8_t)(0x30u + i);
	for(i = 0; i < 17u; i++)
		pt17[i] = (uint8_t)(0x20u + i);
	if(kat("c1", NULL, 0, NULL, 0, "4f9c278211bec9316bf68f46ee8b2ec6"))
		return(1);
	if(kat("c2", &ad1, 1, NULL, 0, "cccb674fe18a09a285d6ab11b35675c0"))
		return(1);
	if(kat("c33", ad32, 32, NULL, 0, "efc3e78b02ad9a80a6f0548c5b0bb5ba"))
		return(1);
	if(kat("c34", NULL, 0, &pt1, 1, "e8dd576aba1cd3e6fc704de02aedb79588"))
		return(1);
	if(kat("c529", NULL, 0, pt17, 16, "e8c3deee246cc5eae3e872313897a2bb9eaa915c9dd3245d77048f24d46d27a7"))
		return(1);
	if(kat("c562", NULL, 0, pt17, 17, "e8c3deee246cc5eae3e872313897a2bb60301002539d456275dd0b0ceab3b23844"))
		return(1);
	for(i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
		if(roundtrip(lens[i], 0, 16) || roundtrip(lens[i], 1, 16) || roundtrip(lens[i], 16, 16) || roundtrip(lens[i], 17, 4) || roundtrip(lens[i], 0, 8))
			return(1);
	}
	if(roundtrip(7, 3, 5) || roundtrip(9, 1, 9) || roundtrip(6, 0, 7) || roundtrip(10, 8, 15))
		return(1);
	if(limits() || nmask() || trunc_tag())
		return(1);
#ifdef MP_CRYPTO_SCA
	if(entropy())
		return(1);
#endif
	return(0);
}
