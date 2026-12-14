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
#include <domain/domain.h>

#ifdef SUPPORT_COMMON_DOMAIN

mp_ret_t mp_domain_init(mp_domain_t *domain, const char *name, unsigned long rights) {
	if(!domain || !name || !name[0])
		return(FALSE);

	mp_task_cpu_lock();
	if(domain->active == YES || domain->refs) {
		mp_task_cpu_unlock();
		return(FALSE);
	}
	domain->name = name;
	domain->rights = rights;
	domain->refs = 0;
	domain->active = YES;
	mp_task_cpu_unlock();
	return(TRUE);
}

mp_ret_t mp_domain_acquire(mp_domain_t *domain) {
	if(!domain)
		return(FALSE);

	mp_task_cpu_lock();
	if(domain->active != YES || domain->refs == ~0U) {
		mp_task_cpu_unlock();
		return(FALSE);
	}
	domain->refs++;
	mp_task_cpu_unlock();
	return(TRUE);
}

void mp_domain_release(mp_domain_t *domain) {
	if(!domain)
		return;

	mp_task_cpu_lock();
	if(domain->active == YES && domain->refs)
		domain->refs--;
	mp_task_cpu_unlock();
}

mp_ret_t mp_domain_fini(mp_kernel_t *kernel, mp_domain_t *domain) {
	if(!domain)
		return(FALSE);

	mp_task_cpu_lock();
	if(domain->active != YES || domain->refs) {
		mp_task_cpu_unlock();
		return(FALSE);
	}
	domain->active = NO;
	domain->name = NULL;
	domain->rights = 0;
	/* Hold refs saturated until owned memory is released, so init cannot
	 * reuse this domain while teardown is still walking the pool. */
	domain->refs = ~0U;
	mp_task_cpu_unlock();

#if defined(SUPPORT_COMMON_MEM) && defined(SUPPORT_COMMON_PROCESS)
	mp_mem_release_owner(kernel, domain);
#else
	(void)kernel;
#endif

	mp_task_cpu_lock();
	domain->refs = 0;
	mp_task_cpu_unlock();
	return(TRUE);
}

#endif
