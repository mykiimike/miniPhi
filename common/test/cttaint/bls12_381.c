/* cttaint-sca */
/* Secret G1 scalar multiplication. The base is public. The scalar stays poisoned. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_BLS12_381
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../../crypto/ecc/bls12_381/bls12_381.h"
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/bls12_381/bls12_381.c"

int main(void) {
	uint8_t k[32], g[48], out[48];
	unsigned int i;

	memset(k, 0, sizeof(k));
	k[31] = 2;
	mp_crypto_bls12_381_g1_generator(g);
	ct_public(g, sizeof(g));
	ct_poison(k, sizeof(k));
	ct_set(out, sizeof(out), 0);
	if(mp_crypto_bls12_381_g1_mul_secret(out, k, g, 48) != YES) {
		fprintf(stderr, "bls12_381 mul failed\n");
		return(2);
	}
	ct_public(out, sizeof(out));
	ct_use(out, sizeof(out));
	for(i = 0; i < sizeof(out); i++)
		if(out[i])
			break;
	if(i == sizeof(out)) {
		fprintf(stderr, "bls12_381 mul empty\n");
		return(2);
	}
	return(0);
}
