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

/* Host test of a service session without USER. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 0
#define SUPPORT_COMMON_PROCESS
#define SUPPORT_COMMON_DOMAIN
#define SUPPORT_COMMON_ACCESS
#define SUPPORT_COMMON_SESSION

#include <mp.h>
#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <system/process/process.c>
#include <protection/domain/domain.c>
#include <protection/access/access.c>
#include "../session.c"

static int failed;
static mp_kernel_t kernel;
static mp_domain_t domain;
static mp_session_t session;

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
	mp_process_spec_t spec = {
		.name = "svc", .domain = &domain, .rights = 7,
	};

	memset(&kernel, 0, sizeof(kernel));
	memset(&domain, 0, sizeof(domain));
	memset(&session, 0, sizeof(session));

	mp_task_init(&kernel, &kernel.tasks);
	mp_process_boot(&kernel);
	expect(mp_domain_init(&domain, "svc", 0x0fUL) == TRUE, "domain init");

	expect(mp_session_open(&kernel, &session, &spec, NULL, NULL) == FALSE, "open null source");
	expect(mp_session_open(&kernel, &session, &spec, "", NULL) == FALSE, "open empty source");
	expect(session.process.kernel == NULL && session.source == NULL, "failed open stays unused");

	expect(mp_session_open(&kernel, &session, &spec, "local", NULL) == TRUE, "service session");
	expect(session.source && session.source[0] == 'l', "source kept");
	expect(session.remote == NULL, "local peer has no remote");
	expect(session.process.spec.domain == &domain, "domain kept");
	expect(mp_access_rights(&domain, NULL, session.process.spec.rights) == 0x07UL, "service rights");
	expect(mp_session_open(&kernel, &session, &spec, "other", NULL) == FALSE, "no identity switch");
	expect(session.source[0] == 'l', "open session keeps source");

	expect(mp_session_revoke(&session) == TRUE, "revoke");
	expect(session.process.stopping == YES, "revoked immediately");
	expect(mp_access_rights(&domain, NULL, session.process.spec.rights) == 0x07UL, "domain still open");
	expect(mp_session_close(&session) == TRUE, "close idle session");
	expect(session.process.kernel == NULL && session.source == NULL, "closed session unused");
	expect(mp_session_close(&session) == FALSE, "close again");
	expect(domain.refs == 0, "domain detached");
	expect(mp_domain_fini(&kernel, &domain) == TRUE, "domain fini");

	mp_process_shutdown(&kernel);
	mp_task_fini(&kernel.tasks);

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
