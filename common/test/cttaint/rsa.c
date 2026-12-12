/* cttaint-sca */
/* RSA sign: CRT, base blinding, exponent blinding, and the s^e fault check.
 * n and e stay public. p, q, d, dp, dq and qinv are secret. The signature
 * and the fault-check bit are published by the signer. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_SIGN_RSA
#define MP_CRYPTO_RSA_BITS 3072
#define MP_CRYPTO_RSA_BLINDING
#define MP_CRYPTO_RSA_TEST
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hmac_drbg.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rsa.h>
#include "harness.h"

#include "../../crypto/lock/lock.c"
#define _wide _bn_wide
#include "../../crypto/bn/bn.c"
#undef _wide
#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../crypto/hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/rng/hmac_drbg/hmac_drbg.c"
#include "../../crypto/sign/rsa/rsa.c"

static mp_crypto_hmac_drbg_t _hook_drbg;

static int hook(uint8_t *dst, unsigned int len) {
	return(mp_crypto_hmac_drbg_generate(&_hook_drbg, dst, len, NULL, 0) == TRUE);
}

static void poison_priv(uint8_t *priv) {
	ct_poison(priv + MP_CRYPTO_RSA_OFF_D, MP_CRYPTO_RSA_MODULUS);
	ct_poison(priv + MP_CRYPTO_RSA_OFF_P, MP_CRYPTO_RSA_PRIME);
	ct_poison(priv + MP_CRYPTO_RSA_OFF_Q, MP_CRYPTO_RSA_PRIME);
	ct_poison(priv + MP_CRYPTO_RSA_OFF_DP, MP_CRYPTO_RSA_PRIME);
	ct_poison(priv + MP_CRYPTO_RSA_OFF_DQ, MP_CRYPTO_RSA_PRIME);
	ct_poison(priv + MP_CRYPTO_RSA_OFF_QINV, MP_CRYPTO_RSA_PRIME);
}

int main(void) {
	static const uint8_t seed[32] = {
		1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
		17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32
	};
	static const uint8_t msg[7] = { 'm', 'i', 'n', 'i', 'P', 'h', 'i' };
	static uint8_t priv[MP_CRYPTO_RSA_PRIV];
	static uint8_t pub[MP_CRYPTO_RSA_PUB];
	static uint8_t sig[MP_CRYPTO_RSA_SIG];
	unsigned int n;

	ct_public((void *)seed, sizeof(seed));
	ct_public((void *)msg, sizeof(msg));
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_hmac_drbg_init(&_hook_drbg, "SHA256", seed, sizeof(seed), "hook", 4, NULL, 0) != TRUE)
		return(2);
	mp_crypto_rsa_test_random(hook);
	mp_crypto_rsa_test_blinding(-1);
	mp_crypto_rsa_test_fault(0);
	if(mp_crypto_rsa_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "rsa keypair failed\n");
		return(2);
	}
	poison_priv(priv);
	n = mp_crypto_rsa_sign(priv, msg, sizeof(msg), sig);
	if(n != MP_CRYPTO_RSA_SIG) {
		fprintf(stderr, "rsa sign failed\n");
		return(2);
	}
	ct_use(sig, sizeof(sig));
	/* A flipped CRT half must refuse. The refusal is the public fault bit. */
	mp_crypto_rsa_test_fault(1);
	ct_set(sig, sizeof(sig), 0);
	poison_priv(priv);
	n = mp_crypto_rsa_sign(priv, msg, sizeof(msg), sig);
	mp_crypto_rsa_test_fault(0);
	if(n != 0) {
		fprintf(stderr, "rsa fault check accepted\n");
		return(2);
	}
	return(0);
}
