/* Host-only. Three cores, two SM2 workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the known "sample"
 * signature with a fixed nonce, and a keypair round-trip. Not linked
 * into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_SM2_SLOTS
#define MP_CRYPTO_SM2_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_SM2_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_SM2
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sm3.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/sm2.h>

static inline void mp_interrupt_enable(void) { }

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../ct/ct.c"
#include "../../../hash/sm3/sm3.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../../../ecc/weierstrass/weierstrass.c"
#include "../sm2.c"

#ifdef MP_CRYPTO_SCA
#define ROUNDS 1
#else
#define ROUNDS 2
#endif

static const uint8_t kat_d[32] = {
	0xd0, 0x91, 0x56, 0x73, 0x30, 0x17, 0xbd, 0xad, 0x80, 0x9f, 0xd9, 0xbb, 0xd8, 0xc6, 0x93, 0xf6,
	0x02, 0x30, 0x59, 0x31, 0x69, 0xb6, 0xf9, 0x4a, 0xaf, 0x1c, 0x8e, 0xe1, 0x38, 0xcc, 0x99, 0xb5,
};
static const uint8_t kat_pub[64] = {
	0x39, 0x3a, 0x2a, 0xd9, 0xe2, 0x7e, 0x43, 0xac, 0xaa, 0xab, 0x85, 0xa1, 0x9d, 0x3b, 0x85, 0x59,
	0x1e, 0x14, 0x40, 0x61, 0x57, 0x17, 0x5a, 0xdd, 0xd3, 0x7b, 0xf7, 0x7f, 0xf0, 0xca, 0xf9, 0xed,
	0x37, 0xfc, 0xf3, 0xa8, 0xb4, 0xf5, 0x5c, 0x03, 0x85, 0x23, 0x26, 0x1f, 0xca, 0x66, 0x36, 0xaf,
	0xe6, 0xa7, 0xaf, 0xa2, 0xa1, 0x48, 0x2a, 0x60, 0x6f, 0x5c, 0xb3, 0xa1, 0x8b, 0x2e, 0x2a, 0x1e,
};
static const uint8_t kat_k[32] = {
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
};
static const uint8_t kat_sig[64] = {
	0x1a, 0xdb, 0xb3, 0x8f, 0x09, 0xc2, 0xf8, 0x76, 0x33, 0x1f, 0xd2, 0x37, 0xd5, 0xb9, 0x34, 0xdf,
	0x83, 0x97, 0xe6, 0x32, 0xa5, 0xd8, 0xfb, 0x48, 0x73, 0xc7, 0x1b, 0x67, 0x44, 0x6d, 0x3d, 0x58,
	0xdb, 0x89, 0xd5, 0x70, 0xae, 0x8f, 0x85, 0xb9, 0x46, 0xe3, 0xff, 0x65, 0x53, 0x56, 0xb1, 0x95,
	0x6d, 0x37, 0x87, 0x6b, 0x1d, 0x3c, 0x3d, 0x7c, 0xc2, 0x80, 0xfe, 0x76, 0xf8, 0x46, 0xaa, 0x36,
};
static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };

static int failed;
static unsigned _arrived, _epoch;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;

static void bad(const char *why) {
	fprintf(stderr, "smp cpu %d: %s\n", mp_cpu_id(), why);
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
	uint8_t priv[MP_CRYPTO_SM2_PRIV];
	uint8_t pub[64], sig[64];

	if(mp_crypto_sm2_keypair(kat_d, sizeof(kat_d), priv, pub) != TRUE)
		return(0);
	if(memcmp(pub, kat_pub, 64) != 0)
		return(0);
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, msg, sizeof(msg), kat_k, sizeof(kat_k), sig) != 64)
		return(0);
	if(memcmp(sig, kat_sig, 64) != 0)
		return(0);
	if(mp_crypto_sm2_verify(pub, msg, sizeof(msg), sig, 64) != YES)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[32], priv[MP_CRYPTO_SM2_PRIV];
	uint8_t pub[64], sig[64];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[31] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_sm2_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, note, sizeof(note), kat_k, sizeof(kat_k), sig) != 64)
		return(0);
	if(mp_crypto_sm2_verify(pub, note, sizeof(note), sig, 64) != YES)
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
	smp_watchdog(180);
	if(smp_run(3, work, NULL) != 0)
		return(1);
	if(__atomic_load_n(&_sm2_held_now, __ATOMIC_RELAXED) != 0)
		bad("slot leaked");
	held = __atomic_load_n(&_sm2_held_max, __ATOMIC_RELAXED);
	if(held < 2 || held > MP_CRYPTO_SM2_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
