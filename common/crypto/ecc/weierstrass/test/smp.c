/* Host-only. Three cores, two Weierstrass workspaces and two bignum
 * workspaces. Each thread multiplies the generator by 2 and checks 2*G.
 * Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
#define MP_CRYPTO_WEIERSTRASS_SLOTS 2
#endif
#ifndef MP_CRYPTO_BN_SLOTS
#define MP_CRYPTO_BN_SLOTS 2
#endif
#define MP_CRYPTO_WEIERSTRASS_ACCOUNT
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS

#include <mp.h>
#include <crypto/smp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "../weierstrass.h"

static inline void mp_interrupt_enable(void) { }

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../weierstrass.c"

#ifdef MP_CRYPTO_SCA
#define ROUNDS 1
#else
#define ROUNDS 2
#endif

static const uint8_t p256_2x[32] = {
	0x7c, 0xf2, 0x7b, 0x18, 0x8d, 0x03, 0x4f, 0x7e, 0x8a, 0x52, 0x38, 0x03, 0x04, 0xb5, 0x1a, 0xc3,
	0xc0, 0x89, 0x69, 0xe2, 0x77, 0xf2, 0x1b, 0x35, 0xa6, 0x0b, 0x48, 0xfc, 0x47, 0x66, 0x99, 0x78,
};
static const uint8_t p256_2y[32] = {
	0x07, 0x77, 0x55, 0x10, 0xdb, 0x8e, 0xd0, 0x40, 0x29, 0x3d, 0x9a, 0xc6, 0x9f, 0x74, 0x30, 0xdb,
	0xba, 0x7d, 0xad, 0xe6, 0x3c, 0xe9, 0x82, 0x29, 0x9e, 0x04, 0xb7, 0x9d, 0x22, 0x78, 0x73, 0xd1,
};
static const uint8_t p384_2x[48] = {
	0x08, 0xd9, 0x99, 0x05, 0x7b, 0xa3, 0xd2, 0xd9, 0x69, 0x26, 0x00, 0x45, 0xc5, 0x5b, 0x97, 0xf0,
	0x89, 0x02, 0x59, 0x59, 0xa6, 0xf4, 0x34, 0xd6, 0x51, 0xd2, 0x07, 0xd1, 0x9f, 0xb9, 0x6e, 0x9e,
	0x4f, 0xe0, 0xe8, 0x6e, 0xbe, 0x0e, 0x64, 0xf8, 0x5b, 0x96, 0xa9, 0xc7, 0x52, 0x95, 0xdf, 0x61,
};
static const uint8_t p384_2y[48] = {
	0x8e, 0x80, 0xf1, 0xfa, 0x5b, 0x1b, 0x3c, 0xed, 0xb7, 0xbf, 0xe8, 0xdf, 0xfd, 0x6d, 0xba, 0x74,
	0xb2, 0x75, 0xd8, 0x75, 0xbc, 0x6c, 0xc4, 0x3e, 0x90, 0x4e, 0x50, 0x5f, 0x25, 0x6a, 0xb4, 0x25,
	0x5f, 0xfd, 0x43, 0xe9, 0x4d, 0x39, 0xe2, 0x2d, 0x61, 0x50, 0x1e, 0x70, 0x0a, 0x94, 0x0e, 0x80,
};

static int failed;
static unsigned _arrived, _epoch;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;

static void bad(const char *msg) {
	fprintf(stderr, "smp: %s\n", msg);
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

static int mul2(const mp_crypto_weierstrass_curve_t *c, const uint8_t *x, const uint8_t *y, int secret) {
	uint8_t sc[48], ox[48], oy[48], gx[48], gy[48];
	unsigned int n = (unsigned int)c->bytes;
	mp_bool_t ok;

	memset(sc, 0, n);
	sc[n - 1] = 2;
	mp_crypto_weierstrass_base(c, gx, gy);
	if(secret)
		ok = mp_crypto_weierstrass_mul_secret(c, sc, n, gx, gy, ox, oy);
	else
		ok = mp_crypto_weierstrass_mul_public(c, sc, n, gx, gy, ox, oy);
	if(ok != YES || memcmp(ox, x, n) != 0 || memcmp(oy, y, n) != 0)
		return(0);
	if(mp_crypto_weierstrass_affine_ok(c, ox, oy) != YES)
		return(0);
	if(mp_crypto_weierstrass_scalar_ok(c, sc) != YES)
		return(0);
	return(1);
}

static void *work(void *arg) {
	int round;

	(void)arg;
	for(round = 0; round < ROUNDS; round++) {
		meet();
		if(!mul2(mp_crypto_weierstrass_p256(), p256_2x, p256_2y, 0))
			bad("p256 public");
		meet();
		if(!mul2(mp_crypto_weierstrass_p256(), p256_2x, p256_2y, 1))
			bad("p256 secret");
	}
	meet();
	if(!mul2(mp_crypto_weierstrass_p384(), p384_2x, p384_2y, 0))
		bad("p384 public");
	return(NULL);
}

int main(void) {
	unsigned held;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	smp_watchdog(120);
	if(smp_run(3, work, NULL) != 0)
		return(1);
	if(__atomic_load_n(&_weierstrass_held_now, __ATOMIC_RELAXED) != 0)
		bad("slot leaked");
	held = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	if(held < 2 || held > MP_CRYPTO_WEIERSTRASS_SLOTS)
		bad("holders");
	return(failed ? 1 : 0);
}
