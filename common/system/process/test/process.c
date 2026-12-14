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

/* PROCESS without protection or a memory allocator. */
#include <assert.h>
#include <string.h>
#define MP_HOST_TASK
#define SUPPORT_COMMON_PROCESS
#include <mp.h>
#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <system/task/sched/priority.c>
#include <system/task/sched/preempt.c>
#include "../process.c"

static mp_kernel_t kernel;
static mp_kernel_t foreign;
static mp_process_t app;
static mp_process_t alien;
static int shared, local, seen, live, opened, stopping, closed;

void test_printk(const char *fmt, ...) { (void)fmt; }

static void notify(mp_process_t *process, mp_process_event_t event) {
	assert(process == &app);
	assert(!mp_task_cpu_locked());
	if(event == MP_PROCESS_OPENED)
		opened++;
	else if(event == MP_PROCESS_STOPPING)
		stopping++;
	else if(event == MP_PROCESS_CLOSED)
		closed++;
}

static MP_TASK(child) {
	assert(task == mp_task_current() && mp_process_current() == &app);
	assert(task->user == &local && app.spec.data == &shared);
	assert(!mp_task_create_in(task->handler, &kernel.systemProcess, "escape", child, NULL, 1));
	assert(!mp_process_stop(&kernel.systemProcess));
	seen++;
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(parent) {
	mp_process_t other = { 0 };
	assert(!mp_process_init(&kernel, &other, &app.spec));
	assert(mp_task_create(task->handler, "child", child, &local, 1));
	assert(app.tasks == 2);
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(system_task) {
	assert(mp_process_current() == &kernel.systemProcess);
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(live_run) {
	if(task->signal == MP_TASK_SIG_STOP) {
		live = 2;
		task->signal = MP_TASK_SIG_DEAD;
		return;
	}
	assert(mp_process_stop(task->process));
	assert(task->signal != MP_TASK_SIG_STOP);
	assert(task->process->stopping == YES);
	live = 1;
}

int main(void) {
	mp_process_spec_t spec = { .name = "app", .data = &shared, .onEvent = notify };
	mp_process_spec_t fspec = { .name = "alien" };
	mp_task_handler_t *hdl = &kernel.tasks;
	mp_task_t *task;

	memset(&kernel, 0, sizeof(kernel));
	memset(&foreign, 0, sizeof(foreign));
	memset(&app, 0, sizeof(app));
	memset(&alien, 0, sizeof(alien));

	mp_task_init(&kernel, hdl);
	assert(!mp_task_create(hdl, "early", system_task, NULL, 0));
	mp_process_boot(&kernel);
	assert(!mp_process_current());
	assert(mp_process_init(&kernel, &app, &spec));
	assert(opened == 1);
	assert(!mp_process_init(&kernel, &app, &spec));
	assert(mp_task_create(hdl, "system", system_task, NULL, 0));
	assert(!mp_task_create_in(hdl, NULL, "missing", child, NULL, 0));
	task = mp_task_create_in(hdl, &app, "parent", parent, NULL, 0);
	assert(task && !mp_process_fini(&app));
	mp_task_tick(hdl);
	assert(app.tasks == 1 && !kernel.systemProcess.tasks && !seen);
	mp_test_clock(1);
	mp_task_tick(hdl);
	assert(!app.tasks && seen == 1 && !mp_process_current());
	assert(mp_process_fini(&app));
	assert(closed == 1);
	assert(!mp_task_create_in(hdl, &app, "closed", child, NULL, 0));
	assert(mp_process_init(&kernel, &app, &spec));
	assert(opened == 2);

	mp_task_init(&foreign, &foreign.tasks);
	mp_process_boot(&foreign);
	assert(mp_process_init(&foreign, &alien, &fspec));
	assert(!mp_task_create_in(hdl, &alien, "foreign", child, NULL, 0));
	assert(!mp_process_attach(&alien, &kernel));

	assert(mp_task_create_in(hdl, &app, "live", live_run, NULL, 0));
	mp_task_tick(hdl);
	assert(live == 1 && app.tasks == 1 && stopping == 1);
	assert(!mp_task_create_in(hdl, &app, "late", child, NULL, 0));
	assert(!mp_process_fini(&app));
	mp_task_tick(hdl);
	assert(live == 2 && !app.tasks);
	assert(mp_process_fini(&app));
	assert(closed == 2);

	assert(mp_process_init(&kernel, &app, &spec));
	assert(mp_task_create_in(hdl, &app, "reused", child, &local, MP_TASK_FOREVER));
	mp_task_flush(hdl);
	assert(!app.tasks && !hdl->usedNumber);
	mp_task_fini(hdl);
	mp_process_shutdown(&kernel);
	assert(!kernel.processes.first && !app.kernel && !kernel.systemProcess.kernel);
	mp_process_shutdown(&foreign);
	return(0);
}
