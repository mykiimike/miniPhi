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
#include <access/access.h>

#ifdef SUPPORT_COMMON_ACCESS

unsigned long mp_access_rights(const mp_domain_t *domain, const struct mp_user_s *user, unsigned long limit) {
	unsigned long rights = 0;

	if(!domain)
		return(0);

	mp_task_cpu_lock();
	if(domain->active == YES) {
		rights = domain->rights & limit;
#ifdef SUPPORT_COMMON_USER
		if(user) {
			if(user->active == YES)
				rights &= user->rights;
			else
				rights = 0;
		}
#else
		if(user)
			rights = 0;
#endif
	}
	mp_task_cpu_unlock();
	return(rights);
}

#endif
