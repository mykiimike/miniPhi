/* cttaint-sca */
/* Ed448 sign. The message is public. The signature is published and
 * unpoisoned only after sign returns. With MP_CRYPTO_SCA the seed is secret
 * through keypair: import converts a without recombining it and declassifies
 * A. sign and sign_to then run with the whole private key poisoned. sign
 * declassifies A, R and S, which are public. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_EDDSA_ED448
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED448
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ed448.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/edwards/ed448/ed448.c"
#include "../../crypto/sign/eddsa/ed448/ed448.c"

int main(void) {
	uint8_t seed[MP_CRYPTO_ED448_SEED], priv[MP_CRYPTO_ED448_PRIV], pub[MP_CRYPTO_ED448_PUB], sig[MP_CRYPTO_ED448_SIG];
	static const uint8_t msg[5] = { 'h', 'e', 'l', 'l', 'o' };

	ct_set(seed, sizeof(seed), 0x42);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
#ifdef MP_CRYPTO_SCA
	ct_poison(seed, sizeof(seed));
#endif
	if(mp_crypto_ed448_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "ed448 keypair failed\n");
		return(2);
	}
#ifdef MP_CRYPTO_SCA
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
#endif
	ct_poison(priv, sizeof(priv));
	if(mp_crypto_ed448_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_ED448_SIG) {
		fprintf(stderr, "ed448 sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	{
		uint8_t out[MP_CRYPTO_ED448_PRIV], sig2[MP_CRYPTO_ED448_SIG];

		ct_set(out, sizeof(out), 0);
		ct_set(sig2, sizeof(sig2), 0);
		ct_poison(priv, sizeof(priv));
		if(mp_crypto_ed448_sign_to(priv, out, msg, sizeof(msg), sig2) != MP_CRYPTO_ED448_SIG) {
			fprintf(stderr, "ed448 sign_to failed\n");
			return(2);
		}
		ct_public(sig2, sizeof(sig2));
		ct_use(sig2, sizeof(sig2));
	}
	return(0);
}
