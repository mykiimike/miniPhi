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

/* Host test of a crypto ceiling below the kernel. MP_CPUS is 1.
 * A task above the ceiling that does not call crypto runs while the lock
 * is held. A task at the ceiling does not enter. A task above the ceiling
 * that does call crypto is held at the kernel ceiling, once noticed.
 * Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 1
#define MP_CRYPTO_LOCK_CEILING 1
#define SUPPORT_COMMON_CRYPTO_LOCK

#include <mp.h>
#include "../lock.h"
#include "../../../task/task.c"
#include "../../../task/sched/preempt.c"
#include "../lock.c"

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

void test_printk(const char *fmt, ...) {
	if(fmt && strstr(fmt, "above the ceiling"))
		warned++;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "ceiling: %s\n", msg);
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
	in_crypto--;
	mp_crypto_unlock(key);
	mark('P');
}

static MP_TASK(on_high) {
	(void)task;
	expect(in_crypto == 1, "held while a higher task runs");
	mark('T');
}

static MP_TASK(on_holder) {
	mp_crypto_lock_t outer, inner;

	(void)task;
	outer = mp_crypto_lock();
	enter_section();
	mark('H');
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "ceiling");
	inner = mp_crypto_lock();
	expect(inner == MP_CRYPTO_LOCK_CEILING, "inner key");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "nested");
	expect(in_crypto == 1, "recursion stays one section");
	mp_crypto_unlock(inner);
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "outer");

	mp_task_wake(peerTask);
	expect(peerTask->runs == 0, "at the ceiling stays pending");
	expect(in_crypto == 1, "peer did not enter");
	mp_task_wake(highTask);
	expect(highTask->runs == 1, "above the ceiling runs");
	expect(peerTask->runs == 0, "peer still pending");
	expect(mp_task_sched_runpri(0) == MP_CRYPTO_LOCK_CEILING, "ceiling held");
	in_crypto--;
	mp_crypto_unlock(outer);
	mark('h');
	expect(mp_task_sched_runpri(0) == 0, "restored");
	expect(peerTask->runs == 0, "unlock leaves the peer to the tick");
}

static MP_TASK(on_top) {
	(void)task;
	mark('T');
}

/* Base priority above the ceiling. The call is the kernel ceiling, so
 * the top task stays pending until this unlocks. A second call is quiet. */
static MP_TASK(on_above) {
	mp_crypto_lock_t key;
	int notices;

	(void)task;
	notices = warned;
	key = mp_crypto_lock();
	mark('A');
	expect(warned == notices + 1, "noticed");
	expect(mp_task_sched_runpri(0) == MP_TASK_CEILING_KERNEL, "kernel ceiling");
	mp_task_wake(topTask);
	expect(topTask->runs == 0, "top stays pending");
	mp_crypto_unlock(key);
	expect(mp_task_sched_runpri(0) == task->priority, "back to base");
	mp_task_wake(topTask);
	expect(topTask->runs == 1, "top runs after the call");
	key = mp_crypto_lock();
	expect(warned == notices + 1, "still one notice");
	expect(mp_task_sched_runpri(0) == MP_TASK_CEILING_KERNEL, "kernel again");
	mp_crypto_unlock(key);
	mark('a');
}

int main(void) {
	mp_task_t *holder;

	expect(MP_CRYPTO_LOCK_CEILING < MP_TASK_CEILING_KERNEL, "below kernel");
	memset(&kernel, 0, sizeof(kernel));
	mp_test_clock(0);
	mp_task_init(&kernel, &hdl);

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
	expect(in_crypto == 0, "section clear");
	expect(warned == 0, "no task above the ceiling called");
	expect(mp_task_sched_runpri(0) == 0, "open");

	/* A caller above the ceiling is noticed once and held at the kernel
	 * ceiling, so a task between them does not run for that call. */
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
	expect(ntrace == 3 && trace[0] == 'A' && trace[1] == 'T' && trace[2] == 'a', "violator order");
	expect(mp_task_sched_runpri(0) == 0, "violator done");
	if(failed)
		fprintf(stderr, "ceiling: %d failed, trace %.*s\n", failed, ntrace, trace);
	return(failed ? 1 : 0);
}
