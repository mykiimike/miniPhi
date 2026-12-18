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
 * Includes isap.c (and the shared permutation) for ctlint.
 * Ciphertexts are ISAP v2.0 LWC_AEAD_KAT, key = nonce = 000102...0F.
 * The CT field is ciphertext concatenated with the 16-byte tag. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MODE_ISAP
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../isap.h"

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
#include "../isap.c"
#ifdef MP_CRYPTO_SCA
#undef mp_crypto_mask_start
#endif

#include "kat.inc"

static int fail(const char *what) {
	fprintf(stderr, "isap %s\n", what);
	return(1);
}

static int from_hex(const char *s, uint8_t *out, unsigned int n) {
	unsigned int i;

	if(!n)
		return(s[0] == 0);
	for(i = 0; i < n; i++) {
		unsigned int v = 0;
		char a = s[i * 2u];
		char b = s[i * 2u + 1u];
		if(a >= '0' && a <= '9')
			v = (unsigned int)(a - '0') << 4;
		else if(a >= 'A' && a <= 'F')
			v = (unsigned int)(a - 'A' + 10) << 4;
		else if(a >= 'a' && a <= 'f')
			v = (unsigned int)(a - 'a' + 10) << 4;
		else
			return(0);
		if(b >= '0' && b <= '9')
			v |= (unsigned int)(b - '0');
		else if(b >= 'A' && b <= 'F')
			v |= (unsigned int)(b - 'A' + 10);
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
		nonce[i] = (uint8_t)i;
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

typedef mp_ret_t (*enc_fn)(const void *, unsigned int, const void *, unsigned int, const void *, uint64_t, const void *, uint64_t, uint8_t *, uint8_t *, unsigned int);
typedef mp_ret_t (*dec_fn)(const void *, unsigned int, const void *, unsigned int, const void *, uint64_t, const void *, uint64_t, const void *, unsigned int, uint8_t *);

static int kat_one(const char *name, enc_fn enc, dec_fn dec, unsigned int ptlen, unsigned int adlen, const char *pthex, const char *adhex, const char *cthex) {
	uint8_t key[16], nonce[16], ad[40], pt[40], ct[40], tag[16], back[40], expect[56];
	unsigned int n = (unsigned int)strlen(cthex) / 2u;

	if(n != ptlen + 16u || n > sizeof(expect) || ptlen > sizeof(pt) || adlen > sizeof(ad))
		return(fail(name));
	if(!from_hex(cthex, expect, n) || !from_hex(pthex, pt, ptlen) || !from_hex(adhex, ad, adlen))
		return(fail(name));
	ids(key, nonce);
	memset(ct, 0xa5, sizeof(ct));
	memset(tag, 0xa5, sizeof(tag));
	memset(back, 0xa5, sizeof(back));
	if(enc(key, 16, nonce, 16, adlen ? ad : NULL, adlen, ptlen ? pt : NULL, ptlen, ptlen ? ct : NULL, tag, 16) != TRUE)
		return(fail(name));
	if((ptlen && memcmp(ct, expect, ptlen) != 0) || memcmp(tag, expect + ptlen, 16) != 0)
		return(fail(name));
	if(dec(key, 16, nonce, 16, adlen ? ad : NULL, adlen, ptlen ? ct : NULL, ptlen, tag, 16, ptlen ? back : NULL) != TRUE)
		return(fail(name));
	if(ptlen && memcmp(back, pt, ptlen) != 0)
		return(fail(name));
	tag[15] ^= 1;
	memset(back, 0xa5, sizeof(back));
	if(dec(key, 16, nonce, 16, adlen ? ad : NULL, adlen, ptlen ? ct : NULL, ptlen, tag, 16, ptlen ? back : NULL) != FALSE)
		return(fail(name));
	if(ptlen && !untouched(back, ptlen))
		return(fail(name));
	return(0);
}

static int run_kats(const char *name, enc_fn enc, dec_fn dec, const void *tab, unsigned int n, unsigned int stride_unused) {
	unsigned int i;
	const struct { unsigned int ptlen, adlen; const char *pt, *ad, *ct; } *rows = tab;

	(void)stride_unused;
	for(i = 0; i < n; i++) {
		if(kat_one(name, enc, dec, rows[i].ptlen, rows[i].adlen, rows[i].pt, rows[i].ad, rows[i].ct))
			return(1);
	}
	return(0);
}

static int limits(void) {
	uint8_t key[16], nonce[16], pt[16], ct[16], tag[16], back[16], buf[48];
	uint8_t one = 0xa5;

	ids(key, nonce);
	memset(pt, 0x20, sizeof(pt));
	memset(ct, 0xa5, sizeof(ct));
	memset(tag, 0xa5, sizeof(tag));
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_isap_aead_encrypt(NULL, 16, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("null-key"));
	if(mp_crypto_isap_aead_encrypt(key, 15, nonce, 16, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("key-15"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 15, NULL, 0, pt, 16, ct, tag, 16) != FALSE)
		return(fail("nonce"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, ct, tag, 15) != FALSE)
		return(fail("tag-15"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 1, pt, 16, ct, tag, 16) != FALSE)
		return(fail("null-ad"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, NULL, 1, ct, tag, 16) != FALSE)
		return(fail("null-pt"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, NULL, tag, 16) != FALSE)
		return(fail("null-ct"));
	if(mp_crypto_isap_aead_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 16, NULL) != FALSE)
		return(fail("null-open"));
	if(!untouched(ct, 16) || !untouched(tag, 16))
		return(fail("untouched"));
	memset(buf, 0xa5, sizeof(buf));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, buf, 16, buf + 1, tag, 16) != FALSE)
		return(fail("overlap"));
	if(!untouched(buf, sizeof(buf)) || !untouched(tag, 16))
		return(fail("overlap"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, buf, 16, buf, buf + 8, 16) != FALSE)
		return(fail("tag-overlap"));
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, key, tag, 16) != FALSE ||
		mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, pt, 16, ct, nonce, 16) != FALSE ||
		!untouched(ct, sizeof(ct)) || !untouched(tag, sizeof(tag)))
		return(fail("output overlaps key or nonce"));
	memcpy(buf, pt, 16);
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, buf, 16, buf, tag, 16) != TRUE)
		return(fail("inplace"));
	if(mp_crypto_isap_aead_decrypt(key, 16, nonce, 16, NULL, 0, buf, 16, tag, 16, buf) != TRUE)
		return(fail("inplace"));
	if(memcmp(buf, pt, 16) != 0)
		return(fail("inplace"));
	(void)one;
	return(0);
}

#ifdef MP_CRYPTO_SCA
static int entropy(void) {
	uint8_t key[16], nonce[16], pt[8], ct[8], tag[16], back[8];

	ids(key, nonce);
	memset(pt, 0x20, sizeof(pt));
	memset(ct, 0xa5, sizeof(ct));
	memset(tag, 0xa5, sizeof(tag));
	memset(back, 0xa5, sizeof(back));
	test_mask_entropy_fail = 1;
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, pt, 7, ct, tag, 16) != FALSE)
		return(fail("entropy"));
	if(!untouched(ct, 8) || !untouched(tag, 16))
		return(fail("entropy"));
	if(mp_crypto_isap_aead_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 16, back) != FALSE)
		return(fail("entropy"));
	if(!untouched(back, 8))
		return(fail("entropy"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_isap_aead_encrypt(key, 16, nonce, 16, NULL, 0, pt, 7, ct, tag, 16) != TRUE)
		return(fail("entropy-second-seal"));
	mask_starts = 0;
	fail_at_start = 2;
	if(mp_crypto_isap_aead_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 16, back) != FALSE ||
		mask_starts != 2 || !untouched(back, sizeof(back)))
		return(fail("entropy-second-open"));
	fail_at_start = 0;
	if(mp_crypto_isap_aead_decrypt(key, 16, nonce, 16, NULL, 0, ct, 7, tag, 16, back) != TRUE ||
		memcmp(pt, back, 7) != 0 || back[7] != 0xa5)
		return(fail("entropy-second-retry"));
	return(0);
}
#endif

int main(void) {
	if(run_kats("a128a", mp_crypto_isap_aead_encrypt, mp_crypto_isap_aead_decrypt, kat_a128a, kat_a128a_n, 0))
		return(1);
	if(run_kats("a128", mp_crypto_isap_a128_encrypt, mp_crypto_isap_a128_decrypt, kat_a128, kat_a128_n, 0))
		return(1);
	if(limits())
		return(1);
#ifdef MP_CRYPTO_SCA
	if(entropy())
		return(1);
#endif
	return(0);
}
