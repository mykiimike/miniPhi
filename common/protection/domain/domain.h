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

#ifndef _HAVE_MP_COMMON_DOMAIN_H
	#define _HAVE_MP_COMMON_DOMAIN_H

	#ifdef SUPPORT_COMMON_DOMAIN

	/**
	 * One protection domain. The caller owns a zero-initialized struct.
	 * name is kept, not copied. rights is the maximum mask. refs counts
	 * attached processes. active is YES between init and fini.
	 */
	typedef struct mp_domain_s mp_domain_t;

	struct mp_domain_s {
		const char *name;
		unsigned long rights;
		unsigned int refs;
		mp_bool_t active;
	};

	/** Open a zeroed or closed domain. FALSE when domain or name is missing, name is empty, the domain is already active, or a previous life still holds refs. */
	mp_ret_t mp_domain_init(mp_domain_t *domain, const char *name, unsigned long rights);
	/** Attach one process. FALSE when the domain is missing, closed, or the refcount is full. */
	mp_ret_t mp_domain_acquire(mp_domain_t *domain);
	/** Detach one process. A closed domain, or a domain with no attachment, is left unchanged. */
	void mp_domain_release(mp_domain_t *domain);
	/**
	 * Close the domain. FALSE when it is missing, already closed, or still
	 * attached. With MEM and PROCESS, releases allocations whose owner is
	 * the domain after the close and after the kernel lock is dropped.
	 */
	mp_ret_t mp_domain_fini(mp_kernel_t *kernel, mp_domain_t *domain);

	#endif

#endif
