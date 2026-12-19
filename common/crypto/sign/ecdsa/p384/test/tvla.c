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
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_P384_DETERMINISTIC 1
#include <mp.h>
#include <tvla.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_p384.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../hash/sha512/sha512.c"
#include "../../../../hash/sha384/sha384.c"
#include "../../../../hash/index.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_p384.c"

static const uint8_t fixed_priv[48] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
};
static const uint8_t n_be[48] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xc7, 0x63, 0x4d, 0x81, 0xf4, 0x37, 0x2d, 0xdf,
	0x58, 0x1a, 0x0d, 0xb2, 0x48, 0xb0, 0xa7, 0x7a, 0xec, 0xec, 0x19, 0x6a, 0xcc, 0xc5, 0x29, 0x73,
};

static void fill(uint8_t *out, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)rand();
}

/* 1 when 0 < p < n. The loop is test randomness, outside the operation. */
static int priv_ok(const uint8_t p[48]) {
	unsigned int i;
	int nz = 0, less = 0, more = 0;

	for(i = 0; i < 48; i++) {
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
	uint8_t priv[48], digest[48], b0[48], b1[48], rx[48], ry[48];
	uint32_t limb0[12], limb1[12], d0[12], d1[12], e[12], r[12], s[12];
	mp_crypto_mask_rng_t rng;

	(void)ctx;
	if(fixed)
		memcpy(priv, fixed_priv, 48);
	else {
		do
			fill(priv, 48);
		while(!priv_ok(priv));
	}
	fill(digest, 48);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	{
		mp_crypto_lock_t bn;
		int shared;

		bn = mp_crypto_bn_enter();
		b_split(&rng, b0, b1, priv, 48);
		bytes_to_limbs(limb0, limb1, b0, b1, 48, 12);
		shared = shares_mod_n(&rng, d0, d1, limb0, limb1, 12, 384);
		mp_crypto_bn_leave(bn);
		if(shared && mp_crypto_weierstrass_base_shares(mp_crypto_weierstrass_p384(), d0, d1, &rng, rx, ry) == YES) {
			bn = mp_crypto_bn_enter();
			mp_crypto_bn_from_be(r, 12, rx, 48);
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
	srand(0xec384);
	/* 128 keeps the run near two minutes. One trace is two 416-step ladders. */
	return(tvla_check("ecdsa_p384", op, NULL, 128));
}
