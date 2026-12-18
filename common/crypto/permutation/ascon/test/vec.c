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

/* Host vectors for Ascon-p. Not linked into the firmware.
 * The first test of ASCONP includes asconp.c for ctlint.
 * p[12] of each NIST IV must match SP 800-232 Table 12.
 * Under MP_CRYPTO_SCA the shared permutation must match the clear one,
 * and a missing generator must not run. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../asconp.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../asconp.c"

static int fail(const char *what) {
	fprintf(stderr, "asconp %s\n", what);
	return(1);
}

static int expect_state(const char *name, const uint64_t *got, const uint64_t *exp) {
	unsigned int i;

	for(i = 0; i < 5u; i++) {
		if(got[i] != exp[i]) {
			fprintf(stderr, "asconp %s word %u %016llx %016llx\n", name, i,
				(unsigned long long)got[i], (unsigned long long)exp[i]);
			return(1);
		}
	}
	return(0);
}

int main(void) {
	static const uint64_t hash_iv[5] = {
		UINT64_C(0x9b1e5494e934d681), UINT64_C(0x4bc3a01e333751d2),
		UINT64_C(0xae65396c6b34b81a), UINT64_C(0x3c7fd4a4d56a4db3),
		UINT64_C(0x1a5c464906c5976d)
	};
	static const uint64_t xof_iv[5] = {
		UINT64_C(0xda82ce768d9447eb), UINT64_C(0xcc7ce6c75f1ef969),
		UINT64_C(0xe7508fd780085631), UINT64_C(0x0ee0ea53416b58cc),
		UINT64_C(0xe0547524db6f0bde)
	};
	static const uint64_t cxof_iv[5] = {
		UINT64_C(0x675527c2a0e8de03), UINT64_C(0x43d12d7dc0377bbc),
		UINT64_C(0xe9901dec426e81b5), UINT64_C(0x2ab14907720780b6),
		UINT64_C(0x8f3f1d02d432bc46)
	};
	static const uint64_t p8_zero[5] = {
		UINT64_C(0x1418f8af721aa830), UINT64_C(0xa5425f1f8cb31388),
		UINT64_C(0xa01ef761bf8e1652), UINT64_C(0xf01fdabf8c8a82b4),
		UINT64_C(0x0168260badf76a06)
	};
	static const uint64_t ivs[3] = {
		UINT64_C(0x0000080100cc0002), UINT64_C(0x0000080000cc0003),
		UINT64_C(0x0000080000cc0004)
	};
	const uint64_t *exps[3] = { hash_iv, xof_iv, cxof_iv };
	const char *names[3] = { "hash-iv", "xof-iv", "cxof-iv" };
	uint64_t s[5], keep[5];
	uint8_t raw[8];
	unsigned int n;
	int rc = 0;

	for(n = 0; n < 3u; n++) {
		memset(s, 0, sizeof(s));
		s[0] = ivs[n];
		if(mp_crypto_ascon_permute(s, 12) != TRUE)
			return(fail("p12"));
		rc |= expect_state(names[n], s, exps[n]);
	}
	memset(s, 0, sizeof(s));
	if(mp_crypto_ascon_permute(s, 8) != TRUE)
		return(fail("p8"));
	rc |= expect_state("p8-zero", s, p8_zero);

	memset(s, 0x5a, sizeof(s));
	memcpy(keep, s, sizeof(s));
	if(mp_crypto_ascon_permute(NULL, 12) != FALSE)
		return(fail("null"));
	if(mp_crypto_ascon_permute(s, 0) != FALSE || mp_crypto_ascon_permute(s, 17) != FALSE)
		return(fail("rounds"));
	if(memcmp(s, keep, sizeof(s)) != 0)
		return(fail("untouched"));

	raw[0] = 0x00;
	raw[1] = 0x01;
	raw[2] = 0x02;
	raw[3] = 0x03;
	raw[4] = 0x04;
	raw[5] = 0x05;
	raw[6] = 0x06;
	raw[7] = 0x07;
	if(mp_crypto_ascon_le(raw, 8) != UINT64_C(0x0706050403020100))
		return(fail("le"));
	if(mp_crypto_ascon_le(raw, 0) != 0 || mp_crypto_ascon_le(NULL, 4) != 0)
		return(fail("le-empty"));
	memset(raw, 0xa5, sizeof(raw));
	mp_crypto_ascon_le_put(raw, 3, UINT64_C(0x0706050403020100));
	if(raw[0] != 0x00 || raw[1] != 0x01 || raw[2] != 0x02 || raw[3] != 0xa5)
		return(fail("le-put"));

#ifdef MP_CRYPTO_SCA
	{
		static const unsigned int rounds[4] = { 1u, 8u, 12u, 16u };
		mp_crypto_mask_rng_t rng;
		uint64_t sh[5][2];
		uint64_t clear[5], got[5];
		unsigned int i;

		for(n = 0; n < 4u; n++) {
			for(i = 0; i < 5u; i++)
				clear[i] = (UINT64_C(0x0102030405060708) << i) ^ (UINT64_C(0x9e3779b97f4a7c15) + rounds[n]);
			memcpy(s, clear, sizeof(s));
			if(mp_crypto_ascon_permute(s, rounds[n]) != TRUE)
				return(fail("clear"));
			if(mp_crypto_mask_start(&rng) != TRUE)
				return(fail("rng"));
			for(i = 0; i < 5u; i++) {
				uint64_t r = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);

				sh[i][1] = r;
				sh[i][0] = clear[i] ^ r;
			}
			if(mp_crypto_ascon_permute_shares(&rng, sh, rounds[n]) != TRUE)
				return(fail("shares"));
			for(i = 0; i < 5u; i++)
				got[i] = sh[i][0] ^ sh[i][1];
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(sh, sizeof(sh));
			if(expect_state("shares", got, s))
				return(1);
		}
		memcpy(keep, s, sizeof(s));
		if(mp_crypto_ascon_permute_shares(NULL, sh, 12) != FALSE)
			return(fail("shares-null"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_mask_start(&rng) != FALSE)
			return(fail("entropy"));
		test_mask_entropy_fail = 0;
		if(memcmp(s, keep, sizeof(s)) != 0)
			return(fail("entropy-wrote"));
	}
#endif
	return(rc);
}
