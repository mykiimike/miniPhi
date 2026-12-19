/* Leakage test. Not linked into the firmware.
 * Secret: the private scalar, fixed or a fresh valid one.
 * Public: a fresh digest used as e. The run is the wide conversion,
 * the two share ladders, and the split s. The RNG nonce is not in the trace.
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

#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_SM2
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#include <mp.h>
#include <tvla.h>
#include <crypto/sm3.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/sm2.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../ct/ct.c"
#include "../../../hash/sm3/sm3.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../../../ecc/weierstrass/weierstrass.c"
#include "../sm2.c"

static const uint8_t fixed_priv[32] = {
	0xd0, 0x91, 0x56, 0x73, 0x30, 0x17, 0xbd, 0xad, 0x80, 0x9f, 0xd9, 0xbb, 0xd8, 0xc6, 0x93, 0xf6,
	0x02, 0x30, 0x59, 0x31, 0x69, 0xb6, 0xf9, 0x4a, 0xaf, 0x1c, 0x8e, 0xe1, 0x38, 0xcc, 0x99, 0xb5,
};
static const uint8_t n_be[32] = {
	0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0x72, 0x03, 0xdf, 0x6b, 0x21, 0xc6, 0x05, 0x2b, 0x53, 0xbb, 0xf4, 0x09, 0x39, 0xd5, 0x41, 0x23,
};

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

/* 1 when 0 < p < n-1. The loop is test randomness, outside the operation. */
static int priv_ok(const uint8_t p[32]) {
	int i, nz = 0, less = 0, more = 0;
	int last = 1;

	for(i = 0; i < 32; i++) {
		nz |= p[i];
		if(!less && !more) {
			if(p[i] < n_be[i])
				less = 1;
			else if(p[i] > n_be[i])
				more = 1;
		}
		if(p[i] != (i == 31 ? (uint8_t)(n_be[i] - 1) : n_be[i]))
			last = 0;
	}
	return(nz && less && !last);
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
		if(shared && mp_crypto_weierstrass_base_shares(curve(), d0, d1, &rng, rx, ry) == YES) {
			bn = mp_crypto_bn_enter();
			mp_crypto_bn_from_be(r, 8, rx, 32);
			sc_reduce(r, r);
			hash_int(e, digest);
			sc_add(r, r, e);
			s_blinded(s, d0, d1, r, d0, d1, &rng);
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
	srand(0x5e2);
	/* Two 288-step ladders. 96 traces stays near a minute. */
	return(tvla_check("sm2", op, NULL, 96));
}
