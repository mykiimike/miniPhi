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

#include <mp.h>

mp_process_t *mp_process_current(void) {
	mp_task_t *task = mp_task_current();
	return(task ? task->process : NULL);
}

/* Boot and the state machine run outside a task. An untracked nested
 * callback must not acquire the system identity. Never call from an ISR. */
static mp_bool_t _mp_process_controller(mp_kernel_t *kernel) {
	return(!mp_task_running() || mp_process_current() == &kernel->systemProcess);
}

static void _mp_process_event(mp_process_t *process, mp_process_event_t event) {
	if(process->spec.onEvent)
		process->spec.onEvent(process, event);
}

mp_ret_t mp_process_init(mp_kernel_t *kernel, mp_process_t *process, const mp_process_spec_t *spec) {
	if(!kernel || !process || !spec || !spec->name || !spec->name[0] ||
			!_mp_process_controller(kernel))
		return(FALSE);

	mp_task_cpu_lock();
	if(process->kernel)
		goto refused;
#ifdef SUPPORT_COMMON_USER
	if(spec->user && (!spec->user->active || spec->user->refs == ~0U))
		goto refused;
#endif
#ifdef SUPPORT_COMMON_DOMAIN
	if(!mp_domain_acquire(spec->domain))
		goto refused;
#endif
#ifdef SUPPORT_COMMON_USER
	if(spec->user)
		spec->user->refs++;
#endif
	process->kernel = kernel;
	process->spec = *spec;
	process->tasks = 0;
	process->stopping = NO;
	mp_list_add_last(&kernel->processes, &process->item, process);
	mp_task_cpu_unlock();
	_mp_process_event(process, MP_PROCESS_OPENED);
	return(TRUE);

refused:
	mp_task_cpu_unlock();
	return(FALSE);
}

mp_ret_t mp_process_attach(mp_process_t *process, mp_kernel_t *kernel) {
	if(!kernel || !process || process->kernel != kernel || process->stopping ||
			(process != mp_process_current() && !_mp_process_controller(kernel)))
		return(FALSE);
#ifdef SUPPORT_COMMON_USER
	if(process->spec.user && !process->spec.user->active)
		return(FALSE);
#endif
	process->tasks++;
	return(TRUE);
}

void mp_process_detach(mp_process_t *process) {
	if(!process || !process->tasks)
		return;
	process->tasks--;
}

mp_ret_t mp_process_stop(mp_process_t *process) {
	mp_list_item_t *item;
	mp_kernel_t *kernel;

	if(!process)
		return(FALSE);
	mp_task_cpu_lock();
	kernel = process->kernel;
	if(!kernel || process == &kernel->systemProcess || process->stopping ||
			(process != mp_process_current() && !_mp_process_controller(kernel))) {
		mp_task_cpu_unlock();
		return(FALSE);
	}
	process->stopping = YES;
	/* A callback already executing gets its STOP at retirement. */
	for(item = kernel->tasks.usedList.first; item; item = item->next) {
		mp_task_t *task = item->user;
		if(task->process == process && task->cpu < 0 && task->signal != MP_TASK_SIG_DEAD) {
			task->delay = 0;
			mp_task_signal(task, MP_TASK_SIG_STOP);
		}
	}
	mp_task_cpu_unlock();
	_mp_process_event(process, MP_PROCESS_STOPPING);
	return(TRUE);
}

static mp_ret_t _mp_process_close(mp_process_t *process, mp_bool_t shutdown) {
	mp_kernel_t *kernel;

	if(!process)
		return(FALSE);

	mp_task_cpu_lock();
	kernel = process->kernel;
	if(!kernel || process->tasks || !_mp_process_controller(kernel) ||
			(!shutdown && process == &kernel->systemProcess)) {
		mp_task_cpu_unlock();
		return(FALSE);
	}
	mp_list_remove(&kernel->processes, &process->item);
	process->kernel = NULL;
	mp_task_cpu_unlock();
	_mp_process_event(process, MP_PROCESS_CLOSED);
#ifdef SUPPORT_COMMON_MEM
	mp_mem_release_owner(kernel, process);
#endif
#ifdef SUPPORT_COMMON_DOMAIN
	mp_domain_release(process->spec.domain);
#endif
#ifdef SUPPORT_COMMON_USER
	if(process->spec.user) {
		mp_task_cpu_lock();
		if(process->spec.user->refs)
			process->spec.user->refs--;
		mp_task_cpu_unlock();
	}
#endif
	memset(process, 0, sizeof(*process));
	return(TRUE);
}

mp_ret_t mp_process_fini(mp_process_t *process) {
	return(process && _mp_process_close(process, NO));
}

void mp_process_boot(mp_kernel_t *kernel) {
	mp_process_spec_t spec = { .name = "kernel" };

	if(!kernel)
		return;

	mp_list_init(&kernel->processes);
	memset(&kernel->systemProcess, 0, sizeof(kernel->systemProcess));
#ifdef SUPPORT_COMMON_DOMAIN
	memset(&kernel->systemDomain, 0, sizeof(kernel->systemDomain));
	mp_domain_init(&kernel->systemDomain, "system", ~0UL);
	spec.domain = &kernel->systemDomain;
#endif
#ifdef SUPPORT_COMMON_ACCESS
	spec.rights = ~0UL;
#endif
	mp_process_init(kernel, &kernel->systemProcess, &spec);
}

void mp_process_shutdown(mp_kernel_t *kernel) {
	if(!kernel)
		return;
	while(kernel->processes.last) {
		if(!_mp_process_close(kernel->processes.last->user, YES))
			return;
	}
#ifdef SUPPORT_COMMON_DOMAIN
	mp_domain_fini(kernel, &kernel->systemDomain);
#endif
}

#ifdef SUPPORT_COMMON_DOMAIN
mp_domain_t *mp_domain_current(void) {
	mp_process_t *process = mp_process_current();
	return(process ? process->spec.domain : NULL);
}
#endif

#ifdef SUPPORT_COMMON_USER
mp_user_t *mp_user_current(void) {
	mp_process_t *process = mp_process_current();
	return(process ? process->spec.user : NULL);
}
#endif

#ifdef SUPPORT_COMMON_ACCESS
mp_bool_t mp_access_check(unsigned long required) {
	mp_process_t *process = mp_process_current();
	unsigned long rights = 0;
	const struct mp_user_s *user = NULL;

	if(!process || !required)
		return(NO);
#ifdef SUPPORT_COMMON_USER
	user = process->spec.user;
#endif
	mp_task_cpu_lock();
	if(!process->stopping)
		rights = mp_access_rights(process->spec.domain, user, process->spec.rights);
	mp_task_cpu_unlock();
	return((rights & required) == required);
}
#endif
