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

/* Host check of the masking gadgets against the plain operations. Always
 * built with MP_CRYPTO_SCA, whatever the pass. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#include <mp.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static int fail(const char *what) {
	fprintf(stderr, "mask: %s\n", what);
	return(1);
}

static uint32_t _split(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t v) {
	x[1] = mp_crypto_mask_word(rng);
	x[0] = v ^ x[1];
	return(v);
}

static const uint32_t _q[] = { 3329u, 8380417u, 12289u, 2u, 7u };
static const unsigned int _k[] = { 1u, 2u, 13u, 15u, 16u, 31u, 32u };

int main(void) {
	mp_crypto_mask_rng_t rng;
	uint32_t a[2], b[2], z[2], va, vb, m;
	uint64_t a64[2], b64[2], z64[2], wa, wb;
	unsigned int i, j;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(fail("start"));
	for(i = 0; i < 20000; i++) {
		va = _split(&rng, a, mp_crypto_mask_word(&rng) >> (i & 31));
		vb = _split(&rng, b, mp_crypto_mask_word(&rng) >> ((i >> 5) & 31));
		mp_crypto_mask_and(&rng, z, a, b);
		if((z[0] ^ z[1]) != (va & vb))
			return(fail("and"));
		mp_crypto_mask_add(&rng, z, a, b);
		if((z[0] ^ z[1]) != (uint32_t)(va + vb))
			return(fail("add"));
		mp_crypto_mask_sub(&rng, z, a, b);
		if((z[0] ^ z[1]) != (uint32_t)(va - vb))
			return(fail("sub"));
		mp_crypto_mask_and(&rng, a, a, a);
		if((a[0] ^ a[1]) != va)
			return(fail("and alias"));
		mp_crypto_mask_refresh(&rng, a);
		if((a[0] ^ a[1]) != va)
			return(fail("refresh"));
		z[0] = a[0];
		z[1] = a[1];
		if(mp_crypto_mask_is_zero(&rng, z) != (va == 0))
			return(fail("is_zero"));
		_split(&rng, z, 0);
		if(mp_crypto_mask_is_zero(&rng, z) != 1)
			return(fail("is_zero 0"));
		_split(&rng, z, 1u << (i & 31));
		if(mp_crypto_mask_is_zero(&rng, z) != 0)
			return(fail("is_zero bit"));

		wa = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
		wb = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
		wa >>= i & 63;
		a64[1] = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
		a64[0] = wa ^ a64[1];
		b64[1] = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
		b64[0] = wb ^ b64[1];
		mp_crypto_mask_and64(&rng, z64, a64, b64);
		if((z64[0] ^ z64[1]) != (wa & wb))
			return(fail("and64"));
		mp_crypto_mask_add64(&rng, z64, a64, b64);
		if((z64[0] ^ z64[1]) != (uint64_t)(wa + wb))
			return(fail("add64"));
		mp_crypto_mask_refresh64(&rng, a64);
		if((a64[0] ^ a64[1]) != wa)
			return(fail("refresh64"));

		for(j = 0; j < sizeof(_k) / sizeof(_k[0]); j++) {
			m = _k[j] >= 32 ? 0xFFFFFFFFu : ((1u << _k[j]) - 1u);
			va = mp_crypto_mask_word(&rng) & m;
			a[1] = mp_crypto_mask_word(&rng) & m;
			a[0] = (va - a[1]) & m;
			mp_crypto_mask_a2b(&rng, a, _k[j]);
			if(((a[0] ^ a[1]) & m) != va || (a[0] & ~m) || (a[1] & ~m))
				return(fail("a2b"));
			mp_crypto_mask_b2a(&rng, a, _k[j]);
			if(((a[0] + a[1]) & m) != va || (a[0] & ~m) || (a[1] & ~m))
				return(fail("b2a"));
		}
		for(j = 0; j < sizeof(_q) / sizeof(_q[0]); j++) {
			va = mp_crypto_mask_word(&rng) % _q[j];
			if(i < 8)
				va = i < 4 ? i % _q[j] : _q[j] - 1u - (i & 1u);
			a[1] = mp_crypto_mask_word(&rng) % _q[j];
			a[0] = (va + _q[j] - a[1]) % _q[j];
			mp_crypto_mask_a2b_q(&rng, a, _q[j]);
			if((a[0] ^ a[1]) != va)
				return(fail("a2b_q"));
			mp_crypto_mask_b2a_q(&rng, a, _q[j]);
			if(a[0] >= _q[j] || a[1] >= _q[j] || (a[0] + a[1]) % _q[j] != va)
				return(fail("b2a_q"));
		}
	}
	for(i = 0; i < 2000; i++) {
		uint32_t x0[MP_CRYPTO_MASK_WIDE_MAX], x1[MP_CRYPTO_MASK_WIDE_MAX], w[MP_CRYPTO_MASK_WIDE_MAX];
		uint16_t perm[61];
		unsigned int bits = 1u + (i * 37u) % 520u, words, k;
		uint64_t c = 0, seen = 0;

		words = (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) / 32u + (i & 1u);
		for(j = 0; j < words; j++) {
			uint32_t keep = bits >= 32u * (j + 1u) ? 0xFFFFFFFFu : bits <= 32u * j ? 0 : (((uint32_t)1 << (bits - 32u * j)) - 1u);

			w[j] = mp_crypto_mask_word(&rng) & keep;
			if(i < 40)
				w[j] = i & 2u ? keep : 0;
			x1[j] = mp_crypto_mask_word(&rng);
			/* garbage above bits must be equal in both shares and is cleared */
			x0[j] = (w[j] ^ x1[j]) & keep;
			x0[j] |= x1[j] & ~keep;
		}
		if(mp_crypto_mask_b2a_wide(&rng, x0, x1, bits, words) != TRUE)
			return(fail("b2a_wide refused"));
		/* x0 + x1 - 2^(bits + PAD) == w */
		k = bits + MP_CRYPTO_MASK_WIDE_PAD;
		for(j = 0; j < words; j++) {
			uint64_t off = j == k / 32u ? (uint64_t)1 << (k % 32u) : 0;

			c += (uint64_t)x0[j] + x1[j];
			if((uint32_t)(c - off) != w[j])
				return(fail("b2a_wide"));
			c = (c - off) >> 32;
		}
		if(c)
			return(fail("b2a_wide carry"));
		/* both shares non-negative and below 2^(k + 1) */
		for(j = (k + 1u) / 32u; j < words; j++)
			if((x0[j] | x1[j]) & ~(j == (k + 1u) / 32u ? (((uint32_t)1 << ((k + 1u) % 32u)) - 1u) : 0))
				return(fail("b2a_wide range"));
		if(mp_crypto_mask_b2a_wide(&rng, x0, x1, bits, (bits + MP_CRYPTO_MASK_WIDE_PAD + 31u) / 32u) == TRUE && (bits + MP_CRYPTO_MASK_WIDE_PAD) % 32u == 0)
			return(fail("b2a_wide short accepted"));
		if(mp_crypto_mask_b2a_wide(&rng, x0, x1, bits, MP_CRYPTO_MASK_WIDE_MAX + 1u) != FALSE)
			return(fail("b2a_wide long accepted"));

		va = mp_crypto_mask_word(&rng) >> (i & 31);
		if(i & 4u)
			va = 0;
		_split(&rng, a, va);
		mp_crypto_mask_zero_mask(&rng, z, a);
		if((z[0] ^ z[1]) != (va == 0 ? 0xFFFFFFFFu : 0))
			return(fail("zero_mask"));

		mp_crypto_mask_shuffle(&rng, perm, 1u + (i % 61u));
		for(j = 0; j < 1u + (i % 61u); j++) {
			if(perm[j] > 60 || (seen >> perm[j]) & 1u)
				return(fail("shuffle"));
			seen |= (uint64_t)1 << perm[j];
		}
	}
	mp_crypto_mask_stop(&rng);

	test_mask_entropy_fail = 1;
	if(mp_crypto_mask_start(&rng) != FALSE)
		return(fail("start without entropy"));
	if(mp_crypto_mask_entropy(a, sizeof(a)) != FALSE || a[0] || a[1])
		return(fail("entropy failure must wipe"));
	test_mask_entropy_fail = 0;
	printf("mask ok\n");
	return(0);
}
