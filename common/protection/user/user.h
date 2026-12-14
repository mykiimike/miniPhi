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

#ifndef _HAVE_MP_COMMON_USER_H
	#define _HAVE_MP_COMMON_USER_H

	#ifdef SUPPORT_COMMON_USER

	/**
	 * One identity. The caller owns a zero-initialized struct. name and
	 * rights stay as given until disable. active is YES after init, NO
	 * after disable.
	 */
	typedef struct mp_user_s mp_user_t;

	struct mp_user_s {
		const char *name;
		unsigned long rights;
#ifdef SUPPORT_COMMON_PROCESS
		unsigned int refs;
#endif
		mp_bool_t active;
	};

	/** Open a zeroed or disabled user. A disabled identity cannot be reused
	 * until all processes that still refer to it have closed. */
	mp_ret_t mp_user_init(mp_user_t *user, const char *name, unsigned long rights);
	/** Revoke the identity. Access then denies this user. A missing user is left unchanged. */
	void mp_user_disable(mp_user_t *user);

	#endif

#endif
