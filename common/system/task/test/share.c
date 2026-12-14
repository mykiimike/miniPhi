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

/* Host test of the same-priority sharing state machine, the part of task.c
 * that only a preemptive arch with a stack switch runs. The switch itself
 * is stubbed: mp_task_arch_forge() returns the task pointer as the frame,
 * so _mp_task_share_choose() can be driven directly and its result decoded
 * back to a task. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 2
#define MP_ARCH_TASK_SHARE 1

#include <mp.h>

/* the arch side, stubbed for the host */
void mp_task_share_ack(void);

#include "../task.c"
#include "../sched/preempt.c"

void mp_task_share_ack(void) {
}

void mp_task_share_open(void) {
}

void mp_task_share_close(void) {
}

void *mp_task_arch_forge(void *top, void (*entry)(void *), void *arg) {
	(void)top;
	(void)entry;
	return(arg);
}

static int failed;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static MP_TASK(noop) {
	(void)task;
}

static void reset(unsigned long t) {
	int i;

	memset(&kernel, 0, sizeof(kernel));
	mp_test_clock(t);
	mp_task_init(&kernel, &hdl);
	/* the core switch state outlives mp_task_init */
	_mp_task_share_running = 0;
	_mp_task_share_current = NULL;
	_mp_task_share_launch = NULL;
	_mp_task_share_home = NULL;
	_mp_task_share_in_irq = 0;
	_mp_task_isr = 0;
	for(i = 0; i < _MP_TASK_SHARE_SLOTS; i++)
		_mp_task_share_used[i] = 0;
}

int main(void) {
	mp_task_t *a;
	mp_task_t *b;
	mp_task_t *c;
	void *home = (void *)0x1234;
	void *got;
	mp_task_lock_t key;

	/* the next ready task of the same priority, wrapping around */
	reset(0);
	a = mp_task_create(&hdl, "a", noop, NULL, 0);
	b = mp_task_create(&hdl, "b", noop, NULL, 0);
	c = mp_task_create(&hdl, "c", noop, NULL, 0);
	expect(a && b && c, "three tasks");
	mp_task_priority(a, 1);
	mp_task_priority(b, 1);
	mp_task_priority(c, 1);
	expect(_mp_task_share_arm(a, 0) == 1, "arm a");
	expect(a->share_live == 1 && a->share_sp == a, "a is live");
	expect(_mp_task_share_peer(a, 1, 0) == b, "peer after a is b");
	expect(_mp_task_share_peer(b, 1, 0) == c, "peer after b is c");
	expect(_mp_task_share_peer(c, 1, 0) == a, "peer after c wraps to the live a");

	/* a different priority is not a peer */
	reset(0);
	a = mp_task_create(&hdl, "a", noop, NULL, 0);
	b = mp_task_create(&hdl, "b", noop, NULL, 0);
	c = mp_task_create(&hdl, "c", noop, NULL, 0);
	mp_task_priority(a, 1);
	mp_task_priority(b, 2);
	mp_task_priority(c, 1);
	expect(_mp_task_share_arm(a, 0) == 1, "arm a");
	expect(_mp_task_share_peer(a, 1, 0) == c, "a peer of priority 1 skips b");

	/* a task already served this pass is not a peer */
	reset(0);
	a = mp_task_create(&hdl, "a", noop, NULL, 0);
	b = mp_task_create(&hdl, "b", noop, NULL, 0);
	c = mp_task_create(&hdl, "c", noop, NULL, 0);
	mp_task_priority(a, 1);
	mp_task_priority(b, 1);
	mp_task_priority(c, 1);
	expect(_mp_task_share_arm(a, 0) == 1, "arm a");
	_mp_task_served[b - hdl.tasks] = 1;
	expect(_mp_task_share_peer(a, 1, 0) == c, "a served b is skipped");

	/* launch hands the processor to the launched task */
	reset(0);
	a = mp_task_create(&hdl, "a", noop, NULL, 0);
	b = mp_task_create(&hdl, "b", noop, NULL, 0);
	mp_task_priority(a, 1);
	mp_task_priority(b, 1);
	expect(_mp_task_share_arm(a, 0) == 1, "arm a");
	_mp_task_share_launch = a;
	_mp_task_share_current = a;
	got = _mp_task_share_choose(home);
	expect(got == a, "launch returns the task frame");
	expect(_mp_task_share_running == 1 && _mp_task_share_home == home, "launch sets running and home");

	/* finish retires the task and resumes the peer */
	a->signal = MP_TASK_SIG_DEAD;
	a->share_done = 1;
	got = _mp_task_share_choose(a);
	expect(got == b, "finish resumes the peer b");
	expect(a->share_live == 0, "a is no longer live");
	expect(hdl.usedNumber == 1, "a retired to the free list");

	/* the ceiling lock keeps the current frame, no switch */
	reset(0);
	a = mp_task_create(&hdl, "a", noop, NULL, 0);
	b = mp_task_create(&hdl, "b", noop, NULL, 0);
	mp_task_priority(a, 1);
	mp_task_priority(b, 1);
	expect(_mp_task_share_arm(a, 0) == 1, "arm a");
	_mp_task_share_launch = a;
	_mp_task_share_current = a;
	got = _mp_task_share_choose(home);
	expect(got == a, "launch a");
	key = mp_task_lock(MP_TASK_CEILING_KERNEL);
	expect(mp_task_share_blocked(a) == 1, "the ceiling blocks a");
	got = _mp_task_share_choose(a);
	expect(got == a, "under the ceiling the current frame is kept");
	mp_task_unlock(key);

	/* a task that is not due is not a peer */
	reset(0);
	a = mp_task_create(&hdl, "a", noop, NULL, 0);
	b = mp_task_create(&hdl, "b", noop, NULL, 100);
	mp_task_priority(a, 1);
	mp_task_priority(b, 1);
	expect(_mp_task_share_arm(a, 0) == 1, "arm a");
	expect(_mp_task_share_peer(a, 1, 0) == NULL, "a task not due is not a peer");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
