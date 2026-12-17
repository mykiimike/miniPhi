/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host-only. Three pthreads, two Ed25519 workspaces and two bignum
 * workspaces. Each thread reproduces the RFC 8032 empty-message vector
 * and round-trips a random key. Nobody is refused. Not firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define MP_CRYPTO_ED25519_SLOTS 2
#define MP_CRYPTO_BN_SLOTS 2
#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_ED25519
#define SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519
#define MP_CRYPTO_ED25519_VERIFY_SIGNED

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/sha512.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ed25519.h>
#include <crypto/smp.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../../ct/ct.c"
#define _sha512_k _phi_sha512_k
#define _sha512_iv _phi_sha512_iv
#include "../../../../hash/sha512/sha512.c"
#undef _sha512_k
#undef _sha512_iv
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/edwards/ed25519/ed25519.c"
#include "../ed25519.c"

#define THREADS 3
#ifdef MP_CRYPTO_SCA
#define ROUNDS 8
#else
#define ROUNDS 16
#endif

/* RFC 8032 section 7.1, empty message. */
static const uint8_t kat_sk[32] = {
	0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
	0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60,
};
static const uint8_t kat_pk[32] = {
	0xd7, 0x5a, 0x98, 0x01, 0x82, 0xb1, 0x0a, 0xb7, 0xd5, 0x4b, 0xfe, 0xd3, 0xc9, 0x64, 0x07, 0x3a,
	0x0e, 0xe1, 0x72, 0xf3, 0xda, 0xa6, 0x23, 0x25, 0xaf, 0x02, 0x1a, 0x68, 0xf7, 0x07, 0x51, 0x1a,
};
static const uint8_t kat_sig[64] = {
	0xe5, 0x56, 0x43, 0x00, 0xc3, 0x60, 0xac, 0x72, 0x90, 0x86, 0xe2, 0xcc, 0x80, 0x6e, 0x82, 0x8a,
	0x84, 0x87, 0x7f, 0x1e, 0xb8, 0xe5, 0xd9, 0x74, 0xd8, 0x73, 0xe0, 0x65, 0x22, 0x49, 0x01, 0x55,
	0x5f, 0xb8, 0x82, 0x15, 0x90, 0xa3, 0x3b, 0xac, 0xc6, 0x1e, 0x39, 0x70, 0x1c, 0xf9, 0xb4, 0x6b,
	0xd2, 0x5b, 0xf5, 0xf0, 0x59, 0x5b, 0xbe, 0x24, 0x65, 0x51, 0x41, 0x43, 0x8e, 0x7a, 0x10, 0x0b,
};

static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static unsigned failed;
#ifndef __SANITIZE_THREAD__
static unsigned peak;
#endif

struct _job {
	int id;
	uint32_t state;
};

static void fail(const char *msg) {
	if(__atomic_add_fetch(&failed, 1, __ATOMIC_RELAXED) <= 8)
		fprintf(stderr, "ed25519 smp: %s\n", msg);
}

/* Owners are stored atomically. Depth is not, so this count is the
 * non-TSAN view of simultaneous holders. */
static void sample(void) {
#ifndef __SANITIZE_THREAD__
	unsigned i, n, m;

	n = 0;
	for(i = 0; i < MP_CRYPTO_ED25519_SLOTS; i++) {
		if(__atomic_load_n(&_ed25519_pool_slots[i].owner, __ATOMIC_RELAXED) != NULL)
			n++;
	}
	if(n > MP_CRYPTO_ED25519_SLOTS)
		fail("holders");
	m = __atomic_load_n(&peak, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&peak, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
#else
	(void)0;
#endif
}

static uint32_t mix(uint32_t *st) {
	uint32_t x = *st;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*st = x;
	return(x);
}

static void fill_seed(uint32_t *st, uint8_t seed[32]) {
	unsigned i;

	for(i = 0; i < 32; i++)
		seed[i] = (uint8_t)mix(st);
}

static int same(const uint8_t *a, const uint8_t *b, unsigned n) {
	return(memcmp(a, b, n) == 0);
}

static void kat_round(void) {
	uint8_t priv[MP_CRYPTO_ED25519_PRIV];
	uint8_t pub[MP_CRYPTO_ED25519_PUB];
	uint8_t again[MP_CRYPTO_ED25519_PUB];
	uint8_t sig[MP_CRYPTO_ED25519_SIG];
	uint8_t sig2[MP_CRYPTO_ED25519_SIG];

	sample();
	if(mp_crypto_ed25519_keypair(kat_sk, sizeof(kat_sk), priv, pub) != TRUE) {
		fail("kat keypair");
		return;
	}
	if(!same(pub, kat_pk, sizeof(kat_pk)))
		fail("kat pk");
	mp_crypto_ed25519_public(priv, again);
	if(!same(again, kat_pk, sizeof(kat_pk)))
		fail("kat public");
	if(mp_crypto_ed25519_verify(kat_pk, "", 0, kat_sig, sizeof(kat_sig)) != YES)
		fail("kat vector");
	if(mp_crypto_ed25519_sign(priv, "", 0, sig) != sizeof(sig)) {
		fail("kat sign");
		return;
	}
	if(mp_crypto_ed25519_verify(kat_pk, "", 0, sig, sizeof(sig)) != YES)
		fail("kat signed");
	if(mp_crypto_ed25519_sign(priv, "", 0, sig2) != sizeof(sig2)) {
		fail("kat sign 2");
		return;
	}
#ifdef MP_CRYPTO_SCA
	if(same(sig, sig2, sizeof(sig)))
		fail("kat sca repeat");
#else
	if(!same(sig, kat_sig, sizeof(kat_sig)) || !same(sig2, kat_sig, sizeof(kat_sig)))
		fail("kat sig");
#endif
	if(mp_crypto_ed25519_verify(kat_pk, "", 0, sig2, sizeof(sig2)) != YES)
		fail("kat signed 2");
	sample();
}

static void random_round(struct _job *job, int n) {
	uint8_t seed[MP_CRYPTO_ED25519_SEED];
	uint8_t priv[MP_CRYPTO_ED25519_PRIV];
	uint8_t out[MP_CRYPTO_ED25519_PRIV];
	uint8_t pub[MP_CRYPTO_ED25519_PUB];
	uint8_t again[MP_CRYPTO_ED25519_PUB];
	uint8_t sig[MP_CRYPTO_ED25519_SIG];
	uint8_t sig2[MP_CRYPTO_ED25519_SIG];
	uint8_t keep[MP_CRYPTO_ED25519_PRIV];
	uint8_t msg[8];
	unsigned i;

	sample();
	fill_seed(&job->state, seed);
	for(i = 0; i < sizeof(msg); i++)
		msg[i] = (uint8_t)(job->id * 16 + n + (int)i);
	if(mp_crypto_ed25519_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fail("rnd keypair");
		return;
	}
	mp_crypto_ed25519_public(priv, again);
	if(!same(pub, again, sizeof(pub)))
		fail("rnd public");
	if(mp_crypto_ed25519_sign(priv, msg, sizeof(msg), sig) != sizeof(sig)) {
		fail("rnd sign");
		return;
	}
	if(mp_crypto_ed25519_verify(pub, msg, sizeof(msg), sig, sizeof(sig)) != YES)
		fail("rnd verify");
	memcpy(keep, priv, sizeof(priv));
	if(mp_crypto_ed25519_sign_to(priv, out, msg, sizeof(msg), sig2) != sizeof(sig2)) {
		fail("rnd sign_to");
		return;
	}
	if(mp_crypto_ed25519_verify(pub, msg, sizeof(msg), sig2, sizeof(sig2)) != YES)
		fail("rnd sign_to verify");
	mp_crypto_ed25519_public(out, again);
	if(!same(again, pub, sizeof(pub)))
		fail("rnd sign_to public");
#ifdef MP_CRYPTO_SCA
	if(same(sig, sig2, sizeof(sig)))
		fail("rnd sca repeat");
	if(!same(priv, keep, sizeof(priv)))
		fail("rnd sign_to priv");
#else
	if(!same(sig, sig2, sizeof(sig)) || !same(out, priv, sizeof(priv)))
		fail("rnd repeat");
#endif
	msg[0] ^= 1;
	if(mp_crypto_ed25519_verify(pub, msg, sizeof(msg), sig, sizeof(sig)) == YES)
		fail("rnd flip");
	sample();
}

static void *worker(void *arg) {
	struct _job *job = arg;
	int i;

	for(i = 0; i < ROUNDS; i++) {
		kat_round();
		random_round(job, i);
	}
	return(NULL);
}

int main(void) {
	struct _job jobs[THREADS];
	void *args[THREADS];
	unsigned i;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	for(i = 0; i < THREADS; i++) {
		jobs[i].id = (int)i;
		jobs[i].state = 0xA5A50001u ^ (0x9E3779B9u * (i + 1u));
		args[i] = &jobs[i];
	}
	smp_watchdog(90);
	if(smp_run(THREADS, worker, args) != 0)
		fail("threads");
	for(i = 0; i < MP_CRYPTO_ED25519_SLOTS; i++) {
		if(_ed25519_pool_slots[i].depth != 0 || _ed25519_pool_slots[i].owner != NULL)
			fail("pool drained");
	}
#ifndef __SANITIZE_THREAD__
	if(peak > MP_CRYPTO_ED25519_SLOTS)
		fail("peak");
	if(peak < 2)
		fail("no overlap");
	printf("ed25519 smp: most %u of %u\n", peak, MP_CRYPTO_ED25519_SLOTS);
#endif
	return(failed ? 1 : 0);
}
