/* Leakage test. Not linked into the firmware.
 * Secret: the G1 scalar, fixed or a fresh valid one.
 * Public: the generator. The run is the blinded secret ladder.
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

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_BLS12_381
#include <mp.h>
#include <tvla.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include "../bls12_381.h"

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../bls12_381.c"

static const uint8_t fixed_k[32] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02,
};

static void fill(void *out, unsigned int n) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static int tvla_scalar_ok(const uint8_t k[32]) {
	static const uint8_t r[32] = {
		0x73, 0xed, 0xa7, 0x53, 0x29, 0x9d, 0x7d, 0x48, 0x33, 0x39, 0xd8, 0x08, 0x09, 0xa1, 0xd8, 0x05,
		0x53, 0xbd, 0xa4, 0x02, 0xff, 0xfe, 0x5b, 0xfe, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x01,
	};
	int i, nz = 0, less = 0, more = 0;

	for(i = 0; i < 32; i++) {
		nz |= k[i];
		if(!less && !more) {
			if(k[i] < r[i])
				less = 1;
			else if(k[i] > r[i])
				more = 1;
		}
	}
	return(nz && less);
}

static void op(int fixed, void *ctx) {
	uint8_t k[32], g[48], out[48];

	(void)ctx;
	mp_crypto_bls12_381_g1_generator(g);
	if(fixed)
		memcpy(k, fixed_k, 32);
	else {
		do
			fill(k, 32);
		while(!tvla_scalar_ok(k));
	}
	if(mp_crypto_bls12_381_g1_mul_secret(out, k, g, 48) != YES)
		memset(out, 0, sizeof(out));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(out, sizeof(out));
}

int main(void) {
	srand(0xb1381);
	return(tvla_check("bls12_381_g1", op, NULL, 80));
}
