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

#ifndef _HAVE_MP_COMMON_SESSION_H
	#define _HAVE_MP_COMMON_SESSION_H

	#ifdef SUPPORT_COMMON_SESSION

	#include <process/process.h>

	/**
	 * One peer process. The caller owns a zero-initialized struct and the
	 * source and remote strings. The session does not own a second task
	 * list or a second heap.
	 */
	typedef struct mp_session_s mp_session_t;

	struct mp_session_s {
		mp_process_t process;
		const char *source;
		const char *remote;
	};

	/**
	 * Open a session. source must be a non-empty label. remote may be NULL
	 * for a local peer. With USER, spec.user is required. A NULL user is a
	 * service only when USER is off. Never switch an existing process to a
	 * new identity: close it and open a fresh session. Failed open leaves
	 * the session unused.
	 */
	mp_ret_t mp_session_open(mp_kernel_t *kernel, mp_session_t *session,
		const mp_process_spec_t *spec, const char *source, const char *remote);
	/** Stop accepting work immediately. Tasks finish cooperatively. */
	mp_ret_t mp_session_revoke(mp_session_t *session);
	/**
	 * Revoke, then fini. FALSE while tasks are still attached; the owner
	 * must keep storage alive and retry after a scheduler pass.
	 */
	mp_ret_t mp_session_close(mp_session_t *session);

	#endif

#endif
