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

/* Host test of user reuse while a process still holds the identity. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 0
#define SUPPORT_COMMON_PROCESS
#define SUPPORT_COMMON_USER

#include <mp.h>
#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <system/process/process.c>
#include <user/user.h>
#include "../user.c"

static int failed;
static mp_kernel_t kernel;
static mp_user_t user;
static mp_process_t process;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

int main(void) {
	mp_process_spec_t spec = { .name = "peer", .user = &user };

	memset(&kernel, 0, sizeof(kernel));
	memset(&user, 0, sizeof(user));
	memset(&process, 0, sizeof(process));

	mp_task_init(&kernel, &kernel.tasks);
	mp_process_boot(&kernel);

	expect(mp_user_init(&user, "guest", 0x03UL) == TRUE, "init");
	expect(mp_process_init(&kernel, &process, &spec) == TRUE, "process holds user");
	expect(user.refs == 1, "one holder");

	expect(mp_user_init(&user, "other", 1) == FALSE, "reinit refused while active");
	mp_user_disable(&user);
	expect(user.active == NO, "disabled while held");
	expect(mp_user_init(&user, "other", 1) == FALSE, "disabled user with refs stays closed");
	expect(user.refs == 1 && user.name[0] == 'g', "held identity unchanged");

	expect(mp_process_fini(&process) == TRUE, "process close");
	expect(user.refs == 0, "holder released");
	expect(mp_user_init(&user, "other", 0x01UL) == TRUE, "reopen after last holder");
	expect(user.active == YES && user.rights == 0x01UL, "new identity");

	mp_process_shutdown(&kernel);
	mp_task_fini(&kernel.tasks);

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
