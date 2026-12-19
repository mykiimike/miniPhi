/* miniPhi - RTOS, GPL-3.0-or-later */
/* Host-only. Three cores, two ECDSA workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the RFC 6979 P-521
 * vector for "sample" and a keypair round-trip. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_ECDSA_P521_SLOTS
#define MP_CRYPTO_ECDSA_P521_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_ECDSA_P521_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521
#define MP_CRYPTO_ECDSA_P521_DETERMINISTIC 1

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_p521.h>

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
#include "../ecdsa_p521.c"

#define ROUNDS 1

static const uint8_t kat_priv[66] = {
	0x00, 0x00, 0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c,
	0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93, 0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8,
	0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21, 0xc9, 0xaf,
	0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1,
	0xd6, 0x93, 0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a,
	0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
static const uint8_t kat_pub[132] = {
	0x00, 0x69, 0x2c, 0x84, 0x72, 0xba, 0xbf, 0x26, 0x1e, 0x3f, 0xd1, 0x1a,
	0xe6, 0x8c, 0x8b, 0x28, 0x6b, 0x88, 0xf8, 0x23, 0x85, 0x5d, 0xff, 0xe0,
	0xd6, 0x4c, 0x7a, 0x3a, 0x52, 0x82, 0x3d, 0x7e, 0x92, 0xe8, 0x1c, 0x76,
	0xcd, 0x02, 0xbb, 0xea, 0x5d, 0x9b, 0x69, 0x56, 0xb5, 0x9d, 0x32, 0x9d,
	0x72, 0xad, 0xa4, 0x2d, 0x2d, 0xda, 0x5f, 0x59, 0x57, 0x3e, 0xf3, 0x6a,
	0x62, 0xc7, 0x76, 0x0c, 0xee, 0x16, 0x00, 0x5f, 0x2a, 0x19, 0x0c, 0xb4,
	0x5a, 0x5e, 0x89, 0x9a, 0x55, 0x92, 0x59, 0xe3, 0x94, 0x47, 0xb2, 0xc8,
	0xab, 0xf3, 0x93, 0x85, 0xcc, 0x92, 0x23, 0xe0, 0xeb, 0x17, 0x3a, 0xc2,
	0x9d, 0x39, 0x86, 0x4f, 0xbd, 0xed, 0x60, 0x91, 0x97, 0x3c, 0xc1, 0x20,
	0x21, 0x6e, 0xfa, 0x4f, 0x2d, 0xba, 0xe6, 0x3a, 0xcc, 0x3e, 0x02, 0xd7,
	0x08, 0x59, 0x8a, 0x93, 0xe4, 0x64, 0xe3, 0xec, 0x4f, 0x1d, 0x89, 0x27,
};
static const uint8_t kat_sig[132] = {
	0x01, 0x93, 0xf9, 0x51, 0x87, 0x6f, 0x6d, 0x8f, 0x41, 0x85, 0xd8, 0x7d,
	0x5b, 0x73, 0xab, 0x46, 0x15, 0x9e, 0x4f, 0x16, 0x71, 0xde, 0xd0, 0x67,
	0x18, 0x42, 0x8a, 0xcf, 0x67, 0x0a, 0x73, 0xaf, 0xa7, 0x86, 0x53, 0xd0,
	0xbe, 0x1d, 0x89, 0x36, 0x27, 0x3d, 0xd7, 0xbe, 0x1e, 0x2b, 0x38, 0x17,
	0xe9, 0x6a, 0x3d, 0x09, 0x07, 0x95, 0xfe, 0x95, 0x9b, 0xb1, 0xc4, 0xec,
	0xa5, 0x2d, 0x4d, 0x84, 0xc0, 0xda, 0x00, 0xd5, 0xfa, 0x74, 0xae, 0xc9,
	0xa1, 0xe8, 0xdc, 0xb1, 0x5d, 0xe9, 0x42, 0x31, 0x47, 0x64, 0xc8, 0x0e,
	0x71, 0x3b, 0x8d, 0x87, 0x51, 0x05, 0xdc, 0x09, 0xd1, 0x67, 0xa3, 0xbd,
	0xaf, 0xaa, 0x20, 0x73, 0x5c, 0x2f, 0x2d, 0xc5, 0xb0, 0xda, 0x74, 0xb8,
	0xc6, 0x84, 0x1a, 0x54, 0xee, 0x2c, 0x05, 0xce, 0xd2, 0x29, 0x81, 0xc8,
	0x45, 0xac, 0x71, 0x70, 0x0f, 0xec, 0x6f, 0x56, 0x81, 0xc9, 0x3d, 0x15,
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
	uint8_t priv[MP_CRYPTO_ECDSA_P521_PRIV];
	uint8_t raw[66], pub[132], sig[132];

	if(mp_crypto_ecdsa_p521_priv_import(kat_priv, priv) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_p521_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 132) != 0)
		return(0);
	if(mp_crypto_ecdsa_p521_sign(priv, msg, sizeof(msg), sig) != 132 || memcmp(sig, kat_sig, 132) != 0)
		return(0);
	if(mp_crypto_ecdsa_p521_verify(pub, msg, sizeof(msg), sig, 132) != YES)
		return(0);
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[66], priv[MP_CRYPTO_ECDSA_P521_PRIV];
	uint8_t pub[132], sig[132];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[65] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_ecdsa_p521_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_p521_sign(priv, note, sizeof(note), sig) != 132)
		return(0);
	if(mp_crypto_ecdsa_p521_verify(pub, note, sizeof(note), sig, 132) != YES)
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
	/* P-521's 560-step ladders overshoot the P-384 budget once ASan is on. */
	smp_watchdog(900);
	if(smp_run(3, work, NULL) != 0)
		return(1);
	if(__atomic_load_n(&_ecdsa_p521_held_now, __ATOMIC_RELAXED) != 0)
		bad("slot leaked");
	held = __atomic_load_n(&_ecdsa_p521_held_max, __ATOMIC_RELAXED);
	if(held < 2 || held > MP_CRYPTO_ECDSA_P521_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
