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

/* Host SMP. Three pthreads, two KEM workspaces, two RSA workspaces, two
 * bignum scratches. Not linked into the firmware. Encapsulation and
 * decapsulation hold a KEM workspace and then the bignum scratch. Key
 * generation holds a KEM workspace, then an RSA workspace, then the bignum
 * scratch; one generation is about twenty seconds (sign/rsa/test/key.c),
 * so this test uses the stored selftest key. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <stdlib.h>
#include <pthread.h>

#define MP_CRYPTO_RSA_SLOTS 2
#define MP_CRYPTO_RSA_KEM_SLOTS 2
#define MP_CRYPTO_BN_SLOTS 2
#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_SIGN_RSA
#define SUPPORT_COMMON_CRYPTO_KEM_RSAKEM
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_RSA_BITS 3072
#define MP_CRYPTO_RSA_BLINDING
#define MP_CRYPTO_RSA_TEST
#define MP_CRYPTO_SELFTEST_RSAKEM

#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/shake.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hmac_drbg.h>
#include <crypto/rng.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rsa.h>
#include <crypto/rsakem.h>

static inline void mp_interrupt_enable(void) { }

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../../../hash/sha256/sha256.c"
#include "../../../hash/shake/shake.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../../../rng/hmac_drbg/hmac_drbg.c"

/* The signer and the KEM each keep their own scratch. Rename the signer. */
#define _p _rsa_p
#define _q _rsa_q
#define _dp _rsa_dp
#define _dq _rsa_dq
#define _qinv _rsa_qinv
#define _m1 _rsa_m1
#define _m2 _rsa_m2
#define _h _rsa_h
#define _n _rsa_n
#define _wide _rsa_wide
#define _acc _rsa_acc
#define _prod _rsa_prod
#define _blind _rsa_blind
#define _raw _rsa_raw
#define _noise _rsa_noise
#define _sca_rng _rsa_sca_rng
#define _sca_live _rsa_sca_live
#define _sca_begin _rsa_sca_begin
#define _sca_end _rsa_sca_end
#define _wipe _rsa_wipe
#define _load_prime _rsa_load_prime
#define _word_add _rsa_word_add
#define _blind_on _rsa_blind_on
#define _bytes _rsa_bytes
#define _mask64 _rsa_mask64
#define _private_exp _rsa_private_exp
#define _blind_bytes _rsa_blind_bytes
#define _apply_blind _rsa_apply_blind
#define _unblind _rsa_unblind
#include "../../../sign/rsa/rsa.c"
#undef _p
#undef _q
#undef _dp
#undef _dq
#undef _qinv
#undef _m1
#undef _m2
#undef _h
#undef _n
#undef _wide
#undef _acc
#undef _prod
#undef _blind
#undef _raw
#undef _noise
#undef _sca_rng
#undef _sca_live
#undef _sca_begin
#undef _sca_end
#undef _wipe
#undef _load_prime
#undef _word_add
#undef _blind_on
#undef _bytes
#undef _mask64
#undef _private_exp
#undef _blind_bytes
#undef _apply_blind
#undef _unblind
#include "../rsa.c"
#include "../../../selftest/kem/rsakem.c"

#define ROUNDS 3

static __thread int _cpu;
static __thread uint32_t _rngs;
static unsigned int failed;
static pthread_barrier_t _bar;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

int mp_cpu_id(void) {
	return(_cpu);
}

mp_bool_t mp_cpu_start(int cpu, void (*entry)(void)) {
	(void)cpu;
	(void)entry;
	return(NO);
}

void mp_cpu_kick(int cpu) {
	(void)cpu;
}

void mp_cpu_pend(int cpu) {
	(void)cpu;
}

void mp_cpu_idle(void) {
}

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	for(i = 0; i < size; i++) {
		_rngs = _rngs * 1664525u + 1013904223u;
		p[i] = (uint8_t)(_rngs >> 16);
	}
	return(TRUE);
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	__atomic_add_fetch(&failed, 1u, __ATOMIC_RELAXED);
	fprintf(stderr, "rsakem smp: %s\n", msg);
}

static void on_alarm(int sig) {
	(void)sig;
	_exit(2);
}

static void *worker(void *arg) {
	uint8_t ct[MP_CRYPTO_RSA_MODULUS];
	uint8_t ss[32];
	uint8_t back[32];
	int round;
	int cpu = (int)(intptr_t)arg;

	_cpu = cpu;
	_rngs = 0xC3u + (uint32_t)cpu * 19u;
	pthread_barrier_wait(&_bar);
	for(round = 0; round < ROUNDS; round++) {
		if(mp_crypto_rsakem_encaps(_priv, MP_CRYPTO_RSAKEM_PUB, _z, sizeof(_z), ss, sizeof(ss), ct, sizeof(ct)) != sizeof(ct))
			expect(0, "encaps");
		else if(memcmp(ct, _c, sizeof(_c)) != 0 || memcmp(ss, _ss, 32) != 0)
			expect(0, "kat");
		if(mp_crypto_rsakem_decaps((void *)_priv, MP_CRYPTO_RSAKEM_PRIV, _c, sizeof(_c), back, sizeof(back)) != YES || memcmp(back, _ss, 32) != 0)
			expect(0, "decaps");
	}
	ct[0] ^= 1;
	if(mp_crypto_rsakem_decaps((void *)_priv, MP_CRYPTO_RSAKEM_PRIV, ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, _ss, 32) == 0)
		expect(0, "reject");
	return(NULL);
}

int main(void) {
	pthread_t th[3];
	int i;

	_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	signal(SIGALRM, on_alarm);
	alarm(45);
	pthread_barrier_init(&_bar, NULL, 3);
	for(i = 0; i < 3; i++) {
		if(pthread_create(&th[i], NULL, worker, (void *)(intptr_t)i) != 0)
			return(1);
	}
	for(i = 0; i < 3; i++)
		pthread_join(th[i], NULL);
	alarm(0);
	expect(_rsakem_max_holders >= 2 && _rsakem_max_holders <= MP_CRYPTO_RSA_KEM_SLOTS, "kem holders");
	expect(_rsa_max_holders <= MP_CRYPTO_RSA_SLOTS, "rsa holders");
	if(failed) {
		fprintf(stderr, "rsakem smp: kem %u rsa %u failed %u\n", _rsakem_max_holders, _rsa_max_holders, failed);
		return(1);
	}
	printf("rsakem smp kem %u rsa %u\n", _rsakem_max_holders, _rsa_max_holders);
	return(0);
}
