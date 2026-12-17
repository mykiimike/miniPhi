/* cttaint-sca */
/* Ed25519 sign. The message is public. The signature is published and
 * unpoisoned only after sign returns. With MP_CRYPTO_SCA the seed is secret
 * through keypair: import converts a without recombining it and declassifies
 * A. sign and sign_to then run with the whole private key poisoned. sign
 * declassifies A, R and s, which are public. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ED25519
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ed25519.h>
#include "harness.h"

#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../crypto/hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/edwards/ed25519/ed25519.c"
#include "../../crypto/sign/eddsa/ed25519/ed25519.c"

int main(void) {
	uint8_t seed[MP_CRYPTO_ED25519_SEED], priv[MP_CRYPTO_ED25519_PRIV], pub[MP_CRYPTO_ED25519_PUB], sig[MP_CRYPTO_ED25519_SIG];
	static const uint8_t msg[5] = { 'h', 'e', 'l', 'l', 'o' };

	ct_set(seed, sizeof(seed), 0x42);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
#ifdef MP_CRYPTO_SCA
	ct_poison(seed, sizeof(seed));
#endif
	if(mp_crypto_ed25519_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "ed25519 keypair failed\n");
		return(2);
	}
#ifdef MP_CRYPTO_SCA
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
#endif
	ct_poison(priv, sizeof(priv));
	if(mp_crypto_ed25519_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_ED25519_SIG) {
		fprintf(stderr, "ed25519 sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	{
		uint8_t out[MP_CRYPTO_ED25519_PRIV], sig2[MP_CRYPTO_ED25519_SIG];

		ct_set(out, sizeof(out), 0);
		ct_set(sig2, sizeof(sig2), 0);
		ct_poison(priv, sizeof(priv));
		if(mp_crypto_ed25519_sign_to(priv, out, msg, sizeof(msg), sig2) != MP_CRYPTO_ED25519_SIG) {
			fprintf(stderr, "ed25519 sign_to failed\n");
			return(2);
		}
		ct_public(sig2, sizeof(sig2));
		ct_use(sig2, sizeof(sig2));
	}
	return(0);
}
