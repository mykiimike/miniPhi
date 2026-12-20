/* cttaint-sca */
/* LMS sign. Keygen runs on a clean seed. The 32-byte seed is poisoned.
 * I and q stay public. C, each revealed LM-OTS value and each
 * authentication-path node are published with mp_ct_public_mem as they
 * are written. The signature buffer is unpoisoned again after sign returns.
 * MP_CRYPTO_SCA_HASHSIG stays 0 here. The vector test covers the masked chains.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_LMS
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/lms.h>
#include "harness.h"

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../crypto/hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../crypto/lock/lock.c"
#include "../../crypto/sign/lms/lms.c"

static mp_ret_t _persist(const mp_crypto_lms_priv_t *priv, void *user) {
	(void)priv;
	(void)user;
	return(TRUE);
}

int main(void) {
	static mp_crypto_lms_priv_t sk;
	static uint8_t seed[32];
	static uint8_t pub[MP_CRYPTO_LMS_PUB];
	static uint8_t sig[MP_CRYPTO_LMS_SIG];
	static const uint8_t msg[7] = { 'm', 'i', 'n', 'i', 'P', 'h', 'i' };

	ct_set(seed, sizeof(seed), 0x11);
	ct_set((uint8_t *)&sk, sizeof(sk), 0);
	ct_set(pub, sizeof(pub), 0);
	ct_set(sig, sizeof(sig), 0);
	if(mp_crypto_lms_keypair(seed, sizeof(seed), &sk, pub) != TRUE) {
		fprintf(stderr, "lms keypair failed\n");
		return(2);
	}
	sk.persist = _persist;
	sk.user = NULL;
	ct_poison(sk.seed, sizeof(sk.seed));
	if(mp_crypto_lms_sign(&sk, msg, sizeof(msg), sig) != MP_CRYPTO_LMS_SIG) {
		fprintf(stderr, "lms sign failed\n");
		return(3);
	}
	ct_public(sig, sizeof(sig));
	ct_use(sig, sizeof(sig));
	return(0);
}
