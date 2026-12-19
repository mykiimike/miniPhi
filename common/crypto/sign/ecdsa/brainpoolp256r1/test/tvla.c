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
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_DETERMINISTIC 1
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_brainpoolp256r1.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../../ct/ct.c"
#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../../../hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../../../hash/index.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp256r1.c"

static const uint8_t fixed_priv[32] = {
	0x1f, 0xb4, 0x51, 0xfc, 0xa3, 0xcb, 0xcb, 0x5a, 0x2c, 0xf6, 0x16, 0xc6, 0xca, 0x2e, 0x49, 0x21,
	0xc2, 0x17, 0x49, 0x37, 0x81, 0x86, 0xf4, 0x1a, 0xeb, 0x6c, 0x53, 0xa8, 0x7a, 0xc7, 0x10, 0x7a
};
static const uint8_t n_be[32] = {
	0xa9, 0xfb, 0x57, 0xdb, 0xa1, 0xee, 0xa9, 0xbc, 0x3e, 0x66, 0x0a, 0x90, 0x9d, 0x83, 0x8d, 0x71,
	0x8c, 0x39, 0x7a, 0xa3, 0xb5, 0x61, 0xa6, 0xf7, 0x90, 0x1e, 0x0e, 0x82, 0x97, 0x48, 0x56, 0xa7
};

static void fill(uint8_t *out, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)rand();
}

/* 1 when 0 < p < n. The loop is test randomness, outside the operation. */
static int priv_ok(const uint8_t p[32]) {
	unsigned int i;
	int nz = 0, less = 0, more = 0;

	for(i = 0; i < 32; i++) {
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
	uint8_t priv[32], digest[32], b0[32], b1[32], rx[32], ry[32];
	uint32_t limb0[8], limb1[8], d0[8], d1[8], e[8], r[8], s[8];
	mp_crypto_mask_rng_t rng;

	(void)ctx;
	if(fixed)
		memcpy(priv, fixed_priv, 32);
	else {
		do
			fill(priv, 32);
		while(!priv_ok(priv));
	}
	fill(digest, 32);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	{
		mp_crypto_lock_t bn;
		int shared;

		bn = mp_crypto_bn_enter();
		b_split(&rng, b0, b1, priv, 32);
		bytes_to_limbs(limb0, limb1, b0, b1, 32, 8);
		shared = shares_mod_n(&rng, d0, d1, limb0, limb1, 8, 256);
		mp_crypto_bn_leave(bn);
		if(shared && mp_crypto_weierstrass_base_shares(mp_crypto_weierstrass_brainpoolp256r1(), d0, d1, &rng, rx, ry) == YES) {
			bn = mp_crypto_bn_enter();
			mp_crypto_bn_from_be(r, 8, rx, 32);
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
	srand(0xecb256);
	return(tvla_check("ecdsa_brainpoolp256r1", op, NULL, 256));
}
