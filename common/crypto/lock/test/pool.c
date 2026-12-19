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

/* Host-only. Three pthreads stand for three cores on a pool of two slots:
 * never more than two holders, never two on one slot, nobody refused.
 * Not linked into the firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <signal.h>
#include <unistd.h>
#include <pthread.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_LOCK

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include "../lock.h"
#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../lock.c"

#define THREADS 3
#define ROUNDS 20000

MP_CRYPTO_POOL(two, 2);
MP_CRYPTO_POOL(other, 1);

static int failed;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static __thread int _cpu;
static int inside;
static int most;
static int busy[2];
static unsigned long done;
static unsigned long shared;

void test_printk(const char *fmt, ...) {
	(void)fmt;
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

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	__atomic_add_fetch(&failed, 1, __ATOMIC_RELAXED);
	fprintf(stderr, "pool: %s\n", msg);
}

static void on_alarm(int sig) {
	(void)sig;
	write(2, "pool: deadlock\n", 15);
	_exit(2);
}

static void *worker(void *arg) {
	unsigned int idx, again;
	mp_crypto_lock_t key, inner, eng;
	int i, n, j;
	volatile int spin;

	_cpu = (int)(intptr_t)arg;
	for(i = 0; i < ROUNDS; i++) {
		key = mp_crypto_pool_take(&two, &idx);
		n = __atomic_add_fetch(&inside, 1, __ATOMIC_SEQ_CST);
		j = __atomic_load_n(&most, __ATOMIC_RELAXED);
		while(n > j && !__atomic_compare_exchange_n(&most, &j, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			;
		expect(idx < 2, "index in range");
		expect(__atomic_exchange_n(&busy[idx], 1, __ATOMIC_SEQ_CST) == 0, "slot free on entry");
		expect(mp_crypto_pool_mine(&two) == (int)idx, "mine");
		inner = mp_crypto_pool_take(&two, &again);
		expect(again == idx, "recursion keeps the slot");
		mp_crypto_pool_give(&two, again, inner);
		eng = mp_crypto_engine_lock();
		shared++;
		mp_crypto_engine_unlock(eng);
		for(spin = 0; spin < 50; spin++)
			;
		__atomic_store_n(&busy[idx], 0, __ATOMIC_SEQ_CST);
		__atomic_sub_fetch(&inside, 1, __ATOMIC_SEQ_CST);
		mp_crypto_pool_give(&two, idx, key);
		__atomic_add_fetch(&done, 1, __ATOMIC_RELAXED);
	}
	return(NULL);
}

int main(void) {
	pthread_t t[THREADS];
	mp_crypto_lock_t a, b, c;
	unsigned int ia, ib, ic;
	int i;

	signal(SIGALRM, on_alarm);
	alarm(120);
	_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);

	a = mp_crypto_pool_take(&two, &ia);
	expect(mp_crypto_pool_mine(&two) == (int)ia, "first slot is mine");
	expect(mp_crypto_pool_mine(&other) == -1, "other untouched");
	b = mp_crypto_pool_take(&two, &ib);
	expect(ib == ia, "same owner, same slot");
	expect(two.slot[ia].depth == 2, "depth 2");
	c = mp_crypto_pool_take(&other, &ic);
	expect(ic == 0 && mp_crypto_pool_mine(&other) == 0, "second pool");
	mp_crypto_pool_give(&other, ic, c);
	mp_crypto_pool_give(&two, ib, b);
	expect(two.slot[ia].depth == 1, "depth back");
	mp_crypto_pool_give(&two, ia, a);
	expect(mp_crypto_pool_mine(&two) == -1, "released");
	expect(two.slot[0].owner == NULL && two.slot[1].owner == NULL, "owners clear");
	expect(mp_task_sched_runpri(0) == 0, "priority restored");

	for(i = 0; i < THREADS; i++) {
		if(pthread_create(&t[i], NULL, worker, (void *)(intptr_t)i) != 0)
			expect(0, "thread");
	}
	for(i = 0; i < THREADS; i++)
		pthread_join(t[i], NULL);
	expect(done == (unsigned long)THREADS * ROUNDS, "every caller served");
	expect(shared == (unsigned long)THREADS * ROUNDS, "engine exclusive");
	expect(most >= 1 && most <= 2, "at most two holders");
	expect(two.slot[0].depth == 0 && two.slot[1].depth == 0, "pool drained");
	for(i = 0; i < THREADS; i++)
		expect(mp_task_sched_runpri(i) == 0, "priority restored on every core");
	if(!failed)
		printf("pool: most %d of 2\n", most);
	return(failed ? 1 : 0);
}
