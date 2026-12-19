/* cttaint-sca */
/* ECDSA brainpoolP384r1. The private key stays poisoned through sign. With
 * MP_CRYPTO_SCA the raw scalar is split before it is stored, and the
 * shares stay poisoned through the masked nonce and the two ladders.
 * The signature is published only after the call returns. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../../crypto/sign/ecdsa/brainpoolp384r1/ecdsa_brainpoolp384r1.h"
#include "harness.h"

#include "../../crypto/hash/sha512/sha512.c"
#include "../../crypto/hash/sha384/sha384.c"
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#include "../../crypto/ecc/weierstrass/weierstrass.c"
#include "../../crypto/sign/ecdsa/brainpoolp384r1/ecdsa_brainpoolp384r1.c"

static const uint8_t kat_priv[48] = {
	0x6b, 0x9d, 0x3d, 0xad, 0x2e, 0x1b, 0x8c, 0x1c, 0x05, 0xb1, 0x98, 0x75, 0xb6, 0x65, 0x9f, 0x4d,
	0xe2, 0x3c, 0x3b, 0x66, 0x7b, 0xf2, 0x97, 0xba, 0x9a, 0xa4, 0x77, 0x40, 0x78, 0x71, 0x37, 0xd8,
	0x96, 0xd5, 0x72, 0x4e, 0x4c, 0x70, 0xa8, 0x25, 0xf8, 0x72, 0xc9, 0xea, 0x60, 0xd2, 0xed, 0xf5
};
static const uint8_t kat_pub[96] = {
	0x1b, 0xaa, 0xec, 0x5f, 0x74, 0x84, 0x6e, 0x06, 0x5d, 0xd9, 0xfa, 0x99, 0x78, 0x46, 0x2f, 0x28,
	0x9c, 0x79, 0xae, 0x9d, 0x86, 0xfe, 0x0d, 0x9a, 0xda, 0xed, 0x44, 0x7e, 0x1e, 0x6d, 0xc9, 0xf5,
	0xb7, 0x16, 0x22, 0xa2, 0xac, 0x83, 0x60, 0x7b, 0xeb, 0xde, 0x86, 0xda, 0xb0, 0x7e, 0x39, 0x03,
	0x25, 0x0d, 0x27, 0x8b, 0x9c, 0xc8, 0x15, 0x15, 0x3c, 0x28, 0xad, 0x6c, 0x15, 0x5e, 0xca, 0x5d,
	0xb4, 0x2d, 0x61, 0x20, 0x33, 0x96, 0xa2, 0x85, 0x2f, 0x9f, 0xc6, 0x06, 0x2e, 0xe7, 0xac, 0x21,
	0x2b, 0x65, 0xa2, 0xc9, 0xaf, 0x6b, 0x19, 0x25, 0x5f, 0x80, 0xe2, 0xa0, 0xb3, 0x19, 0xd9, 0x03
};
static const uint8_t kat_sig[96] = {
	0x30, 0x71, 0x46, 0x65, 0x5f, 0x40, 0x7e, 0x66, 0x05, 0x7d, 0xfa, 0x6c, 0x89, 0xc4, 0x23, 0xe2,
	0x0f, 0x04, 0xcb, 0xbc, 0xe9, 0xf5, 0x3b, 0xb6, 0xd6, 0x40, 0x9e, 0xfb, 0x66, 0x92, 0x76, 0x61,
	0x64, 0xae, 0x06, 0x0c, 0x07, 0x13, 0x33, 0xa3, 0xa4, 0x3b, 0xc1, 0xa2, 0x97, 0x53, 0x24, 0xea,
	0x6f, 0xb4, 0x3a, 0x1c, 0xb6, 0x65, 0x05, 0xd5, 0xe8, 0x82, 0xcc, 0x20, 0x49, 0xe3, 0xf8, 0x34,
	0x08, 0xdc, 0xe5, 0x37, 0x3c, 0xb8, 0x0c, 0x8d, 0x1d, 0xaa, 0x68, 0x61, 0x53, 0x91, 0x9c, 0x86,
	0x2a, 0xe1, 0xbf, 0x19, 0xc4, 0x64, 0xc1, 0xf9, 0x49, 0xb6, 0x78, 0x37, 0x08, 0xa1, 0x1b, 0xe3
};

int main(void) {
#ifdef MP_CRYPTO_SCA
	uint8_t raw[48];
#endif
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV], pub[96], sig[96], priv2[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV];
	static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };

	ct_public((void *)kat_pub, sizeof(kat_pub));
	ct_public((void *)kat_sig, sizeof(kat_sig));
	ct_public((void *)msg, sizeof(msg));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(kat_pub, msg, sizeof(msg), kat_sig, 96) != YES) {
		fprintf(stderr, "ecdsa brainpoolp384r1 verify failed\n");
		return(2);
	}
#ifdef MP_CRYPTO_SCA
	memcpy(raw, kat_priv, sizeof(raw));
	ct_poison(raw, sizeof(raw));
	ct_set(priv, sizeof(priv), 0);
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(raw, priv) != TRUE) {
		fprintf(stderr, "ecdsa brainpoolp384r1 import failed\n");
		return(2);
	}
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	ct_set(priv2, sizeof(priv2), 0);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa brainpoolp384r1 sca sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign_to(priv, priv2, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa brainpoolp384r1 sca sign_to failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_public(priv2, sizeof(priv2));
	ct_use(sig, sizeof(sig));
	ct_use(priv2, sizeof(priv2));
	(void)pub;
#else
	memcpy(priv, kat_priv, sizeof(kat_priv));
	ct_poison(priv, sizeof(priv));
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	ct_set(priv2, sizeof(priv2), 0);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa brainpoolp384r1 sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign_to(priv, priv2, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa brainpoolp384r1 sign_to failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_public(priv2, sizeof(priv2));
	ct_use(sig, sizeof(sig));
	ct_use(priv2, sizeof(priv2));
#endif
	return(0);
}
