/* cttaint-sca */
/* RSA-KEM decapsulation. Keygen and encapsulation run on clean inputs.
 * p, q, d, dp, dq and qinv are then poisoned. The shared secret stays
 * secret, including the implicit-rejection output. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_SIGN_RSA
#define SUPPORT_COMMON_CRYPTO_KEM_RSAKEM
#define MP_CRYPTO_RSA_BITS 3072
#define MP_CRYPTO_RSA_BLINDING
#define MP_CRYPTO_RSA_TEST
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/shake.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hmac_drbg.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rsa.h>
#include <crypto/rsakem.h>
#include "harness.h"

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size);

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
#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/hash/index.c"
#include "../../crypto/mac/hmac/hmac.c"
#include "../../crypto/rng/hmac_drbg/hmac_drbg.c"

/* The signer and the KEM each keep their own scratch. Rename the signer. */
#define _p _rsa_p
#define _q _rsa_q
#define _dp _rsa_dp
#define _dq _rsa_dq
#define _qinv _rsa_qinv
#define _m1 _rsa_m1
#define _m2 _rsa_m2
#define _h _rsa_h
#define _n _rsa_n
#define _wide _rsa_wide
#define _acc _rsa_acc
#define _prod _rsa_prod
#define _blind _rsa_blind
#define _raw _rsa_raw
#define _noise _rsa_noise
#define _sca_rng _rsa_sca_rng
#define _sca_live _rsa_sca_live
#define _sca_begin _rsa_sca_begin
#define _sca_end _rsa_sca_end
#define _wipe _rsa_wipe
#define _load_prime _rsa_load_prime
#define _word_add _rsa_word_add
#define _blind_on _rsa_blind_on
#define _bytes _rsa_bytes
#define _mask64 _rsa_mask64
#define _private_exp _rsa_private_exp
#define _blind_bytes _rsa_blind_bytes
#define _apply_blind _rsa_apply_blind
#define _unblind _rsa_unblind
#include "../../crypto/sign/rsa/rsa.c"
#undef _p
#undef _q
#undef _dp
#undef _dq
#undef _qinv
#undef _m1
#undef _m2
#undef _h
#undef _n
#undef _wide
#undef _acc
#undef _prod
#undef _blind
#undef _raw
#undef _noise
#undef _sca_rng
#undef _sca_live
#undef _sca_begin
#undef _sca_end
#undef _wipe
#undef _load_prime
#undef _word_add
#undef _blind_on
#undef _bytes
#undef _mask64
#undef _private_exp
#undef _blind_bytes
#undef _apply_blind
#undef _unblind
#include "../../crypto/kem/rsa/rsa.c"

static mp_crypto_hmac_drbg_t _hook_drbg;
static uint32_t _rng = 1;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < size; i++) {
		_rng = _rng * 1664525u + 1013904223u;
		p[i] = (uint8_t)(_rng >> 16);
	}
	return(TRUE);
}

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
	static uint8_t priv[MP_CRYPTO_RSAKEM_PRIV];
	static uint8_t pub[MP_CRYPTO_RSAKEM_PUB];
	static uint8_t coins[MP_CRYPTO_RSA_MODULUS];
	static uint8_t ct[MP_CRYPTO_RSA_MODULUS];
	static uint8_t ss[32];
	static uint8_t back[32];
	unsigned int i;

	ct_public((void *)seed, sizeof(seed));
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(coins, sizeof(coins), 0);
	ct_set(ct, sizeof(ct), 0);
	ct_set(ss, sizeof(ss), 0);
	ct_set(back, sizeof(back), 0);
	coins[MP_CRYPTO_RSA_MODULUS - 1] = 2;
	if(mp_crypto_hmac_drbg_init(&_hook_drbg, "SHA256", seed, sizeof(seed), "hook", 4, NULL, 0) != TRUE)
		return(2);
	mp_crypto_rsa_test_random(hook);
	if(mp_crypto_rsa_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "rsakem keypair failed\n");
		return(2);
	}
	if(mp_crypto_rsakem_encaps(pub, sizeof(pub), coins, sizeof(coins), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct)) {
		fprintf(stderr, "rsakem encaps failed\n");
		return(2);
	}
	poison_priv(priv);
	if(mp_crypto_rsakem_decaps(priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back)) != YES) {
		fprintf(stderr, "rsakem decaps failed\n");
		return(2);
	}
	ct_use(back, sizeof(back));
	/* Out of range: the CRT still runs and the rejection secret stays secret. */
	for(i = 0; i < sizeof(ct); i++)
		ct[i] = 0xff;
	ct_public(ct, sizeof(ct));
	poison_priv(priv);
	if(mp_crypto_rsakem_decaps(priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back)) != YES) {
		fprintf(stderr, "rsakem reject failed\n");
		return(2);
	}
	ct_use(back, sizeof(back));
	return(0);
}
