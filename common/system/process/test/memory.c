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

/* Host test of task, process and domain chunks. Not linked into the firmware. */

#include <assert.h>
#include <string.h>
#define MP_HOST_TASK
#define SUPPORT_COMMON_PROCESS
#define SUPPORT_COMMON_MEM
#define SUPPORT_COMMON_DOMAIN
#define MP_MEM_CHUNK 32
#define MP_MEM_SIZE 512
#define KPANIC_MEM_SIZE 1
#define KPANIC_MEM_OOM 2
#define KPANIC_MEM_CORRUPT 3
#include <mp.h>

static mp_kernel_t kernel;
static mp_domain_t domain;
static mp_process_t app, other;
static void *priv, *shared, *collective;
static mp_task_t *keeper;
static int panics;

void test_printk(const char *fmt, ...) { (void)fmt; }

void mp_kernel_panic(mp_kernel_t *k, int error) {
	(void)k;
	(void)error;
	panics++;
}

#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <system/mem/mem.c>
#include "../process.c"
#include "../memory.c"
#include <protection/domain/domain.c>

static int used(void) {
	mp_mem_state_t state;

	mp_mem_state(&state);
	return(state.used);
}

static MP_TASK(keeper_run) {
	if(task->signal == MP_TASK_SIG_STOP) {
		task->signal = MP_TASK_SIG_DEAD;
		return;
	}
	if(!priv) {
		priv = mp_task_alloc(4);
		shared = mp_process_alloc(4);
		collective = mp_domain_alloc(4);
		assert(priv && shared && collective);
		assert(mp_free(priv));
		priv = mp_task_alloc(4);
		assert(priv);
		assert(!mp_task_alloc(MP_MEM_CHUNK + 1));
		assert(panics == 0);
	}
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static MP_TASK(peer) {
	assert(!mp_free(priv));
	assert(mp_free(shared));
	shared = mp_process_alloc(4);
	assert(shared);
	assert(mp_free(collective));
	collective = mp_domain_alloc(4);
	assert(collective);
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(foreign) {
	assert(!mp_free(priv));
	assert(!mp_free(shared));
	assert(mp_free(collective));
	collective = mp_domain_alloc(4);
	assert(collective);
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(hold) {
	if(task->signal == MP_TASK_SIG_STOP) {
		assert(!mp_free(collective));
		assert(mp_free(shared));
		assert(mp_free(priv));
		assert(!mp_process_alloc(4));
		task->signal = MP_TASK_SIG_DEAD;
		return;
	}
	priv = mp_task_alloc(4);
	shared = mp_process_alloc(4);
	collective = mp_domain_alloc(4);
	assert(priv && shared && collective);
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

int main(void) {
	mp_process_spec_t spec = { .name = "app", .domain = &domain };
	mp_process_spec_t ospec = { .name = "other", .domain = &domain };
	mp_task_handler_t *hdl = &kernel.tasks;

	memset(&kernel, 0, sizeof(kernel));
	memset(&domain, 0, sizeof(domain));
	memset(&app, 0, sizeof(app));
	memset(&other, 0, sizeof(other));
	mp_task_init(&kernel, hdl);
	assert(mp_mem_erase(&kernel));
	mp_process_boot(&kernel);
	assert(mp_domain_init(&domain, "d", 1));
	assert(mp_process_init(&kernel, &app, &spec));
	assert(mp_process_init(&kernel, &other, &ospec));

	keeper = mp_task_create_in(hdl, &app, "keeper", keeper_run, NULL, 0);
	assert(keeper);
	mp_task_tick(hdl);
	assert(priv && shared && collective && app.tasks == 1);
	assert(mp_task_create_in(hdl, &app, "peer", peer, NULL, 0));
	mp_task_tick(hdl);
	assert(mp_task_create_in(hdl, &other, "foreign", foreign, NULL, 0));
	mp_task_tick(hdl);
	assert(used() == 3);

	mp_task_flush(hdl);
	assert(!app.tasks && !other.tasks && !hdl->usedNumber);
	assert(used() == 2);

	assert(mp_process_fini(&app));
	assert(used() == 1);
	assert(mp_process_fini(&other));
	assert(used() == 1);
	assert(mp_domain_fini(&kernel, &domain));
	assert(!used());

	memset(&kernel, 0, sizeof(kernel));
	memset(&domain, 0, sizeof(domain));
	memset(&app, 0, sizeof(app));
	priv = shared = collective = NULL;
	mp_task_init(&kernel, hdl);
	assert(mp_mem_erase(&kernel));
	mp_process_boot(&kernel);
	assert(mp_domain_init(&domain, "d", 1));
	assert(mp_process_init(&kernel, &app, &spec));
	assert(mp_task_create_in(hdl, &app, "hold", hold, NULL, 0));
	mp_task_tick(hdl);
	assert(used() == 3);
	assert(mp_process_stop(&app));
	mp_task_tick(hdl);
	assert(!app.tasks && used() == 1);
	assert(mp_process_fini(&app));
	assert(used() == 1);
	assert(mp_domain_fini(&kernel, &domain));
	assert(!used());
	mp_task_fini(hdl);
	mp_process_shutdown(&kernel);
	return(0);
}
