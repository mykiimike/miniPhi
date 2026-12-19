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

/* Host-only. MP_CPUS is 2. The owner is the task, or the core when the
 * caller is not a task. Two pthreads use distinct cpu ids. Same-core
 * exclusion is the scheduler on cpu 0: a task at the ceiling does not
 * enter, a higher task that does not call crypto does. Not linked into
 * the firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 2
/* Below the kernel. The cpu mutex still raises the kernel ceiling. */
#define MP_CRYPTO_LOCK_CEILING 1
#define SUPPORT_COMMON_CRYPTO_LOCK

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include "../lock.h"
#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../lock.c"

#define _mp_crypto_owner (_mp_crypto_global_slots[0].owner)
#define _mp_crypto_depth (_mp_crypto_global_slots[0].depth)

static int failed;
static int warned;
static int in_crypto;
static int max_in;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static mp_task_t *peerTask;
static mp_task_t *highTask;
static mp_task_t *topTask;
static char trace[8];
static int ntrace;
static __thread int _cpu;
static volatile unsigned long counter;

#define HAMMER 100000

void test_printk(const char *fmt, ...) {
	if(fmt && strstr(fmt, "above the ceiling"))
		warned++;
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
	failed++;
	fprintf(stderr, "smp: %s\n", msg);
}

static void mark(char c) {
	if(ntrace < (int)sizeof(trace) - 1)
		trace[ntrace++] = c;
}

static void enter_section(void) {
	in_crypto++;
	if(in_crypto > max_in)
		max_in = in_crypto;
}

static MP_TASK(on_peer) {
	mp_crypto_lock_t key;

	(void)task;
	key = mp_crypto_lock();
	enter_section();
	expect(_mp_crypto_owner == task, "peer owns it");
	expect(_mp_crypto_depth == 1, "peer depth");
	in_crypto--;
	mp_crypto_unlock(key);
	mark('P');
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static MP_TASK(on_high) {
	(void)task;
	expect(in_crypto == 1, "held while a higher task runs");
	mark('T');
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static MP_TASK(on_holder) {
	mp_crypto_lock_t outer, inner;

	(void)task;
	outer = mp_crypto_lock();
	enter_section();
	mark('H');
	expect(_mp_crypto_owner == task, "owner is the task");
	expect(_mp_crypto_depth == 1, "depth 1");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "ceiling");
	inner = mp_crypto_lock();
	expect(inner == MP_CRYPTO_LOCK_CEILING, "inner key");
	expect(_mp_crypto_depth == 2, "recursion");
	expect(_mp_crypto_owner == task, "same task");
	expect(in_crypto == 1, "recursion stays one section");
	mp_crypto_unlock(inner);
	expect(_mp_crypto_depth == 1, "outer depth");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "outer");

	mp_task_wake(peerTask);
	expect(peerTask->runs == 0, "same core peer did not run");
	expect(in_crypto == 1, "peer did not enter");
	mp_task_wake(highTask);
	expect(highTask->runs == 1, "higher task ran");
	expect(peerTask->runs == 0, "peer still out");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "ceiling held");
	in_crypto--;
	mp_crypto_unlock(outer);
	mark('h');
	expect(_mp_crypto_depth == 0, "dropped");
	expect(_mp_crypto_owner == NULL, "owner clear");
	expect(mp_task_sched_runpri(0) == 0, "restored");
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static MP_TASK(on_top) {
	(void)task;
	mark('K');
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static MP_TASK(on_above) {
	mp_crypto_lock_t key;
	int notices;

	(void)task;
	notices = warned;
	key = mp_crypto_lock();
	mark('A');
	expect(warned == notices + 1, "noticed");
	expect(_mp_crypto_owner == task, "violator owns it");
	expect(mp_task_sched_runpri(0) == MP_TASK_CEILING_KERNEL, "kernel ceiling");
	mp_task_wake(topTask);
	expect(topTask->runs == 0, "top stays pending");
	mp_crypto_unlock(key);
	expect(mp_task_sched_runpri(0) == task->priority, "back to base");
	mp_task_wake(topTask);
	expect(topTask->runs == 1, "top runs after the call");
	key = mp_crypto_lock();
	expect(warned == notices + 1, "still one notice");
	mp_crypto_unlock(key);
	mark('a');
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static void *hammer(void *arg) {
	int i;

	_cpu = (int)(intptr_t)arg;
	for(i = 0; i < HAMMER; i++) {
		mp_crypto_lock_t outer = mp_crypto_lock();
		mp_crypto_lock_t inner = mp_crypto_lock();

		counter++;
		counter++;
		mp_crypto_unlock(inner);
		mp_crypto_unlock(outer);
	}
	return(NULL);
}

int main(void) {
	mp_crypto_lock_t outer, inner;
	mp_task_t *holder;
	pthread_t t0, t1;

	_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	expect(mp_task_sched_runpri(0) == 0, "boot");
	expect(_mp_crypto_depth == 0, "depth 0");
	expect(_mp_crypto_owner == NULL, "owner free");

	/* Not a task: this core owns it, at the crypto ceiling. */
	outer = mp_crypto_lock();
	expect(_mp_crypto_depth == 1, "depth 1");
	expect(_mp_crypto_owner == &_mp_crypto_idle[0], "owner is this core");
	expect(MP_CRYPTO_LOCK_CEILING < MP_TASK_CEILING_KERNEL, "option below kernel");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "holder at the ceiling");
	inner = mp_crypto_lock();
	expect(_mp_crypto_depth == 2, "depth 2");
	expect(_mp_crypto_owner == &_mp_crypto_idle[0], "same core");
	expect(inner == MP_CRYPTO_LOCK_CEILING, "inner key");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "nested pri");
	mp_crypto_unlock(inner);
	expect(_mp_crypto_depth == 1, "depth back");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "outer pri");
	mp_crypto_unlock(outer);
	expect(_mp_crypto_depth == 0, "depth clear");
	expect(_mp_crypto_owner == NULL, "owner clear");
	expect(mp_task_sched_runpri(0) == 0, "pri clear");

	holder = mp_task_create(&hdl, "h", on_holder, NULL, 0);
	peerTask = mp_task_create(&hdl, "p", on_peer, NULL, MP_TASK_FOREVER);
	highTask = mp_task_create(&hdl, "t", on_high, NULL, MP_TASK_FOREVER);
	mp_task_priority(holder, 0);
	mp_task_priority(peerTask, MP_CRYPTO_LOCK_CEILING);
	mp_task_priority(highTask, (unsigned char)(MP_CRYPTO_LOCK_CEILING + 1));
	mp_task_signal(peerTask, MP_TASK_SIG_SLEEP);
	mp_task_signal(highTask, MP_TASK_SIG_SLEEP);
	mp_task_tick(&hdl);
	expect(holder->runs == 1 && highTask->runs == 1 && peerTask->runs == 1, "tick finishes the peer");
	expect(ntrace == 4 && trace[0] == 'H' && trace[1] == 'T' && trace[2] == 'h' && trace[3] == 'P', "order");
	expect(max_in == 1, "one task in the section");
	expect(warned == 0, "holders are at or below the ceiling");
	expect(mp_task_sched_runpri(0) == 0, "tasks done");

	memset(&kernel, 0, sizeof(kernel));
	ntrace = 0;
	mp_task_init(&kernel, &hdl);
	holder = mp_task_create(&hdl, "a", on_above, NULL, 0);
	topTask = mp_task_create(&hdl, "top", on_top, NULL, MP_TASK_FOREVER);
	mp_task_priority(holder, (unsigned char)(MP_CRYPTO_LOCK_CEILING + 1));
	mp_task_priority(topTask, MP_TASK_CEILING_KERNEL);
	mp_task_signal(topTask, MP_TASK_SIG_SLEEP);
	mp_task_tick(&hdl);
	expect(holder->runs == 1 && topTask->runs == 1, "violator then the top");
	expect(warned == 1, "noticed once");
	expect(ntrace == 3 && trace[0] == 'A' && trace[1] == 'K' && trace[2] == 'a', "violator order");
	expect(_mp_crypto_depth == 0, "violator dropped");
	expect(mp_task_sched_runpri(0) == 0, "violator done");

	counter = 0;
	if(pthread_create(&t0, NULL, hammer, (void *)(intptr_t)0) != 0)
		expect(0, "thread 0");
	if(pthread_create(&t1, NULL, hammer, (void *)(intptr_t)1) != 0)
		expect(0, "thread 1");
	if(pthread_join(t0, NULL) != 0)
		expect(0, "join 0");
	if(pthread_join(t1, NULL) != 0)
		expect(0, "join 1");
	expect(counter == (unsigned long)HAMMER * 4ul, "counter");
	expect(_mp_crypto_depth == 0, "depth after");
	expect(_mp_crypto_owner == NULL, "owner after");
	expect(mp_task_sched_runpri(0) == 0, "pri 0 after");
	expect(mp_task_sched_runpri(1) == 0, "pri 1 after");
	return(failed ? 1 : 0);
}
