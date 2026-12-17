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
 * S >= L is not canonical and must be rejected. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ED25519
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#define MP_CRYPTO_ED25519_VERIFY_SIGNED
#define MP_CRYPTO_ED25519_TEST_FAULT
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ed25519.h>
#include <hostcrypto.h>
#include "vectors_wycheproof.h"

extern void (*mp_crypto_ed25519_test_fault)(uint8_t *sig);

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../../ct/ct.c"
/* sha2.c, pulled in by the host mp.h under MP_CRYPTO_SCA, uses the same static names. */
#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../../../hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/edwards/ed25519/ed25519.c"
#include "../ed25519.c"

/* RFC 8032 section 7.1, empty message. */
static const uint8_t kat_sk[32] = {
	0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
	0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60,
};
static const uint8_t kat_pk[32] = {
	0xd7, 0x5a, 0x98, 0x01, 0x82, 0xb1, 0x0a, 0xb7, 0xd5, 0x4b, 0xfe, 0xd3, 0xc9, 0x64, 0x07, 0x3a,
	0x0e, 0xe1, 0x72, 0xf3, 0xda, 0xa6, 0x23, 0x25, 0xaf, 0x02, 0x1a, 0x68, 0xf7, 0x07, 0x51, 0x1a,
};
static const uint8_t kat_sig[64] = {
	0xe5, 0x56, 0x43, 0x00, 0xc3, 0x60, 0xac, 0x72, 0x90, 0x86, 0xe2, 0xcc, 0x80, 0x6e, 0x82, 0x8a,
	0x84, 0x87, 0x7f, 0x1e, 0xb8, 0xe5, 0xd9, 0x74, 0xd8, 0x73, 0xe0, 0x65, 0x22, 0x49, 0x01, 0x55,
	0x5f, 0xb8, 0x82, 0x15, 0x90, 0xa3, 0x3b, 0xac, 0xc6, 0x1e, 0x39, 0x70, 0x1c, 0xf9, 0xb4, 0x6b,
	0xd2, 0x5b, 0xf5, 0xf0, 0x59, 0x5b, 0xbe, 0x24, 0x65, 0x51, 0x41, 0x43, 0x8e, 0x7a, 0x10, 0x0b,
};

static void flip_sig(uint8_t *s) {
	s[0] ^= 1;
}

static int all_zero(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i])
			return(0);
	return(1);
}

static int load_priv(const uint8_t *seed, uint8_t *priv) {
	return(mp_crypto_ed25519_priv_import(seed, priv) == TRUE);
}

/* little-endian order L */
static const uint8_t L[32] = {
	0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
};

int main(void) {
	unsigned int i;
	uint8_t seed[MP_CRYPTO_ED25519_SEED];
	uint8_t priv[MP_CRYPTO_ED25519_PRIV];
#ifdef MP_CRYPTO_SCA
	uint8_t snap[MP_CRYPTO_ED25519_PRIV];
#endif
	uint8_t pub[MP_CRYPTO_ED25519_PUB];
	uint8_t sig[MP_CRYPTO_ED25519_SIG];
	uint8_t bad[MP_CRYPTO_ED25519_SIG];
	int flipped = 0;

	for(i = 0; i < ED_COUNT; i++) {
		int accepted = 0;

		if(ed_vec[i].n[0] == 32)
			accepted = mp_crypto_ed25519_verify(ed_at(i, 0), ed_at(i, 1), ed_vec[i].n[1], ed_at(i, 2), ed_vec[i].n[2]) == YES;
		else if(ed_vec[i].result == 1)
			return(host_fail("ed length"));
		if(host_expect("ed25519", ed_vec[i].result, accepted)) {
			fprintf(stderr, "id %u\n", ed_vec[i].id);
			return(1);
		}
		if(accepted && !flipped) {
			memcpy(bad, ed_at(i, 2), 64);
			bad[0] ^= 1;
			if(mp_crypto_ed25519_verify(ed_at(i, 0), ed_at(i, 1), ed_vec[i].n[1], bad, 64) == YES)
				return(host_fail("ed sig"));
			memcpy(bad, ed_at(i, 2), 64);
			memcpy(bad + 32, L, 32);
			if(mp_crypto_ed25519_verify(ed_at(i, 0), ed_at(i, 1), ed_vec[i].n[1], bad, 64) == YES)
				return(host_fail("ed S=L"));
			memset(bad + 32, 0xff, 32);
			if(mp_crypto_ed25519_verify(ed_at(i, 0), ed_at(i, 1), ed_vec[i].n[1], bad, 64) == YES)
				return(host_fail("ed S"));
			if(ed_vec[i].n[1]) {
				uint8_t m[1100];

				memcpy(m, ed_at(i, 1), ed_vec[i].n[1]);
				m[0] ^= 1;
				if(mp_crypto_ed25519_verify(ed_at(i, 0), m, ed_vec[i].n[1], ed_at(i, 2), 64) == YES)
					return(host_fail("ed msg"));
			}
			memcpy(bad, ed_at(i, 0), 32);
			bad[0] ^= 1;
			if(mp_crypto_ed25519_verify(bad, ed_at(i, 1), ed_vec[i].n[1], ed_at(i, 2), 64) == YES)
				return(host_fail("ed pk"));
			flipped = 1;
		}
	}
	if(!flipped)
		return(host_fail("ed no vector"));
	memset(seed, 0x42, sizeof(seed));
	if(mp_crypto_ed25519_keypair(seed, 32, priv, pub) != TRUE || mp_crypto_ed25519_sign(priv, "miniPhi", 7, sig) != 64)
		return(host_fail("ed sign"));
	if(mp_crypto_ed25519_verify(pub, "miniPhi", 7, sig, 64) != YES)
		return(host_fail("ed round"));
	sig[63] ^= 1;
	if(mp_crypto_ed25519_verify(pub, "miniPhi", 7, sig, 64) == YES)
		return(host_fail("ed round flip"));
	if(!load_priv(kat_sk, priv))
		return(host_fail("ed kat"));
#ifdef MP_CRYPTO_SCA
	memcpy(snap, priv, sizeof(priv));
#endif
	if(mp_crypto_ed25519_sign(priv, "", 0, sig) != 64)
		return(host_fail("ed kat"));
#ifdef MP_CRYPTO_SCA
	/* Z is fresh on every signature, so the hedged signature is checked by
	 * verification against the RFC public key, not against kat_sig. */
	if(mp_crypto_ed25519_verify(kat_pk, "", 0, sig, 64) != YES)
		return(host_fail("ed kat sca"));
	if(memcmp(snap, priv, sizeof(priv)) == 0)
		return(host_fail("ed shares"));
	{
		uint8_t mid[MP_CRYPTO_ED25519_PRIV];

		memcpy(mid, priv, sizeof(priv));
		if(mp_crypto_ed25519_sign(priv, "", 0, bad) != 64 || memcmp(bad, sig, 64) == 0)
			return(host_fail("ed kat differ"));
		if(mp_crypto_ed25519_verify(kat_pk, "", 0, bad, 64) != YES)
			return(host_fail("ed kat sca 2"));
		if(memcmp(mid, priv, sizeof(priv)) == 0)
			return(host_fail("ed shares 2"));
	}
	if(memcmp(snap + MP_CRYPTO_ED25519_PRIV - MP_CRYPTO_ED25519_PUB, priv + MP_CRYPTO_ED25519_PRIV - MP_CRYPTO_ED25519_PUB, MP_CRYPTO_ED25519_PUB) != 0)
		return(host_fail("ed shares pk"));
	mp_crypto_ed25519_public(priv, pub);
	if(memcmp(pub, kat_pk, MP_CRYPTO_ED25519_PUB) != 0)
		return(host_fail("ed shares pub"));
	{
		uint8_t out[MP_CRYPTO_ED25519_PRIV];
		uint8_t wide[MP_CRYPTO_ED25519_PRIV * 2];

		memcpy(snap, priv, sizeof(priv));
		memset(out, 0x5a, sizeof(out));
		if(mp_crypto_ed25519_sign_to(priv, out, "", 0, sig) != 64)
			return(host_fail("ed sign_to"));
		if(memcmp(priv, snap, sizeof(priv)) != 0)
			return(host_fail("ed sign_to priv"));
		if(memcmp(out + MP_CRYPTO_ED25519_PRIV - MP_CRYPTO_ED25519_PUB, kat_pk, MP_CRYPTO_ED25519_PUB) != 0)
			return(host_fail("ed sign_to pk"));
		if(mp_crypto_ed25519_verify(kat_pk, "", 0, sig, 64) != YES)
			return(host_fail("ed sign_to verify"));
		if(mp_crypto_ed25519_sign(out, "", 0, bad) != 64 || mp_crypto_ed25519_verify(kat_pk, "", 0, bad, 64) != YES)
			return(host_fail("ed sign_to again"));
		memset(sig, 0xa5, 64);
		if(mp_crypto_ed25519_sign_to(priv, priv, "", 0, sig) != 0 || sig[0] != 0xa5)
			return(host_fail("ed sign_to overlap"));
		if(memcmp(priv, snap, sizeof(priv)) != 0)
			return(host_fail("ed sign_to overlap priv"));
		memcpy(wide, priv, sizeof(priv));
		if(mp_crypto_ed25519_sign_to(wide, wide + 1, "", 0, sig) != 0 || sig[0] != 0xa5)
			return(host_fail("ed sign_to overlap 2"));
		if(memcmp(wide, priv, sizeof(priv)) != 0)
			return(host_fail("ed sign_to overlap wrote"));
	}
#else
	if(memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("ed kat"));
	if(mp_crypto_ed25519_sign(priv, "", 0, bad) != 64 || memcmp(bad, kat_sig, 64) != 0)
		return(host_fail("ed repeat"));
	{
		uint8_t out[MP_CRYPTO_ED25519_PRIV];
		uint8_t wide[MP_CRYPTO_ED25519_PRIV * 2];
		uint8_t keep[MP_CRYPTO_ED25519_PRIV];

		memcpy(keep, priv, sizeof(priv));
		memset(out, 0xa5, sizeof(out));
		if(mp_crypto_ed25519_sign_to(priv, out, "", 0, bad) != 64 || memcmp(bad, kat_sig, 64) != 0)
			return(host_fail("ed sign_to"));
		if(memcmp(priv, keep, sizeof(priv)) != 0 || memcmp(out, priv, sizeof(priv)) != 0)
			return(host_fail("ed sign_to copy"));
		if(mp_crypto_ed25519_sign(out, "", 0, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
			return(host_fail("ed sign_to again"));
		memset(sig, 0xa5, 64);
		if(mp_crypto_ed25519_sign_to(priv, priv, "", 0, sig) != 0 || sig[0] != 0xa5)
			return(host_fail("ed sign_to overlap"));
		memcpy(wide, priv, sizeof(priv));
		if(mp_crypto_ed25519_sign_to(wide, wide + 1, "", 0, sig) != 0 || sig[0] != 0xa5)
			return(host_fail("ed sign_to overlap 2"));
		if(memcmp(wide, keep, sizeof(keep)) != 0)
			return(host_fail("ed sign_to overlap wrote"));
	}
#endif
	mp_crypto_ed25519_public(priv, pub);
	if(memcmp(pub, kat_pk, 32) != 0)
		return(host_fail("ed kat pk"));
	if(mp_crypto_ed25519_keypair(kat_sk, MP_CRYPTO_ED25519_SEED, priv, pub) != TRUE || memcmp(pub, kat_pk, 32) != 0)
		return(host_fail("ed keypair kat"));
	if(mp_crypto_ed25519_verify(kat_pk, "", 0, kat_sig, 64) != YES)
		return(host_fail("ed kat verify"));
	memset(seed, 0, sizeof(seed));
	if(!load_priv(seed, priv) || mp_crypto_ed25519_sign(priv, "m", 1, sig) != 64)
		return(host_fail("ed zero key"));
	mp_crypto_ed25519_public(priv, pub);
	if(mp_crypto_ed25519_verify(pub, "m", 1, sig, 64) != YES)
		return(host_fail("ed zero verify"));
	memset(seed, 0xff, sizeof(seed));
	if(!load_priv(seed, priv) || mp_crypto_ed25519_sign(priv, "m", 1, sig) != 64)
		return(host_fail("ed ff key"));
	mp_crypto_ed25519_public(priv, pub);
	if(mp_crypto_ed25519_verify(pub, "m", 1, sig, 64) != YES)
		return(host_fail("ed ff verify"));
	if(!load_priv(kat_sk, priv))
		return(host_fail("ed fault key"));
	memset(sig, 0xa5, 64);
	mp_crypto_ed25519_test_fault = flip_sig;
	if(mp_crypto_ed25519_sign(priv, "", 0, sig) != 0)
		return(host_fail("ed fault"));
	mp_crypto_ed25519_test_fault = NULL;
	if(!all_zero(sig, 64))
		return(host_fail("ed fault wipe"));
#ifdef MP_CRYPTO_SCA
	memcpy(snap, priv, sizeof(priv));
	memset(sig, 0xa5, 64);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ed25519_sign(priv, "", 0, sig) != 0)
		return(host_fail("ed entropy"));
	if(sig[0] != 0xa5)
		return(host_fail("ed entropy wrote"));
	if(memcmp(priv, snap, sizeof(priv)) != 0)
		return(host_fail("ed entropy priv"));
	{
		uint8_t out[MP_CRYPTO_ED25519_PRIV];

		memset(out, 0x11, sizeof(out));
		memset(sig, 0xa5, 64);
		if(mp_crypto_ed25519_sign_to(priv, out, "", 0, sig) != 0)
			return(host_fail("ed sign_to entropy"));
		if(sig[0] != 0xa5 || out[0] != 0x11 || out[sizeof(out) - 1] != 0x11)
			return(host_fail("ed sign_to entropy wrote"));
		if(memcmp(priv, snap, sizeof(priv)) != 0)
			return(host_fail("ed sign_to entropy priv"));
	}
	memset(priv, 0x5a, sizeof(priv));
	pub[0] = 0x3c;
	if(mp_crypto_ed25519_priv_import(kat_sk, priv) != FALSE)
		return(host_fail("ed import entropy"));
	if(priv[0] != 0x5a || priv[sizeof(priv) - 1] != 0x5a)
		return(host_fail("ed import wrote"));
	if(mp_crypto_ed25519_keypair(kat_sk, MP_CRYPTO_ED25519_SEED, priv, pub) != FALSE)
		return(host_fail("ed keypair entropy"));
	if(priv[0] != 0x5a || pub[0] != 0x3c)
		return(host_fail("ed keypair wrote"));
	test_mask_entropy_fail = 0;
#endif
	host_report("ed25519");
	return(0);
}
