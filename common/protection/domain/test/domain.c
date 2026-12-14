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

/* Host test of domain lifecycle. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 0
#define SUPPORT_COMMON_DOMAIN

#include <mp.h>

#include <system/task/task.c>
#include <system/task/sched/coop.c>

#define SUPPORT_COMMON_MEM
#define SUPPORT_COMMON_PROCESS

#include <domain/domain.h>

static int failed;
static int released;
static int releasedLocked;
static const void *releasedOwner;
static mp_kernel_t *releasedKernel;
static mp_kernel_t kernel;
static mp_domain_t domain;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

void mp_mem_release_owner(mp_kernel_t *k, const void *owner) {
	if(mp_task_cpu_locked())
		releasedLocked++;
	released++;
	releasedKernel = k;
	releasedOwner = owner;
}

#include "../domain.c"

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

int main(void) {
	memset(&kernel, 0, sizeof(kernel));
	memset(&domain, 0, sizeof(domain));

	expect(mp_domain_init(NULL, "app", 7) == FALSE, "init null domain");
	expect(mp_domain_init(&domain, NULL, 7) == FALSE, "init null name");
	expect(mp_domain_init(&domain, "", 7) == FALSE, "init empty name");
	expect(domain.active == NO, "failed init stays closed");

	expect(mp_domain_init(&domain, "app", 0x15UL) == TRUE, "init");
	expect(domain.active == YES, "active after init");
	expect(domain.name && domain.name[0] == 'a', "name kept");
	expect(domain.rights == 0x15UL, "rights kept");
	expect(domain.refs == 0, "no attachment yet");
	expect(mp_domain_init(&domain, "other", 1) == FALSE, "reinit refused");
	expect(domain.rights == 0x15UL, "reinit leaves rights");

	expect(mp_domain_acquire(NULL) == FALSE, "acquire null");
	expect(mp_domain_acquire(&domain) == TRUE, "acquire");
	expect(domain.refs == 1, "one attachment");
	expect(mp_domain_acquire(&domain) == TRUE, "second acquire");
	expect(domain.refs == 2, "two attachments");
	expect(mp_domain_fini(&kernel, &domain) == FALSE, "fini while attached");
	expect(domain.active == YES && released == 0, "in-use domain stays open");

	mp_domain_release(NULL);
	mp_domain_release(&domain);
	expect(domain.refs == 1, "one release");
	expect(mp_domain_fini(&kernel, &domain) == FALSE, "fini with one left");
	mp_domain_release(&domain);
	expect(domain.refs == 0, "all released");
	mp_domain_release(&domain);
	expect(domain.refs == 0, "release at zero");

	expect(mp_domain_fini(NULL, NULL) == FALSE, "fini null");
	expect(mp_domain_fini(&kernel, &domain) == TRUE, "fini");
	expect(domain.active == NO, "closed");
	expect(domain.name == NULL && domain.rights == 0, "closed fields cleared");
	expect(domain.refs == 0, "teardown leaves refs at zero");
	expect(released == 1 && releasedKernel == &kernel && releasedOwner == &domain, "owner release");
	expect(releasedLocked == 0, "owner release after the lock is dropped");
	expect(mp_domain_fini(&kernel, &domain) == FALSE, "fini closed");
	expect(released == 1, "closed fini skips release");
	expect(mp_domain_acquire(&domain) == FALSE, "acquire closed");
	mp_domain_release(&domain);
	expect(domain.refs == 0, "release of a closed domain stays zero");

	domain.refs = 1;
	expect(mp_domain_init(&domain, "held", 1) == FALSE, "init refuses leftover refs");
	expect(domain.active == NO && domain.refs == 1, "failed reopen leaves refs");
	domain.refs = 0;

	expect(mp_domain_init(&domain, "svc", 3) == TRUE, "reopen");
	expect(mp_domain_fini(&kernel, &domain) == TRUE, "fini idle");
	expect(released == 2 && releasedOwner == &domain, "idle teardown releases");
	expect(releasedLocked == 0, "idle release still outside the lock");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
