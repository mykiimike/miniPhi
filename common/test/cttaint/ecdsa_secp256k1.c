/* cttaint-sca */
/* ECDSA secp256k1. With MP_CRYPTO_SCA the seed is secret through key generation
 * (only the zero bit and the public key are published). The stored shares
 * stay secret through sign and sign_to. The message is public. The signature
 * is published and unpoisoned only after the call returns. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_DETERMINISTIC 1
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_secp256k1.h>
#include "harness.h"

#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../crypto/hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/weierstrass/weierstrass.c"
#include "../../crypto/sign/ecdsa/secp256k1/ecdsa_secp256k1.c"

int main(void) {
	uint8_t seed[32], priv[MP_CRYPTO_ECDSA_SECP256K1_PRIV], pub[64], sig[64];
	uint8_t priv2[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
	static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };
	unsigned int i;

	/* 32 bytes of 0x11 is below the secp256k1 order. */
	for(i = 0; i < sizeof(seed); i++)
		seed[i] = 0x11;
#ifdef MP_CRYPTO_SCA
	ct_poison(seed, sizeof(seed));
#else
	ct_public(seed, sizeof(seed));
#endif
	ct_set(priv, sizeof(priv), 0);
	ct_set(priv2, sizeof(priv2), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_secp256k1_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "ecdsa keypair failed\n");
		return(2);
	}
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
	ct_poison(priv, sizeof(priv));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, msg, sizeof(msg), sig) != 64) {
		fprintf(stderr, "ecdsa sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_set(sig, sizeof(sig), 0);
	ct_poison(priv, sizeof(priv));
	if(mp_crypto_ecdsa_secp256k1_sign_to(priv, priv2, msg, sizeof(msg), sig) != 64) {
		fprintf(stderr, "ecdsa sign_to failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	return(0);
}
