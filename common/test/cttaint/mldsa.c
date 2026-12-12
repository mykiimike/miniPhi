/* cttaint-sca */
/* ML-DSA-44. Without MP_CRYPTO_SCA, keygen runs on a clean seed, then K
 * and the packed s1, s2, t0 are poisoned. rho (bytes 0..32) and tr
 * (bytes 64..128) stay public.
 * With MP_CRYPTO_SCA the seed is poisoned through key generation. rho and
 * tr in the masked key stay public; the K shares and the polynomial shares
 * are poisoned again before signing so the sign path is checked even if
 * key generation declassified them. rnd is 32 zero bytes. The signature
 * and the public key are published only after the call returns.
 * Export recombines the shares: that opening is mp_ct_public_mem inside
 * the export, before the FIPS packer branches.
 *
 * FIPS 204 rejection is documented public in mldsa.c ("The rejection
 * decision is public"): the signer branches on zbad|r0bad and on the
 * combined ||c t0|| / hint-weight bit. Those bits are the published
 * accept/reject of an iteration. Hint bits are opened only after accept.
 * They are internal to _mldsa_sign_locked, so this harness cannot unpoison
 * them. A report on that branch is that public decision, not a secret index.
 * The eta sampler opens only its accept bit, the same way.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MLDSA
#define MP_CRYPTO_MLDSA_LEVEL 2
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/mldsa.h>
#include "harness.h"

#include "../../crypto/hash/shake/shake.c"
#include "../../crypto/lock/lock.c"
#include "../../crypto/sign/mldsa/mldsa.c"

int main(void) {
	static uint8_t seed[32];
	static uint8_t rnd[32];
	static uint8_t priv[MP_CRYPTO_MLDSA_PRIV];
	static uint8_t pub[MP_CRYPTO_MLDSA_PK_SIZE];
	static uint8_t sig[MP_CRYPTO_MLDSA_SIG_SIZE];
	static const uint8_t msg[4] = { 'm', 'l', 'd', 's' };

	ct_set(seed, sizeof(seed), 0x31);
	ct_set(rnd, sizeof(rnd), 0);
	ct_set(priv, sizeof(priv), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
#ifdef MP_CRYPTO_SCA
	ct_poison(seed, sizeof(seed));
#endif
	if(mp_crypto_mldsa_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fprintf(stderr, "mldsa keypair failed\n");
		return(2);
	}
	ct_public(pub, sizeof(pub));
	ct_use(pub, sizeof(pub));
#ifdef MP_CRYPTO_SCA
	{
		static uint8_t alt[MP_CRYPTO_MLDSA_PRIV];
		static uint8_t fips[MP_CRYPTO_MLDSA_SK_SIZE];

		ct_set(alt, sizeof(alt), 0);
		ct_set(fips, sizeof(fips), 0);
		ct_poison(priv + 32, 64);
		ct_poison(priv + 160, sizeof(priv) - 160);
		mp_crypto_mldsa_sign_rnd(priv, msg, sizeof(msg), rnd, sig);
		ct_public(sig, sizeof(sig));
		ct_use(sig, sizeof(sig));
		ct_set(sig, sizeof(sig), 0);
		mp_crypto_mldsa_sign_to(priv, alt, msg, sizeof(msg), sig);
		ct_public(sig, sizeof(sig));
		ct_use(sig, sizeof(sig));
		if(mp_crypto_mldsa_priv_export(priv, MP_CRYPTO_MLDSA_PRIV, fips, sizeof(fips)) != TRUE) {
			fprintf(stderr, "mldsa export failed\n");
			return(2);
		}
		ct_poison(fips + 32, 32);
		ct_poison(fips + 128, sizeof(fips) - 128);
		ct_set(alt, sizeof(alt), 0);
		if(mp_crypto_mldsa_priv_import(fips, sizeof(fips), alt, sizeof(alt)) != TRUE) {
			fprintf(stderr, "mldsa import failed\n");
			return(2);
		}
		ct_poison(alt + 32, 64);
		ct_poison(alt + 160, sizeof(alt) - 160);
		ct_set(sig, sizeof(sig), 0);
		mp_crypto_mldsa_sign_rnd(alt, msg, sizeof(msg), rnd, sig);
		ct_public(sig, sizeof(sig));
		ct_use(sig, sizeof(sig));
	}
#else
	ct_poison(priv + 32, 32);
	ct_poison(priv + 128, sizeof(priv) - 128);
	mp_crypto_mldsa_sign_rnd(priv, msg, sizeof(msg), rnd, sig);
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
#endif
	return(0);
}
