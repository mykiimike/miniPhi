/* Host stand-in for common/mp.h. make test puts this directory first on the include path. */

#ifndef _MP_H
#define _MP_H

#include <string.h>

#define TRUE 1
#define FALSE 0
#define YES TRUE
#define NO FALSE

typedef signed char mp_ret_t;
typedef signed char mp_bool_t;
typedef struct mp_kernel_s mp_kernel_t;
typedef struct mp_options_s mp_options_t;

struct mp_options_s {
	char *key;
	char *value;
};

void test_printk(const char *fmt, ...);
#define mp_printk(a, args...) test_printk(a, ##args)

/* Host stand-ins for the IRQ mask. MP_INTERRUPT_SAFE stays empty: these
 * tests do not run against interrupts. The single-core kernel lock calls
 * the three functions. */
#define MP_INTERRUPT_SAFE_BEGIN
#define MP_INTERRUPT_SAFE_END

static inline void mp_interrupt_disable(void) { }
static inline mp_bool_t mp_interrupt_state(void) { return(TRUE); }
static inline void mp_interrupt_restore(mp_bool_t state) { (void)state; }
static inline void mp_clock_delay(int delay) { (void)delay; }

#ifdef MP_HOST_TASK
/* task tests step the clock themselves; device tests keep the increment below */
static unsigned long _mp_test_ticks;
static inline unsigned long mp_clock_ticks(void) {
	return(_mp_test_ticks);
}
static inline void mp_test_clock(unsigned long ticks) {
	_mp_test_ticks = ticks;
}
static inline unsigned long mp_clock_tick_hz(void) {
	return(1000);
}
static inline unsigned long mp_clock_get_speed(void) {
	return(160000000UL);
}
#include <list.h>
#ifndef MP_TASK_MAX
#define MP_TASK_MAX 8
#endif
#include <system/task/task.h>
#else
static unsigned long _mp_test_ticks;
static inline unsigned long mp_clock_ticks(void) {
	return(_mp_test_ticks++);
}
static inline unsigned long mp_clock_tick_hz(void) {
	return(1000);
}
/* the input engine holds task pointers; the host tests never wake one */
struct mp_task_s;
static inline void mp_task_wake(struct mp_task_s *task) {
	(void)task;
}
typedef unsigned char mp_task_lock_t;
#define mp_task_lock(ceiling) ((void)(ceiling), (mp_task_lock_t)0)
#define mp_task_unlock(key)   ((void)(key))
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
/* lock.c reads the caller's priority; no task runs on the host. A kernel
 * ceiling of 0 would make its unsigned compares always true. */
#ifndef MP_TASK_PRIORITIES
#define MP_TASK_PRIORITIES 8
#endif
#define MP_TASK_CEILING_KERNEL ((unsigned char)(MP_TASK_PRIORITIES - 1))
struct mp_task_s {
	unsigned char priority;
};
typedef struct mp_task_s mp_task_t;
static inline mp_task_t *mp_task_current(void) {
	return(0);
}
#else
#define MP_TASK_CEILING_KERNEL ((unsigned char)0)
#endif
#ifndef MP_CPUS
#define MP_CPUS 1
#endif
#if MP_CPUS > 1
typedef struct {
	volatile int flag;
	volatile int owner;
	unsigned int depth;
} mp_cpu_mutex_t;
#define MP_CPU_MUTEX_INIT { 0, -1, 0 }
static inline mp_task_lock_t mp_task_mutex_lock(mp_cpu_mutex_t *mutex) {
	(void)mutex;
	return((mp_task_lock_t)0);
}
static inline void mp_task_mutex_unlock(mp_cpu_mutex_t *mutex, mp_task_lock_t key) {
	(void)mutex;
	(void)key;
}
#endif
#include <list.h>
#endif

#ifdef SUPPORT_COMMON_PHY
#include <phy/phy.h>
#endif

#if defined(MP_HOST_TASK) && defined(SUPPORT_COMMON_PROCESS)
#ifdef SUPPORT_COMMON_MEM
#include <mem/mem.h>
#endif
#ifdef SUPPORT_COMMON_DOMAIN
#include <domain/domain.h>
#endif
#ifdef SUPPORT_COMMON_USER
#include <user/user.h>
#endif
#ifdef SUPPORT_COMMON_ACCESS
#include <access/access.h>
#endif
#include <process/process.h>
#ifdef SUPPORT_COMMON_SESSION
#include <session/session.h>
#endif
#ifdef SUPPORT_COMMON_KFLASH
#include <kflash/kflash.h>
#endif
struct mp_kernel_s {
	mp_task_handler_t tasks;
	mp_process_t systemProcess;
	mp_list_t processes;
#ifdef SUPPORT_COMMON_KFLASH
	mp_kflash_t kflash;
#endif
#ifdef SUPPORT_COMMON_DOMAIN
	mp_domain_t systemDomain;
#endif
};
#elif defined(SUPPORT_COMMON_DEVICE)
#include <device/device.h>
struct mp_kernel_s {
#ifdef MP_HOST_TASK
	mp_task_handler_t tasks;
#endif
	mp_list_t inputs;
	mp_list_t drivers;
	mp_list_t devices;
	mp_list_t deviceWatch;
#ifdef SUPPORT_COMMON_COMMANDER
	mp_list_t commands;
#endif
};
#elif defined(SUPPORT_COMMON_COMMANDER)
struct mp_kernel_s {
	mp_list_t commands;
};
#elif defined(SUPPORT_COMMON_POWER)
#include <power/power.h>
struct mp_kernel_s {
	mp_power_t power;
};
#else
struct mp_kernel_s {
#ifdef MP_HOST_TASK
	mp_task_handler_t tasks;
#endif
	int unused;
	char *version;
};
#endif

/* every host test gets the constant-time helpers and the wipe, as a firmware
 * does once any module of its build requires CT; ct.c ignores a second include */
#ifndef SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_CT
#endif
#include "../crypto/ct/ct.h"
#include "../crypto/ct/ct.c"

/* and the masking module, empty unless the test is built with MP_CRYPTO_SCA
 * (MP_TEST_SCA=1). Masks come from /dev/urandom; a test sets
 * test_mask_entropy_fail to check that a protected operation then fails.
 * MP_TEST_MASK_FROM_RNG keeps the firmware source, mp_crypto_rng_bytes(). */
#ifndef SUPPORT_COMMON_CRYPTO_MASK
#define SUPPORT_COMMON_CRYPTO_MASK
#endif
#if defined(MP_CRYPTO_SCA) && !defined(MP_TEST_MASK_FROM_RNG)
#include <stdio.h>
static int test_mask_entropy_fail;
static inline int test_mask_entropy(void *out, size_t len) {
	FILE *f;
	size_t n;

	if(test_mask_entropy_fail)
		return(0);
	f = fopen("/dev/urandom", "rb");
	if(!f)
		return(0);
	n = fread(out, 1, len, f);
	fclose(f);
	return(n == len);
}
#define MP_CRYPTO_MASK_ENTROPY test_mask_entropy
#endif
#include "../crypto/mask/mask.h"
#include "../crypto/mask/mask.c"
#include "../crypto/mask/keccak.c"
#include "../crypto/mask/sha2.c"

#endif
