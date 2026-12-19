/* cttaint-sca */
/* FN-DSA-512. Without MP_CRYPTO_SCA, keygen runs on a clean seed, then the
 * secret key is poisoned and the signature is published only after sign.
 * With MP_CRYPTO_SCA the stored shares are poisoned before sign. Key
 * generation follows the reference solver: a discarded candidate is a
 * public rejection, and the seed is not poisoned through that solver.
 * The sampler opens only the accept bit of each rejection. BerExp reads
 * a fixed eight-byte window and installs the prefix the reference would
 * have kept. The compressed signature is written by a scan that does not
 * index the output at a secret length. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
#define MP_CRYPTO_FNDSA_LEVEL 1
#define MP_CRYPTO_FNDSA_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/fndsa.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/bn/bn.c"
#include "../../crypto/sign/fndsa/codec.c"
#include "../../crypto/sign/fndsa/common.c"
#include "../../crypto/sign/fndsa/fft.c"
#include "../../crypto/sign/fndsa/fpr.c"
#include "../../crypto/sign/fndsa/keygen.c"
#include "../../crypto/sign/fndsa/rng.c"
#include "../../crypto/sign/fndsa/sign.c"
#include "../../crypto/sign/fndsa/vrfy.c"
#include "../../crypto/sign/fndsa/fndsa.c"

int main(void) {
	static uint8_t seed[MP_CRYPTO_FNDSA_SEED];
	static uint8_t priv[MP_CRYPTO_FNDSA_PRIV];
	static uint8_t pub[MP_CRYPTO_FNDSA_PK_SIZE];
	static uint8_t sig[MP_CRYPTO_FNDSA_SIG_SIZE];
	static const uint8_t msg[5] = { 'f', 'n', 'd', 's', 'a' };

	ct_set(seed, sizeof(seed), 0x31);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_fndsa_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "fndsa keypair failed\n");
		return(2);
	}
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
	ct_poison(priv + 1, sizeof(priv) - 1);
	if(mp_crypto_fndsa_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_FNDSA_SIG_SIZE) {
		fprintf(stderr, "fndsa sign failed\n");
		return(2);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	return(0);
}
