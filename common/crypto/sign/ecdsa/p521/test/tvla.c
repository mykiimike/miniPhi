/* miniPhi - RTOS, GPL-3.0-or-later */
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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_P521_DETERMINISTIC 1
#include <mp.h>
#include <tvla.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_p521.h>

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
#include "../ecdsa_p521.c"

static const uint8_t fixed_priv[66] = {
	0x00, 0x00, 0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c,
	0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93, 0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8,
	0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21, 0xc9, 0xaf,
	0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1,
	0xd6, 0x93, 0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a,
	0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
static const uint8_t n_be[66] = {
	0x01, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfa, 0x51, 0x86,
	0x87, 0x83, 0xbf, 0x2f, 0x96, 0x6b, 0x7f, 0xcc, 0x01, 0x48, 0xf7, 0x09,
	0xa5, 0xd0, 0x3b, 0xb5, 0xc9, 0xb8, 0x89, 0x9c, 0x47, 0xae, 0xbb, 0x6f,
	0xb7, 0x1e, 0x91, 0x38, 0x64, 0x09,
};

static void fill(uint8_t *out, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)rand();
}

/* 1 when 0 < p < n. The loop is test randomness, outside the operation. */
static int priv_ok(const uint8_t p[66]) {
	unsigned int i;
	int nz = 0, less = 0, more = 0;

	for(i = 0; i < 66; i++) {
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
	uint8_t priv[66], digest[64], b0[66], b1[66], rx[66], ry[66];
	uint32_t limb0[17], limb1[17], d0[17], d1[17], e[17], r[17], s[17];
	mp_crypto_mask_rng_t rng;

	(void)ctx;
	if(fixed)
		memcpy(priv, fixed_priv, 66);
	else {
		do
			fill(priv, 66);
		while(!priv_ok(priv));
	}
	fill(digest, 64);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	{
		mp_crypto_lock_t bn;
		int shared;

		bn = mp_crypto_bn_enter();
		b_split(&rng, b0, b1, priv, 66);
		bytes_to_limbs(limb0, limb1, b0, b1, 66, 17);
		shared = shares_mod_n(&rng, d0, d1, limb0, limb1, 17, 528);
		mp_crypto_bn_leave(bn);
		if(shared && mp_crypto_weierstrass_base_shares(mp_crypto_weierstrass_p521(), d0, d1, &rng, rx, ry) == YES) {
			bn = mp_crypto_bn_enter();
			mp_crypto_bn_from_be(r, 17, rx, 66);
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
	srand(0xec521);
	/* 64 traces. One trace is two 560-step ladders. */
	return(tvla_check("ecdsa_p521", op, NULL, 64));
}
