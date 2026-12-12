/* cttaint-sca */
/* HQC-128 decaps. Keygen, encaps and encaps_rng run on clean seeds. The
 * secret seed and sigma (both shares when masked) are then poisoned.
 * Decapsulation of both ciphertexts and the out-of-place refresh run.
 * The public key stored at the end of the secret key stays public. The
 * shared secret stays secret. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_HQC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/hqc.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/kem/hqc/hqc.c"

int main(void) {
	static uint8_t seed[MP_CRYPTO_HQC_SEED];
	static uint8_t coins[MP_CRYPTO_HQC_COINS];
	static uint8_t priv[MP_CRYPTO_HQC_PRIV];
	static uint8_t priv2[MP_CRYPTO_HQC_PRIV];
	static uint8_t pub[MP_CRYPTO_HQC_PUB];
	static uint8_t ct[MP_CRYPTO_HQC_CT];
	static uint8_t ct2[MP_CRYPTO_HQC_CT];
	static uint8_t ss[MP_CRYPTO_HQC_SS];
	static uint8_t ss2[MP_CRYPTO_HQC_SS];
	static uint8_t back[MP_CRYPTO_HQC_SS];
	size_t secret;

	ct_set(seed, sizeof(seed), 0x11);
	ct_set(coins, sizeof(coins), 0x22);
	ct_set(priv, sizeof(priv), 0);
	ct_set(priv2, sizeof(priv2), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(ct, sizeof(ct), 0);
	ct_set(ct2, sizeof(ct2), 0);
	ct_set(ss, sizeof(ss), 0);
	ct_set(ss2, sizeof(ss2), 0);
	ct_set(back, sizeof(back), 0);
	if(mp_crypto_hqc_keypair(seed, sizeof(seed), priv, sizeof(priv), pub, sizeof(pub)) != TRUE) {
		fprintf(stderr, "hqc keypair failed\n");
		return(2);
	}
	if(mp_crypto_hqc_encaps(pub, sizeof(pub), coins, sizeof(coins), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct)) {
		fprintf(stderr, "hqc encaps failed\n");
		return(2);
	}
	if(mp_crypto_hqc_encaps_rng(pub, sizeof(pub), ss2, sizeof(ss2), ct2, sizeof(ct2)) != sizeof(ct2)) {
		fprintf(stderr, "hqc encaps_rng failed\n");
		return(2);
	}
#ifdef MP_CRYPTO_SCA
	secret = 2u * MP_CRYPTO_HQC_SEED_BYTES + 2u * MP_CRYPTO_HQC_MSG;
#else
	secret = MP_CRYPTO_HQC_SEED_BYTES + MP_CRYPTO_HQC_MSG;
#endif
	ct_poison(priv, secret);
	mp_crypto_hqc_decaps(priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back));
	ct_use(back, sizeof(back));
	mp_crypto_hqc_decaps(priv, sizeof(priv), ct2, sizeof(ct2), back, sizeof(back));
	ct_use(back, sizeof(back));
	mp_crypto_hqc_decaps_to(priv, sizeof(priv), priv2, sizeof(priv2), ct, sizeof(ct), back, sizeof(back));
	ct_use(back, sizeof(back));
	return(0);
}
