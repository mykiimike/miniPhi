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
#include <user/user.h>

#ifdef SUPPORT_COMMON_USER

mp_ret_t mp_user_init(mp_user_t *user, const char *name, unsigned long rights) {
	if(!user || !name || !name[0])
		return(FALSE);
	mp_task_cpu_lock();
	if(user->active == YES
#ifdef SUPPORT_COMMON_PROCESS
			|| user->refs
#endif
			) {
		mp_task_cpu_unlock();
		return(FALSE);
	}
	user->name = name;
	user->rights = rights;
#ifdef SUPPORT_COMMON_PROCESS
	user->refs = 0;
#endif
	user->active = YES;
	mp_task_cpu_unlock();
	return(TRUE);
}

void mp_user_disable(mp_user_t *user) {
	if(!user)
		return;
	mp_task_cpu_lock();
	user->active = NO;
	mp_task_cpu_unlock();
}

#endif
