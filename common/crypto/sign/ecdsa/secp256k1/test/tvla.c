/* Leakage test. Not linked into the firmware.
 * Secret: the private scalar, fixed or a fresh valid one.
 * Public: a fresh digest. The run is the wide Boolean-to-arithmetic
 * conversion, the two share ladders, and the split s. RFC 6979 is not in
 * the trace: its masked HMAC probes would fill the sample buffer first.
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
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_DETERMINISTIC 1
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_secp256k1.h>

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
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_secp256k1.c"

static const uint8_t fixed_priv[32] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
static const uint8_t n_be[32] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe,
	0xba, 0xae, 0xdc, 0xe6, 0xaf, 0x48, 0xa0, 0x3b, 0xbf, 0xd2, 0x5e, 0x8c, 0xd0, 0x36, 0x41, 0x41,
};

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

/* 1 when 0 < p < n. The loop is test randomness, outside the operation. */
static int priv_ok(const uint8_t p[32]) {
	int i, nz = 0, less = 0, more = 0;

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
	uint8_t priv[32], digest[32], b0[32], b1[32];
	uint32_t limb0[W], limb1[W], d0[W], d1[W], e[W], r[W], s[W];
	pt point;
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
	/* Same gadgets as the nonce path: wide conversion, two ladders, split s.
	 * The secret is the key, split before it is used as a scalar. */
	{
		unsigned int slot;
		mp_crypto_lock_t key, bn;
		struct _ecdsa_secp256k1_ws *ws;

		key = mp_crypto_pool_take(&_ecdsa_secp256k1_pool, &slot);
		ws = &_ecdsa_secp256k1_ws[slot];
		bn = mp_crypto_bn_enter();
		b_split(&rng, b0, b1, priv, 32);
		bytes_to_limbs(limb0, limb1, b0, b1, 32, W);
		if(shares_mod_n(&rng, d0, d1, limb0, limb1, W, 256)) {
			pt_two(ws, &point, d0, d1, &rng);
			if(!pt_x(ws, r, &point))
				mp_crypto_bn_zero(r, W);
			sc_reduce(r, r);
			hash_int(e, digest);
			s_blinded(ws, s, d0, d1, r, d0, d1, e, &rng);
		}
		_wipe(ws);
		mp_crypto_bn_leave(bn);
		mp_crypto_pool_give(&_ecdsa_secp256k1_pool, slot, key);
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
	mp_crypto_wipe(&point, sizeof(point));
}

int main(void) {
	srand(0xec256);
	return(tvla_check("ecdsa_secp256k1", op, NULL, 400));
}
