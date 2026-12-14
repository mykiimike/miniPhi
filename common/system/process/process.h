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

#ifndef _HAVE_MP_PROCESS_H
	#define _HAVE_MP_PROCESS_H

	typedef struct mp_process_s mp_process_t;
	typedef enum {
		MP_PROCESS_OPENED,
		MP_PROCESS_STOPPING,
		MP_PROCESS_CLOSED,
	} mp_process_event_t;

	/* Called synchronously outside the scheduler lock. The controller serializes
	 * lifecycle calls. Do not re-enter them or free the object from a callback. */
	typedef void (*mp_process_event_fn_t)(mp_process_t *process, mp_process_event_t event);

	/* Copied on init. The name, identity, domain and data are borrowed until
	 * fini. A NULL user represents a service, never an anonymous login. */
	typedef struct {
		const char *name;
		void *data;
		mp_process_event_fn_t onEvent;
	#ifdef SUPPORT_COMMON_DOMAIN
		mp_domain_t *domain;
	#endif
	#ifdef SUPPORT_COMMON_USER
		mp_user_t *user;
	#endif
	#ifdef SUPPORT_COMMON_ACCESS
		unsigned long rights;
	#endif
	} mp_process_spec_t;

	struct mp_process_s {
		mp_list_item_t item;
		mp_kernel_t *kernel;
		mp_process_spec_t spec;
		unsigned int tasks;
		mp_bool_t stopping;
	};

	/* Boot and shutdown, before tasks start and after they have retired. */
	void mp_process_boot(mp_kernel_t *kernel);
	void mp_process_shutdown(mp_kernel_t *kernel);

	/* Zero the object before first use. Only the system controller creates
	 * processes. stop revokes rights and requests cooperative task shutdown.
	 * fini refuses a live task: retry after the scheduler has retired it. */
	mp_ret_t mp_process_init(mp_kernel_t *kernel, mp_process_t *process, const mp_process_spec_t *spec);
	mp_ret_t mp_process_stop(mp_process_t *process);
	mp_ret_t mp_process_fini(mp_process_t *process);
	mp_process_t *mp_process_current(void);

	/* Scheduler only, with the CPU lock held. */
	mp_ret_t mp_process_attach(mp_process_t *process, mp_kernel_t *kernel);
	void mp_process_detach(mp_process_t *process);

	#ifdef SUPPORT_COMMON_DOMAIN
	mp_domain_t *mp_domain_current(void);
	#endif
	#ifdef SUPPORT_COMMON_USER
	mp_user_t *mp_user_current(void);
	#endif
	#ifdef SUPPORT_COMMON_ACCESS
	/* All requested bits must be present. Outside a task, deny. A required
	 * mask of 0 denies too: a check with nothing to require is refused. */
	mp_bool_t mp_access_check(unsigned long required);
	#endif

	#ifdef SUPPORT_COMMON_MEM
	/* Each allocation takes one MEM chunk. Task context only, never from an ISR.
	 * Ownership controls reclamation, not raw pointer access. */
	void *mp_task_alloc(int size);
	void *mp_process_alloc(int size);
	#ifdef SUPPORT_COMMON_DOMAIN
	void *mp_domain_alloc(int size);
	#endif
	mp_ret_t mp_free(void *ptr);
	#endif

#endif
