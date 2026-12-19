/* cttaint-sca */
/* MAYO_1. The seed is poisoned. The public key and the signature are
 * published only after the call returns. With MP_CRYPTO_SCA both shares
 * of the stored seed are poisoned again before signing. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MAYO
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_CRYPTO_MAYO_DETERMINISTIC
#define MP_CRYPTO_MAYO_SET 1
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/mayo.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/sign/mayo/mayo.c"

int main(void) {
	static uint8_t seed[MP_CRYPTO_MAYO_SK_SIZE];
	static uint8_t priv[MP_CRYPTO_MAYO_PRIV];
	static uint8_t pub[MP_CRYPTO_MAYO_PK_SIZE];
	static uint8_t sig[MP_CRYPTO_MAYO_SIG_SIZE];
	static const uint8_t msg[4] = { 'm', 'a', 'y', 'o' };

	ct_set(seed, sizeof(seed), 0x4d);
	if(mp_crypto_mayo_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(1);
	ct_public(pub, sizeof(pub));
#ifdef MP_CRYPTO_SCA
	ct_poison(priv, sizeof(priv));
#endif
	if(mp_crypto_mayo_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_MAYO_SIG_SIZE)
		return(1);
	ct_public(sig, sizeof(sig));
	ct_public(priv, sizeof(priv));
	return(0);
}
