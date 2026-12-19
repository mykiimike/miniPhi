/* cttaint-sca */
/* SM2. With MP_CRYPTO_SCA the seed is secret through key generation (only
 * the zero / n-1 bit and the public key are published). The stored shares
 * stay secret through sign_k. The message, the user id and the forced nonce
 * bytes are public. The signature is published after the call returns. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_SM2
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#include <mp.h>
#include <crypto/sm3.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/sm2.h>
#include "harness.h"

#include "../../crypto/hash/sm3/sm3.c"
#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/weierstrass/weierstrass.c"
#include "../../crypto/sign/sm2/sm2.c"

int main(void) {
	uint8_t seed[32], priv[MP_CRYPTO_SM2_PRIV], pub[64], sig[64];
	uint8_t priv2[MP_CRYPTO_SM2_PRIV], k[32];
	static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };
	unsigned int i;

	for(i = 0; i < sizeof(seed); i++)
		seed[i] = 0x11;
	for(i = 0; i < sizeof(k); i++)
		k[i] = 0x22;
	ct_public((void *)msg, sizeof(msg));
	ct_public(k, sizeof(k));
#ifdef MP_CRYPTO_SCA
	ct_poison(seed, sizeof(seed));
#else
	ct_public(seed, sizeof(seed));
#endif
	ct_set(priv, sizeof(priv), 0);
	ct_set(priv2, sizeof(priv2), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_sm2_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "sm2 keypair failed\n");
		return(2);
	}
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
	ct_poison(priv, sizeof(priv));
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, msg, sizeof(msg), k, sizeof(k), sig) != 64) {
		fprintf(stderr, "sm2 sign_k failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	if(mp_crypto_sm2_verify(pub, msg, sizeof(msg), sig, 64) != YES) {
		fprintf(stderr, "sm2 verify failed\n");
		return(2);
	}
	ct_set(sig, sizeof(sig), 0xa5);
	ct_poison(priv, sizeof(priv));
	/* No RNG in this harness: sign_to must fail closed and leave sig alone. */
	if(mp_crypto_sm2_sign_to(priv, priv2, msg, sizeof(msg), sig) != 0 || sig[0] != 0xa5) {
		fprintf(stderr, "sm2 sign_to wrote on RNG failure\n");
		return(2);
	}
	ct_use(priv, sizeof(priv));
	ct_use(priv2, sizeof(priv2));
	return(0);
}
