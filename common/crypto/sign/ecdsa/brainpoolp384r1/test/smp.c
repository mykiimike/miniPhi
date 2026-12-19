/* Host-only. Three cores, two ECDSA workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the Botan RFC 6979
 * brainpoolP384r1 vector for "sample" and a keypair round-trip.
 * Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SLOTS
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_DETERMINISTIC 1

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_brainpoolp384r1.h>

static inline void mp_interrupt_enable(void) { }

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../../hash/sha512/sha512.c"
#include "../../../../hash/sha384/sha384.c"
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp384r1.c"

#define ROUNDS 1

static const uint8_t kat_priv[48] = {
	0x6b, 0x9d, 0x3d, 0xad, 0x2e, 0x1b, 0x8c, 0x1c, 0x05, 0xb1, 0x98, 0x75, 0xb6, 0x65, 0x9f, 0x4d,
	0xe2, 0x3c, 0x3b, 0x66, 0x7b, 0xf2, 0x97, 0xba, 0x9a, 0xa4, 0x77, 0x40, 0x78, 0x71, 0x37, 0xd8,
	0x96, 0xd5, 0x72, 0x4e, 0x4c, 0x70, 0xa8, 0x25, 0xf8, 0x72, 0xc9, 0xea, 0x60, 0xd2, 0xed, 0xf5
};
static const uint8_t kat_pub[96] = {
	0x1b, 0xaa, 0xec, 0x5f, 0x74, 0x84, 0x6e, 0x06, 0x5d, 0xd9, 0xfa, 0x99, 0x78, 0x46, 0x2f, 0x28,
	0x9c, 0x79, 0xae, 0x9d, 0x86, 0xfe, 0x0d, 0x9a, 0xda, 0xed, 0x44, 0x7e, 0x1e, 0x6d, 0xc9, 0xf5,
	0xb7, 0x16, 0x22, 0xa2, 0xac, 0x83, 0x60, 0x7b, 0xeb, 0xde, 0x86, 0xda, 0xb0, 0x7e, 0x39, 0x03,
	0x25, 0x0d, 0x27, 0x8b, 0x9c, 0xc8, 0x15, 0x15, 0x3c, 0x28, 0xad, 0x6c, 0x15, 0x5e, 0xca, 0x5d,
	0xb4, 0x2d, 0x61, 0x20, 0x33, 0x96, 0xa2, 0x85, 0x2f, 0x9f, 0xc6, 0x06, 0x2e, 0xe7, 0xac, 0x21,
	0x2b, 0x65, 0xa2, 0xc9, 0xaf, 0x6b, 0x19, 0x25, 0x5f, 0x80, 0xe2, 0xa0, 0xb3, 0x19, 0xd9, 0x03
};
static const uint8_t kat_sig[96] = {
	0x30, 0x71, 0x46, 0x65, 0x5f, 0x40, 0x7e, 0x66, 0x05, 0x7d, 0xfa, 0x6c, 0x89, 0xc4, 0x23, 0xe2,
	0x0f, 0x04, 0xcb, 0xbc, 0xe9, 0xf5, 0x3b, 0xb6, 0xd6, 0x40, 0x9e, 0xfb, 0x66, 0x92, 0x76, 0x61,
	0x64, 0xae, 0x06, 0x0c, 0x07, 0x13, 0x33, 0xa3, 0xa4, 0x3b, 0xc1, 0xa2, 0x97, 0x53, 0x24, 0xea,
	0x6f, 0xb4, 0x3a, 0x1c, 0xb6, 0x65, 0x05, 0xd5, 0xe8, 0x82, 0xcc, 0x20, 0x49, 0xe3, 0xf8, 0x34,
	0x08, 0xdc, 0xe5, 0x37, 0x3c, 0xb8, 0x0c, 0x8d, 0x1d, 0xaa, 0x68, 0x61, 0x53, 0x91, 0x9c, 0x86,
	0x2a, 0xe1, 0xbf, 0x19, 0xc4, 0x64, 0xc1, 0xf9, 0x49, 0xb6, 0x78, 0x37, 0x08, 0xa1, 0x1b, 0xe3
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
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV];
	uint8_t raw[48], pub[96], sig[96];

	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp384r1_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 96) != 0)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, msg, sizeof(msg), sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, msg, sizeof(msg), sig, 96) != YES)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[48], priv[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV];
	uint8_t pub[96], sig[96];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[47] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, note, sizeof(note), sig) != 96)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, note, sizeof(note), sig, 96) != YES)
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
	if(held < 2 || held > MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
