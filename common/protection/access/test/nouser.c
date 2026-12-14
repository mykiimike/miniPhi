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

/* Host test of access rights without USER. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 0
#define SUPPORT_COMMON_DOMAIN
#define SUPPORT_COMMON_ACCESS

#include <mp.h>

#include <system/task/task.c>
#include <system/task/sched/coop.c>

#include <domain/domain.h>
#include <access/access.h>
#include "../../domain/domain.c"
#include "../access.c"

static int failed;
static mp_kernel_t kernel;
static mp_domain_t domain;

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

	expect(mp_access_rights(NULL, NULL, ~0UL) == 0, "missing domain");
	expect(mp_domain_init(&domain, "svc", 0x1cUL) == TRUE, "domain init");
	expect(mp_access_rights(&domain, NULL, ~0UL) == 0x1cUL, "service domain");
	expect(mp_access_rights(&domain, NULL, 0x0cUL) == 0x0cUL, "service mask");
	expect(mp_access_rights(&domain, (const struct mp_user_s *)&domain, ~0UL) == 0, "user pointer without USER");
	expect(mp_domain_fini(&kernel, &domain) == TRUE, "domain fini");
	expect(mp_access_rights(&domain, NULL, ~0UL) == 0, "closed domain");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
