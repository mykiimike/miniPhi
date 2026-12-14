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

/* Host test of access rights with USER. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 0
#define SUPPORT_COMMON_DOMAIN
#define SUPPORT_COMMON_USER
#define SUPPORT_COMMON_ACCESS

#include <mp.h>

#include <system/task/task.c>
#include <system/task/sched/coop.c>

#include <domain/domain.h>
#include <user/user.h>
#include <access/access.h>
#include "../../domain/domain.c"
#include "../../user/user.c"
#include "../access.c"

static int failed;
static mp_kernel_t kernel;
static mp_domain_t domain;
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
	memset(&kernel, 0, sizeof(kernel));
	memset(&domain, 0, sizeof(domain));
	memset(&user, 0, sizeof(user));

	expect(mp_access_rights(NULL, NULL, ~0UL) == 0, "missing domain");
	expect(mp_access_rights(&domain, NULL, ~0UL) == 0, "closed domain");

	expect(mp_domain_init(&domain, "app", 0x0fUL) == TRUE, "domain init");
	expect(mp_user_init(&user, "root", 0x05UL) == TRUE, "user init");

	expect(mp_access_rights(&domain, NULL, ~0UL) == 0x0fUL, "service takes domain");
	expect(mp_access_rights(&domain, NULL, 0x03UL) == 0x03UL, "service mask");
	expect(mp_access_rights(&domain, &user, ~0UL) == 0x05UL, "user intersection");
	expect(mp_access_rights(&domain, &user, 0x04UL) == 0x04UL, "process mask");
	expect(mp_access_rights(&domain, &user, 0x02UL) == 0, "mask outside user");
	expect(mp_access_rights(&domain, &user, 0x05UL) == 0x05UL, "intersection keeps shared bits");

	mp_user_disable(&user);
	expect(mp_access_rights(&domain, &user, ~0UL) == 0, "disabled user");
	expect(mp_access_rights(&domain, NULL, ~0UL) == 0x0fUL, "service after disable");
	expect(mp_user_init(&user, "root", 0x05UL) == TRUE, "reopen user");
	expect(mp_access_rights(NULL, &user, ~0UL) == 0, "missing domain with user");

	expect(mp_domain_fini(&kernel, &domain) == TRUE, "domain fini");
	expect(mp_access_rights(&domain, NULL, ~0UL) == 0, "closed after fini");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
