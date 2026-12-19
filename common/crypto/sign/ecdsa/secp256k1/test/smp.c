/* Host-only. Three cores, two ECDSA workspaces, two Weierstrass workspaces
 * and two bignum workspaces. Each thread reproduces the RFC 6979 secp256k1
 * vector for "sample" and a keypair round-trip. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_ECDSA_SECP256K1_SLOTS
#define MP_CRYPTO_ECDSA_SECP256K1_SLOTS 2
#endif
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_ECDSA_SECP256K1_ACCOUNT
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_VERIFY_SIGNED

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_secp256k1.h>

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
#include "../ecdsa_secp256k1.c"

#ifdef MP_CRYPTO_SCA
#define ROUNDS 1
#else
#define ROUNDS 2
#endif

/* RFC 6979 A.2.5, secp256k1, SHA-256, message "sample". */
static const uint8_t kat_priv[32] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
static const uint8_t kat_sig[64] = {
	0x43, 0x23, 0x10, 0xe3, 0x2c, 0xb8, 0x0e, 0xb6, 0x50, 0x3a, 0x26, 0xce, 0x83, 0xcc, 0x16, 0x5c,
	0x78, 0x3b, 0x87, 0x08, 0x45, 0xfb, 0x8a, 0xad, 0x6d, 0x97, 0x08, 0x89, 0xfc, 0xd7, 0xa6, 0xc8,
	0x53, 0x01, 0x28, 0xb6, 0xb8, 0x1c, 0x54, 0x88, 0x74, 0xa6, 0x30, 0x5d, 0x93, 0xed, 0x07, 0x1c,
	0xa6, 0xe0, 0x50, 0x74, 0xd8, 0x58, 0x63, 0xd4, 0x05, 0x6c, 0xe8, 0x9b, 0x02, 0xbf, 0xab, 0x69,
};
static const uint8_t msg[6] = { 's', 'a', 'm', 'p', 'l', 'e' };

static int failed;
static unsigned _arrived, _epoch;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;

static void bad(const char *msg) {
	fprintf(stderr, "smp cpu %d: %s\n", mp_cpu_id(), msg);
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
	uint8_t priv[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
	uint8_t priv2[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
	uint8_t raw[32], pub[64], sig[64];

	if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_secp256k1_sign(priv, msg, sizeof(msg), sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(0);
	mp_crypto_ecdsa_secp256k1_public(priv, pub);
	if(mp_crypto_ecdsa_secp256k1_verify(pub, msg, sizeof(msg), sig, 64) != YES)
		return(0);
	if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(0);
	if(mp_crypto_ecdsa_secp256k1_sign_to(priv, priv2, msg, sizeof(msg), sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(0);
	return(1);
}

static int roundtrip(int cpu) {
	uint8_t seed[32], priv[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
	uint8_t pub[64], sig[64];
	uint8_t note[4];

	memset(seed, 0, sizeof(seed));
	seed[31] = (uint8_t)(3 + cpu);
	note[0] = 't';
	note[1] = (uint8_t)('0' + cpu);
	note[2] = (uint8_t)cpu;
	note[3] = 0x5a;
	if(mp_crypto_ecdsa_secp256k1_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(0);
	if(mp_crypto_ecdsa_secp256k1_sign(priv, note, sizeof(note), sig) != 64)
		return(0);
	if(mp_crypto_ecdsa_secp256k1_verify(pub, note, sizeof(note), sig, 64) != YES)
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
	if(__atomic_load_n(&_ecdsa_secp256k1_held_now, __ATOMIC_RELAXED) != 0)
		bad("slot leaked");
	held = __atomic_load_n(&_ecdsa_secp256k1_held_max, __ATOMIC_RELAXED);
	if(held < 2 || held > MP_CRYPTO_ECDSA_SECP256K1_SLOTS)
		bad("holders");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("weierstrass holders");
	return(failed ? 1 : 0);
}
