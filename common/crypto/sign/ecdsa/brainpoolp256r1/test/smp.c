/* Host-only. Three cores, two ECDSA workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the Botan RFC 6979
 * brainpoolP256r1 vector for "sample" and a keypair round-trip.
 * Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SLOTS
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_DETERMINISTIC 1

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_brainpoolp256r1.h>

static inline void mp_interrupt_enable(void) { }

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../../ct/ct.c"
#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../../../hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp256r1.c"

#define ROUNDS 1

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
static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };

static int failed;
static unsigned _arrived, _epoch;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;

static void bad(const char *what) {
	fprintf(stderr, "smp cpu %d: %s\n", mp_cpu_id(), what);
	__atomic_store_n(&failed, 1, __ATOMIC_RELAXED);
}

static void meet(void) {
	unsigned epoch = __atomic_load_n(&_epoch, __ATOMIC_ACQUIRE);

	if(__atomic_add_fetch(&_arrived, 1u, __ATOMIC_SEQ_CST) == 3u) {
		__atomic_store_n(&_arrived, 0u, __ATOMIC_RELAXED);
		__atomic_store_n(&_epoch, epoch + 1u, __ATOMIC_RELEASE);
	} else {
		while(__atomic_load_n(&_epoch, __ATOMIC_ACQUIRE) == epoch)
			;
	}
}

static int kat_once(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV];
	uint8_t raw[32], pub[64], sig[64];

	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp256r1_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 64) != 0)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, msg, sizeof(msg), sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, msg, sizeof(msg), sig, 64) != YES)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[32], priv[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV];
	uint8_t pub[64], sig[64];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[31] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, note, sizeof(note), sig) != 64)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, note, sizeof(note), sig, 64) != YES)
		return(0);
	return(1);
}

static void *work(void *arg) {
	int cpu = mp_cpu_id();
	int round;

	(void)arg;
	for(round = 0; round < ROUNDS; round++) {
		meet();
		if(!kat_once())
			bad("kat");
	}
	meet();
	if(!roundtrip(cpu))
		bad("roundtrip");
	return(NULL);
}

int main(void) {
	unsigned held;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	smp_watchdog(300);
	if(smp_run(3, work, NULL) != 0)
		return(1);
	if(__atomic_load_n(&_bp_held_now, __ATOMIC_RELAXED) != 0)
		bad("slot leaked");
	held = __atomic_load_n(&_bp_held_max, __ATOMIC_RELAXED);
	if(held < 2 || held > MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
