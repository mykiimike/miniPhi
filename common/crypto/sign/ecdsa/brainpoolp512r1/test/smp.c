/* Host-only. Three cores, two ECDSA workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the Botan RFC 6979
 * brainpoolP512r1 vector for "sample" and a keypair round-trip.
 * Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SLOTS
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_DETERMINISTIC 1

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_brainpoolp512r1.h>

static inline void mp_interrupt_enable(void) { }

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../../hash/sha512/sha512.c"
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp512r1.c"

#define ROUNDS 1

static const uint8_t kat_priv[64] = {
	0x25, 0x90, 0x0c, 0xa9, 0xde, 0x51, 0x61, 0x47, 0xbb, 0x6b, 0x2c, 0x8f, 0x73, 0x8d, 0x24, 0x56,
	0x1b, 0x4e, 0xcd, 0xfc, 0x4d, 0xc6, 0x1c, 0x7d, 0xb0, 0x7e, 0x19, 0xc2, 0x0e, 0x42, 0xc2, 0x37,
	0x19, 0x9d, 0x97, 0xf1, 0x58, 0xb6, 0x08, 0x42, 0xa9, 0x69, 0x05, 0xa6, 0x89, 0x28, 0x93, 0x80,
	0xce, 0x56, 0xfc, 0xbd, 0x3a, 0x58, 0xc3, 0x66, 0xe3, 0x5e, 0x50, 0x93, 0x3e, 0x7d, 0xec, 0x45
};
static const uint8_t kat_pub[128] = {
	0x60, 0x05, 0xb4, 0x0f, 0x1a, 0x92, 0x25, 0x36, 0x73, 0xbc, 0x92, 0x23, 0x6b, 0x74, 0x24, 0x76,
	0xe8, 0xd5, 0x86, 0xad, 0x64, 0xf0, 0xbe, 0xe7, 0xcb, 0xab, 0x67, 0xf2, 0x1a, 0xe3, 0x50, 0x80,
	0x79, 0x95, 0xdd, 0x08, 0xa2, 0xea, 0xad, 0xa5, 0xb8, 0x64, 0xdb, 0xaa, 0x37, 0x92, 0x83, 0x08,
	0xc1, 0x95, 0x41, 0xbf, 0xd5, 0xa0, 0x14, 0x7a, 0x52, 0xc4, 0xb7, 0x5d, 0x9e, 0x70, 0xf3, 0xd7,
	0x95, 0x16, 0xec, 0x59, 0x81, 0x7b, 0x02, 0xcb, 0x9b, 0x58, 0x34, 0x28, 0x45, 0x85, 0xc8, 0x6b,
	0xb5, 0x30, 0x5d, 0x42, 0xfc, 0xcd, 0xcd, 0x95, 0xa5, 0xd2, 0x66, 0x64, 0x4f, 0xe4, 0x11, 0x97,
	0x04, 0x72, 0x64, 0xa0, 0x3b, 0xbf, 0x75, 0x79, 0xf1, 0xb0, 0x3e, 0xe7, 0x28, 0x95, 0x68, 0xa8,
	0x96, 0x26, 0xc8, 0xab, 0xc9, 0x48, 0xda, 0xb8, 0x39, 0x58, 0x4c, 0x97, 0x33, 0xc9, 0x91, 0xaa
};
static const uint8_t kat_sig[128] = {
	0x5e, 0xbf, 0x8a, 0xcf, 0x5d, 0xd1, 0xf9, 0x78, 0xc5, 0x1d, 0x27, 0xbe, 0x83, 0x7b, 0x20, 0x9d,
	0xa5, 0xf2, 0xb5, 0xe4, 0x76, 0xa4, 0xfd, 0x20, 0x2d, 0x69, 0xf7, 0x49, 0x58, 0x51, 0x04, 0x6f,
	0x61, 0xd2, 0xb0, 0xd7, 0x29, 0xa1, 0x96, 0x94, 0x73, 0xf3, 0x32, 0xa9, 0x6b, 0x89, 0x4b, 0x30,
	0xe0, 0x8b, 0x32, 0xb9, 0x43, 0x8b, 0x85, 0xa3, 0xef, 0x3f, 0x4f, 0x81, 0x76, 0xb3, 0xfb, 0xc6,
	0x93, 0x7e, 0xe7, 0x1b, 0x18, 0x48, 0x82, 0x44, 0x99, 0x0a, 0x98, 0x45, 0x72, 0x4f, 0x52, 0x65,
	0xf0, 0xb1, 0xd7, 0x57, 0xe5, 0xc1, 0x34, 0xee, 0x92, 0x64, 0x5a, 0xde, 0xa0, 0xab, 0xc5, 0xd5,
	0xbf, 0x6c, 0xc9, 0xb5, 0x88, 0x0b, 0xc9, 0x2e, 0xb9, 0x14, 0x76, 0xa1, 0x0f, 0x68, 0x6a, 0xb6,
	0x39, 0x8f, 0x67, 0xcb, 0x49, 0x0e, 0xe4, 0xce, 0xc7, 0xb1, 0x90, 0xb5, 0x1a, 0x71, 0x88, 0x01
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
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV];
	uint8_t raw[64], pub[128], sig[128];

	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp512r1_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 128) != 0)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, msg, sizeof(msg), sig) != 128 || memcmp(sig, kat_sig, 128) != 0)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, msg, sizeof(msg), sig, 128) != YES)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 64) != 0)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[64], priv[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV];
	uint8_t pub[128], sig[128];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[63] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, note, sizeof(note), sig) != 128)
		return(0);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, note, sizeof(note), sig, 128) != YES)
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
	if(held < 2 || held > MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
