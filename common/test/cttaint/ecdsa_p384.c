/* cttaint-sca */
/* ECDSA P-384. The private key stays poisoned through sign. With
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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
#define MP_CRYPTO_ECDSA_P384_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_P384_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../../crypto/sign/ecdsa/p384/ecdsa_p384.h"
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
#include "../../crypto/sign/ecdsa/p384/ecdsa_p384.c"

static const uint8_t kat_priv[48] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
};
static const uint8_t kat_pub[96] = {
	0x3e, 0x80, 0xbb, 0x19, 0xd6, 0x50, 0x07, 0x88, 0xaa, 0xad, 0xfa, 0xb3, 0x97, 0x0a, 0xa5, 0xc3,
	0x9e, 0x75, 0xd7, 0x9b, 0xf8, 0xdc, 0x81, 0xe8, 0x23, 0xd4, 0x90, 0x83, 0x01, 0xa6, 0xff, 0xb0,
	0xee, 0x8f, 0xc6, 0xe4, 0xc7, 0x6c, 0xf0, 0x3d, 0x46, 0xa7, 0xa3, 0x79, 0x76, 0x98, 0x15, 0xc9,
	0x0d, 0x23, 0xc1, 0xbc, 0xdb, 0xcf, 0x4d, 0xd3, 0x7f, 0x43, 0x4f, 0x05, 0xae, 0x9c, 0x52, 0x4c,
	0x7f, 0x72, 0x19, 0xc3, 0xde, 0xaa, 0x77, 0x8e, 0xef, 0xe3, 0xe8, 0xe6, 0x20, 0xda, 0x82, 0x3c,
	0x26, 0x70, 0xcb, 0x02, 0x33, 0x21, 0xce, 0x85, 0x13, 0x22, 0xbb, 0xd1, 0xc4, 0x49, 0x32, 0xaa,
};
static const uint8_t kat_sig[96] = {
	0x8a, 0x59, 0x8b, 0xc9, 0x0c, 0x74, 0x07, 0x2f, 0x50, 0x78, 0xda, 0xa2, 0xdb, 0xd3, 0xef, 0xb9,
	0xad, 0xd6, 0xe3, 0xe3, 0xe3, 0x76, 0x36, 0x0d, 0xde, 0x25, 0xd2, 0xe7, 0x8c, 0x64, 0xae, 0xc9,
	0xda, 0xe5, 0x82, 0x1d, 0x42, 0xbe, 0xe6, 0x45, 0x3c, 0xe7, 0x41, 0xb1, 0x07, 0x07, 0x60, 0x9b,
	0xc9, 0x88, 0xbf, 0x3d, 0xbd, 0x01, 0xad, 0x09, 0x07, 0x17, 0x75, 0x00, 0x70, 0xca, 0xca, 0xf8,
	0x13, 0x00, 0x21, 0x72, 0x82, 0x59, 0x20, 0x93, 0x1a, 0xbf, 0xf9, 0x37, 0x4e, 0xcf, 0x8d, 0x7d,
	0x2d, 0xd6, 0x4d, 0xbd, 0x99, 0x61, 0x76, 0xa4, 0x19, 0xc6, 0xbe, 0x67, 0x97, 0xeb, 0x6e, 0x19,
};

int main(void) {
#ifdef MP_CRYPTO_SCA
	uint8_t raw[48];
#endif
	uint8_t priv[MP_CRYPTO_ECDSA_P384_PRIV], pub[96], sig[96], priv2[MP_CRYPTO_ECDSA_P384_PRIV];
	static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };

	ct_public((void *)kat_pub, sizeof(kat_pub));
	ct_public((void *)kat_sig, sizeof(kat_sig));
	ct_public((void *)msg, sizeof(msg));
	if(mp_crypto_ecdsa_p384_verify(kat_pub, msg, sizeof(msg), kat_sig, 96) != YES) {
		fprintf(stderr, "ecdsa p384 verify failed\n");
		return(2);
	}
#ifdef MP_CRYPTO_SCA
	memcpy(raw, kat_priv, sizeof(raw));
	ct_poison(raw, sizeof(raw));
	ct_set(priv, sizeof(priv), 0);
	if(mp_crypto_ecdsa_p384_priv_import(raw, priv) != TRUE) {
		fprintf(stderr, "ecdsa p384 import failed\n");
		return(2);
	}
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	ct_set(priv2, sizeof(priv2), 0);
	if(mp_crypto_ecdsa_p384_sign(priv, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa p384 sca sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_p384_sign_to(priv, priv2, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa p384 sca sign_to failed\n");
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
	if(mp_crypto_ecdsa_p384_sign(priv, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa p384 sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	ct_poison(priv, sizeof(priv));
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_ecdsa_p384_sign_to(priv, priv2, msg, sizeof(msg), sig) != 96) {
		fprintf(stderr, "ecdsa p384 sign_to failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_public(priv2, sizeof(priv2));
	ct_use(sig, sizeof(sig));
	ct_use(priv2, sizeof(priv2));
#endif
	return(0);
}
