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

/* Scoped allocations use the same fixed pool as legacy system buffers. */
#include <mp.h>

#ifdef SUPPORT_COMMON_MEM
static void *_mp_process_alloc(int size, const void *owner) {
	mp_process_t *process = mp_process_current();
	void *ptr = NULL;

	if(!process || !process->kernel || !owner || size <= 0)
		return(NULL);
	mp_task_cpu_lock();
	if(!process->stopping
#ifdef SUPPORT_COMMON_USER
			&& (!process->spec.user || process->spec.user->active)
#endif
			)
		ptr = mp_mem_alloc_owned(process->kernel, size, owner);
	mp_task_cpu_unlock();
	return(ptr);
}

void *mp_task_alloc(int size) {
	return(_mp_process_alloc(size, mp_task_current()));
}

void *mp_process_alloc(int size) {
	return(_mp_process_alloc(size, mp_process_current()));
}

#ifdef SUPPORT_COMMON_DOMAIN
void *mp_domain_alloc(int size) {
	return(_mp_process_alloc(size, mp_domain_current()));
}
#endif

mp_ret_t mp_free(void *ptr) {
	mp_task_t *task = mp_task_current();
	mp_process_t *process;
	mp_kernel_t *kernel;
	mp_ret_t freed = FALSE;

	if(!ptr || !task || !task->process)
		return(FALSE);
	process = task->process;
	kernel = process->kernel;
	if(!kernel)
		return(FALSE);

	/* Keep the chunk from being reallocated between scope checks. */
	mp_task_cpu_lock();
	if(task->process == process && process->kernel == kernel) {
		freed = mp_mem_free_owned(kernel, ptr, task);
		if(!freed)
			freed = mp_mem_free_owned(kernel, ptr, process);
#ifdef SUPPORT_COMMON_DOMAIN
		if(!freed && !process->stopping)
			freed = mp_mem_free_owned(kernel, ptr, process->spec.domain);
#endif
	}
	mp_task_cpu_unlock();
	return(freed);
}
#endif
