/* cttaint-sca */
/* Secret scalar multiplication on the shared Weierstrass ladder.
 * The base point is public. The scalar stays poisoned through the ladder.
 * With MP_CRYPTO_SCA the call is the blinded ladder; a missing mask fails closed. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../../crypto/ecc/weierstrass/weierstrass.h"
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/weierstrass/weierstrass.c"

int main(void) {
	const mp_crypto_weierstrass_curve_t *c = mp_crypto_weierstrass_p256();
	uint8_t k[32], gx[32], gy[32], ox[32], oy[32];
	unsigned int i;

	memset(k, 0, sizeof(k));
	k[31] = 2;
	mp_crypto_weierstrass_base(c, gx, gy);
	ct_public(gx, sizeof(gx));
	ct_public(gy, sizeof(gy));
	ct_poison(k, sizeof(k));
	ct_set(ox, sizeof(ox), 0);
	ct_set(oy, sizeof(oy), 0);
	if(mp_crypto_weierstrass_mul_secret(c, k, sizeof(k), gx, gy, ox, oy) != YES) {
		fprintf(stderr, "weierstrass mul failed\n");
		return(2);
	}
	ct_public(ox, sizeof(ox));
	ct_public(oy, sizeof(oy));
	ct_use(ox, sizeof(ox));
	ct_use(oy, sizeof(oy));
	for(i = 0; i < sizeof(ox); i++)
		if(ox[i] | oy[i])
			break;
	if(i == sizeof(ox)) {
		fprintf(stderr, "weierstrass mul empty\n");
		return(2);
	}
	return(0);
}
