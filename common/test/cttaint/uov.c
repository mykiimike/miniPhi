/* cttaint-sca */
/* uov-Ip. Without MP_CRYPTO_SCA, keygen runs on a clean seed, then the
 * 32-byte secret seed is poisoned. With MP_CRYPTO_SCA the seed is poisoned
 * through key generation. seed_pk and P3 are public. The signature and the
 * public key are published only after the call returns. The combined
 * success bit of the vinegar attempts is opened inside signing; that bit
 * is the published accept of the signature.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_UOV
#define MP_CRYPTO_UOV_SET Ip
#define MP_CRYPTO_UOV_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/uov.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/sign/uov/uov.c"

int main(void) {
	static uint8_t seed[32];
	static uint8_t priv[MP_CRYPTO_UOV_PRIV];
	static uint8_t alt[MP_CRYPTO_UOV_PRIV];
	static uint8_t pub[MP_CRYPTO_UOV_PK];
	static uint8_t sig[MP_CRYPTO_UOV_SIG];
	static const uint8_t msg[4] = { 'u', 'o', 'v', 't' };
	unsigned int i;

	for(i = 0; i < 32; i++)
		seed[i] = (uint8_t)(i * 3u + 1u);
	ct_set(priv, sizeof(priv), 0);
	ct_set(alt, sizeof(alt), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
#ifdef MP_CRYPTO_SCA
	ct_poison(seed, sizeof(seed));
#endif
	if(mp_crypto_uov_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "uov keypair failed\n");
		return(2);
	}
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
#ifndef MP_CRYPTO_SCA
	ct_poison(priv, sizeof(priv));
#endif
	if(mp_crypto_uov_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_UOV_SIG) {
		fprintf(stderr, "uov sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_uov_sign_to(priv, alt, msg, sizeof(msg), sig) != MP_CRYPTO_UOV_SIG) {
		fprintf(stderr, "uov sign_to failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	return(0);
}
