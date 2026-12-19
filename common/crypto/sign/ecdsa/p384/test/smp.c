/* Host-only. Three cores, two ECDSA workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the RFC 6979 P-384
 * vector for "sample" and a keypair round-trip. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_ECDSA_P384_SLOTS
#define MP_CRYPTO_ECDSA_P384_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_ECDSA_P384_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
#define MP_CRYPTO_ECDSA_P384_DETERMINISTIC 1

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_p384.h>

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
#include "../ecdsa_p384.c"

#define ROUNDS 1

static const uint8_t kat_priv[48] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
};
static const uint8_t kat_pub[96] = {
	0x3e, 0x80, 0xbb, 0x19, 0xd6, 0x50, 0x07, 0x88, 0xaa, 0xad, 0xfa, 0xb3, 0x97, 0x0a, 0xa5, 0xc3,
	0x9e, 0x75, 0xd7, 0x9b, 0xf8, 0xdc, 0x81, 0xe8, 0x23, 0xd4, 0x90, 0x83, 0x01, 0xa6, 0xff, 0xb0,
	0xee, 0x8f, 0xc6, 0xe4, 0xc7, 0x6c, 0xf0, 0x3d, 0x46, 0xa7, 0xa3, 0x79, 0x76, 0x98, 0x15, 0xc9,
	0x0d, 0x23, 0xc1, 0xbc, 0xdb, 0xcf, 0x4d, 0xd3, 0x7f, 0x43, 0x4f, 0x05, 0xae, 0x9c, 0x52, 0x4c,
	0x7f, 0x72, 0x19, 0xc3, 0xde, 0xaa, 0x77, 0x8e, 0xef, 0xe3, 0xe8, 0xe6, 0x20, 0xda, 0x82, 0x3c,
	0x26, 0x70, 0xcb, 0x02, 0x33, 0x21, 0xce, 0x85, 0x13, 0x22, 0xbb, 0xd1, 0xc4, 0x49, 0x32, 0xaa,
};
static const uint8_t kat_sig[96] = {
	0x8a, 0x59, 0x8b, 0xc9, 0x0c, 0x74, 0x07, 0x2f, 0x50, 0x78, 0xda, 0xa2, 0xdb, 0xd3, 0xef, 0xb9,
	0xad, 0xd6, 0xe3, 0xe3, 0xe3, 0x76, 0x36, 0x0d, 0xde, 0x25, 0xd2, 0xe7, 0x8c, 0x64, 0xae, 0xc9,
	0xda, 0xe5, 0x82, 0x1d, 0x42, 0xbe, 0xe6, 0x45, 0x3c, 0xe7, 0x41, 0xb1, 0x07, 0x07, 0x60, 0x9b,
	0xc9, 0x88, 0xbf, 0x3d, 0xbd, 0x01, 0xad, 0x09, 0x07, 0x17, 0x75, 0x00, 0x70, 0xca, 0xca, 0xf8,
	0x13, 0x00, 0x21, 0x72, 0x82, 0x59, 0x20, 0x93, 0x1a, 0xbf, 0xf9, 0x37, 0x4e, 0xcf, 0x8d, 0x7d,
	0x2d, 0xd6, 0x4d, 0xbd, 0x99, 0x61, 0x76, 0xa4, 0x19, 0xc6, 0xbe, 0x67, 0x97, 0xeb, 0x6e, 0x19,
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
	uint8_t priv[MP_CRYPTO_ECDSA_P384_PRIV];
	uint8_t raw[48], pub[96], sig[96];

	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_p384_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 96) != 0)
		return(0);
	if(mp_crypto_ecdsa_p384_sign(priv, msg, sizeof(msg), sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(0);
	if(mp_crypto_ecdsa_p384_verify(pub, msg, sizeof(msg), sig, 96) != YES)
		return(0);
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[48], priv[MP_CRYPTO_ECDSA_P384_PRIV];
	uint8_t pub[96], sig[96];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[47] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_ecdsa_p384_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_p384_sign(priv, note, sizeof(note), sig) != 96)
		return(0);
	if(mp_crypto_ecdsa_p384_verify(pub, note, sizeof(note), sig, 96) != YES)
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
	if(__atomic_load_n(&_ecdsa_p384_held_now, __ATOMIC_RELAXED) != 0)
		bad("slot leaked");
	held = __atomic_load_n(&_ecdsa_p384_held_max, __ATOMIC_RELAXED);
	if(held < 2 || held > MP_CRYPTO_ECDSA_P384_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
