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

/* Host test of user identity. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define SUPPORT_COMMON_USER

#include <mp.h>
#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <user/user.h>
#include "../user.c"

static int failed;
static mp_user_t user;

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
	memset(&user, 0, sizeof(user));

	expect(mp_user_init(NULL, "root", 7) == FALSE, "init null user");
	expect(mp_user_init(&user, NULL, 7) == FALSE, "init null name");
	expect(mp_user_init(&user, "", 7) == FALSE, "init empty name");
	expect(user.active == NO, "failed init stays closed");

	expect(mp_user_init(&user, "root", 0x0fUL) == TRUE, "init");
	expect(user.active == YES, "active after init");
	expect(user.name && user.name[0] == 'r', "name kept");
	expect(user.rights == 0x0fUL, "rights kept");
	expect(mp_user_init(&user, "guest", 1) == FALSE, "reinit refused");
	expect(user.rights == 0x0fUL && user.name[0] == 'r', "immutable while active");

	mp_user_disable(NULL);
	mp_user_disable(&user);
	expect(user.active == NO, "disabled");
	expect(user.name && user.name[0] == 'r' && user.rights == 0x0fUL, "disable keeps name and rights");
	mp_user_disable(&user);
	expect(user.active == NO, "disable again");
	expect(mp_user_init(&user, "root", 0x0fUL) == TRUE, "reopen same identity after disable");
	mp_user_disable(&user);

	expect(mp_user_init(&user, "guest", 0x03UL) == TRUE, "reopen after disable");
	expect(user.active == YES && user.rights == 0x03UL, "new identity");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
