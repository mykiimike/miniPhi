/* cttaint-sca */
/* ECDSA brainpoolP256r1. The private key stays poisoned through sign. With
 * MP_CRYPTO_SCA the raw scalar is split before it is stored, and the
 * shares stay poisoned through the masked nonce and the two ladders.
 * The signature is published only after the call returns. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../../crypto/sign/ecdsa/brainpoolp256r1/ecdsa_brainpoolp256r1.h"
#include "harness.h"

#include "../../crypto/ct/ct.c"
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
#include "../../crypto/sign/ecdsa/brainpoolp256r1/ecdsa_brainpoolp256r1.c"

static const uint8_t kat_priv[32] = {
	0x1f, 0xb4, 0x51, 0xfc, 0xa3, 0xcb, 0xcb, 0x5a, 0x2c, 0xf6, 0x16, 0xc6, 0xca, 0x2e, 0x49, 0x21,
	0xc2, 0x17, 0x49, 0x37, 0x81, 0x86, 0xf4, 0x1a, 0xeb, 0x6c, 0x53, 0xa8, 0x7a, 0xc7, 0x10, 0x7a
};
static const uint8_t kat_pub[64] = {
	0x0d, 0xbc, 0xf5, 0xa5, 0xa3, 0xb5, 0x7a, 0x43, 0x4a, 0x94, 0xb1, 0x4e, 0xab, 0x30, 0x16, 0x4d,
	0x20, 0x02, 0x32, 0xdb, 0xe7, 0x1d, 0x68, 0x84, 0x1a, 0x6b, 0x36, 0x59, 0x6d, 0x0c, 0x48, 0x0d,
	0x22, 0x66, 0x32, 0xb9, 0xa4, 0xce, 0x64, 0x3c, 0xca, 0xfb, 0x07, 0xb7, 0x89, 0x0f, 0x49, 0xc5,
	0xd3, 0xcc, 0x6b, 0x53, 0xa8, 0xa5, 0x11, 0x68, 0x2b, 0xc3, 0xc6, 0xb6, 0xa4, 0x16, 0x1a, 0xfb
};
static const uint8_t kat_sig[64] = {
	0x8a, 0x0d, 0xd0, 0x8a, 0x98, 0x5f, 0xf3, 0x65, 0x4c, 0x57, 0x40, 0x6b, 0x4d, 0x70, 0x3d, 0xb6,
	0x23, 0x0d, 0xcc, 0x51, 0xb4, 0x9f, 0x9e, 0x33, 0xc4, 0x2b, 0xb3, 0xbf, 0x9c, 0xb9, 0x4d, 0x40,
	0x88, 0x08, 0x1f, 0x34, 0x84, 0xd1, 0x3c, 0xe4, 0x9d, 0xc4, 0x58, 0x77, 0x22, 0x09, 0x50, 0x3f,
	0x28, 0xbc, 0x74, 0xdc, 0xef, 0xd4, 0x46, 0x76, 0x51, 0x91, 0x3e, 0xd8, 0xb4, 0xfb, 0x15, 0x7b
};

int main(void) {
#ifdef MP_CRYPTO_SCA
	uint8_t raw[32];
#endif
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV], pub[64], sig[64], priv2[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV];
	static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };

	ct_public((void *)kat_pub, sizeof(kat_pub));
	ct_public((void *)kat_sig, sizeof(kat_sig));
	ct_public((void *)msg, sizeof(msg));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(kat_pub, msg, sizeof(msg), kat_sig, 64) != YES) {
		fprintf(stderr, "ecdsa brainpoolp256r1 verify failed\n");
		return(2);
	}
#ifdef MP_CRYPTO_SCA
	memcpy(raw, kat_priv, sizeof(raw));
	ct_poison(raw, sizeof(raw));
	ct_set(priv, sizeof(priv), 0);
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(raw, priv) != TRUE) {
		fprintf(stderr, "ecdsa brainpoolp256r1 import failed\n");
		return(2);
	}
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	ct_set(priv2, sizeof(priv2), 0);
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, msg, sizeof(msg), sig) != 64) {
		fprintf(stderr, "ecdsa brainpoolp256r1 sca sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_brainpoolp256r1_sign_to(priv, priv2, msg, sizeof(msg), sig) != 64) {
		fprintf(stderr, "ecdsa brainpoolp256r1 sca sign_to failed\n");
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
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, msg, sizeof(msg), sig) != 64) {
		fprintf(stderr, "ecdsa brainpoolp256r1 sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_brainpoolp256r1_sign_to(priv, priv2, msg, sizeof(msg), sig) != 64) {
		fprintf(stderr, "ecdsa brainpoolp256r1 sign_to failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_public(priv2, sizeof(priv2));
	ct_use(sig, sizeof(sig));
	ct_use(priv2, sizeof(priv2));
#endif
	return(0);
}
