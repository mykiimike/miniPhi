/* cttaint-sca */
/* ML-KEM-512 decaps. Keygen and encaps run on clean seeds. Only s_hat and z
 * are then poisoned; the embedded encapsulation key and H(ek) stay public.
 * The shared secret stays secret. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_KEM_MLKEM
#define MP_CRYPTO_MLKEM_LEVEL 512
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/mlkem.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/kem/mlkem/mlkem.c"

int main(void) {
	static uint8_t seed[MP_CRYPTO_MLKEM_SEED];
	static uint8_t coins[MP_CRYPTO_MLKEM_COINS];
	static uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	static uint8_t pub[MP_CRYPTO_MLKEM_PUB];
	static uint8_t ct[MP_CRYPTO_MLKEM_CT];
	static uint8_t ss[MP_CRYPTO_MLKEM_SS];
	static uint8_t back[MP_CRYPTO_MLKEM_SS];
	size_t shat = (size_t)MP_CRYPTO_MLKEM_K * MP_CRYPTO_MLKEM_POLY12;

	ct_set(seed, sizeof(seed), 0x11);
	ct_set(coins, sizeof(coins), 0x22);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(ct, sizeof(ct), 0);
	ct_set(ss, sizeof(ss), 0);
	ct_set(back, sizeof(back), 0);
	if(mp_crypto_mlkem_keypair(seed, sizeof(seed), priv, sizeof(priv), pub, sizeof(pub)) != TRUE) {
		fprintf(stderr, "mlkem keypair failed\n");
		return(2);
	}
	if(mp_crypto_mlkem_encaps(pub, sizeof(pub), coins, sizeof(coins), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct)) {
		fprintf(stderr, "mlkem encaps failed\n");
		return(2);
	}
	ct_poison(priv, shat);
#ifdef MP_CRYPTO_SCA
	/* z share 0, s_hat share 1, z share 1. ek and H(ek) stay public. */
	ct_poison(priv + shat + MP_CRYPTO_MLKEM_PUB + 32, sizeof(priv) - (shat + MP_CRYPTO_MLKEM_PUB + 32));
#else
	ct_poison(priv + MP_CRYPTO_MLKEM_DK - 32, 32);
#endif
	mp_crypto_mlkem_decaps(priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back));
	ct_use(back, sizeof(back));
	return(0);
}
