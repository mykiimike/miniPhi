/* cttaint-sca */
/* FrodoKEM-640-SHAKE decaps. Keygen and encaps run on clean seeds. Then only
 * s and S are poisoned (s0/S0 and, when masked, s1/S1). The public key and
 * SHAKE(pk) embedded in the secret key stay public. The shared secret stays
 * secret. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_FRODO
#define MP_CRYPTO_FRODO_LEVEL 640
#define MP_CRYPTO_FRODO_PRG SHAKE
#define MP_CRYPTO_FRODO_VARIANT FRODO
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/frodo.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/kem/frodo/frodo.c"

int main(void) {
	static uint8_t seed[MP_CRYPTO_FRODO_SEED];
	static uint8_t coins[MP_CRYPTO_FRODO_COINS];
	static uint8_t priv[MP_CRYPTO_FRODO_PRIV];
	static uint8_t pub[MP_CRYPTO_FRODO_PUB];
	static uint8_t ct[MP_CRYPTO_FRODO_CT];
	static uint8_t ss[MP_CRYPTO_FRODO_SS];
	static uint8_t back[MP_CRYPTO_FRODO_SS];
	size_t sbytes = 2u * MP_CRYPTO_FRODO_N * MP_CRYPTO_FRODO_NBAR;

	ct_set(seed, sizeof(seed), 0x11);
	ct_set(coins, sizeof(coins), 0x22);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(ct, sizeof(ct), 0);
	ct_set(ss, sizeof(ss), 0);
	ct_set(back, sizeof(back), 0);
	if(mp_crypto_frodo_keypair(seed, sizeof(seed), priv, sizeof(priv), pub, sizeof(pub)) != TRUE) {
		fprintf(stderr, "frodo keypair failed\n");
		return(2);
	}
	if(mp_crypto_frodo_encaps(pub, sizeof(pub), coins, sizeof(coins), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct)) {
		fprintf(stderr, "frodo encaps failed\n");
		return(2);
	}
	ct_poison(priv, MP_CRYPTO_FRODO_SS);
	ct_poison(priv + MP_CRYPTO_FRODO_SS + MP_CRYPTO_FRODO_PUB, sbytes);
#ifdef MP_CRYPTO_SCA
	ct_poison(priv + MP_CRYPTO_FRODO_PRIV_STD, sizeof(priv) - MP_CRYPTO_FRODO_PRIV_STD);
#endif
	mp_crypto_frodo_decaps(priv, sizeof(priv), ct, sizeof(ct), back, sizeof(back));
	ct_use(back, sizeof(back));
	return(0);
}
