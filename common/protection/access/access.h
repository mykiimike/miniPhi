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

#ifndef _HAVE_MP_COMMON_ACCESS_H
	#define _HAVE_MP_COMMON_ACCESS_H

	#ifdef SUPPORT_COMMON_ACCESS

	/** Permission to set a persistent configuration value. */
	#define MP_RIGHT_KFLASH_WRITE (1UL << 0)

	#include <domain/domain.h>

	#ifdef SUPPORT_COMMON_USER
		#include <user/user.h>
	#else
		struct mp_user_s;
	#endif

	/**
	 * Effective rights: domain maximum, optional user rights, and the
	 * process mask, intersected. A missing or closed domain returns 0.
	 * user NULL is a service and adds no restriction. A disabled user
	 * returns 0. When USER is off, a non-NULL user pointer denies.
	 */
	unsigned long mp_access_rights(const mp_domain_t *domain, const struct mp_user_s *user, unsigned long limit);

	#endif

#endif
