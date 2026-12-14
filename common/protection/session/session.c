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
#include <session/session.h>

#ifdef SUPPORT_COMMON_SESSION

mp_ret_t mp_session_open(mp_kernel_t *kernel, mp_session_t *session,
		const mp_process_spec_t *spec, const char *source, const char *remote) {
	if(!kernel || !session || !spec || !source || !source[0])
		return(FALSE);
	if(session->process.kernel || session->source)
		return(FALSE);
#ifdef SUPPORT_COMMON_USER
	if(!spec->user)
		return(FALSE);
#endif

	session->source = source;
	session->remote = remote;
	if(mp_process_init(kernel, &session->process, spec))
		return(TRUE);
	session->source = NULL;
	session->remote = NULL;
	return(FALSE);
}

mp_ret_t mp_session_revoke(mp_session_t *session) {
	if(!session)
		return(FALSE);
	return(mp_process_stop(&session->process));
}

mp_ret_t mp_session_close(mp_session_t *session) {
	if(!session)
		return(FALSE);
	mp_session_revoke(session);
	if(!mp_process_fini(&session->process))
		return(FALSE);
	session->source = NULL;
	session->remote = NULL;
	return(TRUE);
}

#endif
