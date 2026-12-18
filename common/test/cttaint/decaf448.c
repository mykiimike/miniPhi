/* cttaint-sca */
/* Decaf448 scalar multiply. The scalar is secret. The generator encoding is
 * public. The product encoding stays secret. */

#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_ECC_DECAF448
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED448
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/edwards448.h>
#include <crypto/decaf448.h>
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/edwards/ed448/ed448.c"
#include "../../crypto/ecc/decaf448/decaf448.c"

int main(void) {
	static const uint8_t genc[56] = {
		0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
		0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x33, 0x33, 0x33, 0x33,
		0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33,
		0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33,
	};
	uint8_t scalar[56], out[56];
	mp_crypto_decaf448_t g, r;

	ct_set(scalar, sizeof(scalar), 0x42);
	ct_public((void *)genc, sizeof(genc));
	if(mp_crypto_decaf448_decode(&g, genc) != TRUE)
		return(2);
	ct_set(out, sizeof(out), 0);
	ct_poison(scalar, sizeof(scalar));
	if(mp_crypto_decaf448_scalarmult(&r, scalar, &g) != TRUE)
		return(2);
	mp_crypto_decaf448_encode(out, &r);
	ct_use(out, sizeof(out));
	if(mp_crypto_decaf448_scalarmult_base(&r, scalar) != TRUE)
		return(2);
	mp_crypto_decaf448_encode(out, &r);
	ct_use(out, sizeof(out));
	return(0);
}
