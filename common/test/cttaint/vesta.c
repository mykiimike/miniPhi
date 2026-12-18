/* cttaint-sca */
/* Secret scalar multiplication on Vesta. The base point is public. The
 * scalar stays poisoned through the ladder. With MP_CRYPTO_SCA the call is
 * the blinded ladder; a missing mask fails closed. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_VESTA
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../../crypto/ecc/vesta/vesta.h"
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/vesta/vesta.c"

int main(void) {
	uint8_t k[32], gx[32], gy[32], ox[32], oy[32];
	unsigned int i;

	memset(k, 0, sizeof(k));
	k[0] = 2;
	mp_crypto_vesta_base(gx, gy);
	ct_public(gx, sizeof(gx));
	ct_public(gy, sizeof(gy));
	ct_poison(k, sizeof(k));
	ct_set(ox, sizeof(ox), 0);
	ct_set(oy, sizeof(oy), 0);
	if(mp_crypto_vesta_mul(ox, oy, k, gx, gy) != YES) {
		fprintf(stderr, "vesta mul failed\n");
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
		fprintf(stderr, "vesta mul empty\n");
		return(2);
	}
	return(0);
}
