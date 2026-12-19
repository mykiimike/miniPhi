/* Leakage test. Not linked into the firmware.
 * Secret: the private scalar, fixed or a fresh valid one.
 * Public: a fresh digest. The run is the wide Boolean-to-arithmetic
 * conversion, the two share ladders, and the split s. RFC 6979 is not in
 * the trace: its masked HMAC probes would fill the sample buffer first.
 * Matching the deterministic signature is the proof of that nonce path.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_DETERMINISTIC 1
#include <mp.h>
#include <tvla.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_brainpoolp512r1.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../hash/sha512/sha512.c"
#include "../../../../hash/index.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp512r1.c"

static const uint8_t fixed_priv[64] = {
	0x25, 0x90, 0x0c, 0xa9, 0xde, 0x51, 0x61, 0x47, 0xbb, 0x6b, 0x2c, 0x8f, 0x73, 0x8d, 0x24, 0x56,
	0x1b, 0x4e, 0xcd, 0xfc, 0x4d, 0xc6, 0x1c, 0x7d, 0xb0, 0x7e, 0x19, 0xc2, 0x0e, 0x42, 0xc2, 0x37,
	0x19, 0x9d, 0x97, 0xf1, 0x58, 0xb6, 0x08, 0x42, 0xa9, 0x69, 0x05, 0xa6, 0x89, 0x28, 0x93, 0x80,
	0xce, 0x56, 0xfc, 0xbd, 0x3a, 0x58, 0xc3, 0x66, 0xe3, 0x5e, 0x50, 0x93, 0x3e, 0x7d, 0xec, 0x45
};
static const uint8_t n_be[64] = {
	0xaa, 0xdd, 0x9d, 0xb8, 0xdb, 0xe9, 0xc4, 0x8b, 0x3f, 0xd4, 0xe6, 0xae, 0x33, 0xc9, 0xfc, 0x07,
	0xcb, 0x30, 0x8d, 0xb3, 0xb3, 0xc9, 0xd2, 0x0e, 0xd6, 0x63, 0x9c, 0xca, 0x70, 0x33, 0x08, 0x70,
	0x55, 0x3e, 0x5c, 0x41, 0x4c, 0xa9, 0x26, 0x19, 0x41, 0x86, 0x61, 0x19, 0x7f, 0xac, 0x10, 0x47,
	0x1d, 0xb1, 0xd3, 0x81, 0x08, 0x5d, 0xda, 0xdd, 0xb5, 0x87, 0x96, 0x82, 0x9c, 0xa9, 0x00, 0x69
};

static void fill(uint8_t *out, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)rand();
}

/* 1 when 0 < p < n. The loop is test randomness, outside the operation. */
static int priv_ok(const uint8_t p[64]) {
	unsigned int i;
	int nz = 0, less = 0, more = 0;

	for(i = 0; i < 64; i++) {
		nz |= p[i];
		if(!less && !more) {
			if(p[i] < n_be[i])
				less = 1;
			else if(p[i] > n_be[i])
				more = 1;
		}
	}
	return(nz && less);
}

static void op(int fixed, void *ctx) {
	uint8_t priv[64], digest[64], b0[64], b1[64], rx[64], ry[64];
	uint32_t limb0[16], limb1[16], d0[16], d1[16], e[16], r[16], s[16];
	mp_crypto_mask_rng_t rng;

	(void)ctx;
	if(fixed)
		memcpy(priv, fixed_priv, 64);
	else {
		do
			fill(priv, 64);
		while(!priv_ok(priv));
	}
	fill(digest, 64);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	{
		mp_crypto_lock_t bn;
		int shared;

		bn = mp_crypto_bn_enter();
		b_split(&rng, b0, b1, priv, 64);
		bytes_to_limbs(limb0, limb1, b0, b1, 64, 16);
		shared = shares_mod_n(&rng, d0, d1, limb0, limb1, 16, 512);
		mp_crypto_bn_leave(bn);
		if(shared && mp_crypto_weierstrass_base_shares(mp_crypto_weierstrass_brainpoolp512r1(), d0, d1, &rng, rx, ry) == YES) {
			bn = mp_crypto_bn_enter();
			mp_crypto_bn_from_be(r, 16, rx, 64);
			sc_reduce(r, r);
			hash_int(e, digest);
			s_blinded(s, d0, d1, r, d0, d1, e, &rng);
			mp_crypto_bn_leave(bn);
		}
	}
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(priv, sizeof(priv));
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(limb0, sizeof(limb0));
	mp_crypto_wipe(limb1, sizeof(limb1));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(rx, sizeof(rx));
	mp_crypto_wipe(ry, sizeof(ry));
}

int main(void) {
	srand(0xecb512);
	return(tvla_check("ecdsa_brainpoolp512r1", op, NULL, 64));
}
