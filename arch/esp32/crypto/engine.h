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

#ifndef _HAVE_ESP32_CRYPTO_ENGINE_H
	#define _HAVE_ESP32_CRYPTO_ENGINE_H

	#include <string.h>

	/*
	 * Every module that reaches these engines requires LOCK and CT except HSM,
	 * which takes no lock; the fallbacks keep it building. The engine lock is
	 * the innermost one: nothing below it draws randomness or takes a pool. The wipe is the
	 * same barrier as mp_crypto_wipe when CT is absent.
	 */
	static inline void mp_arch_crypto_wipe(void *p, size_t size) {
	#ifdef SUPPORT_COMMON_CRYPTO_CT
		mp_crypto_wipe(p, size);
	#else
		if(!p || !size)
			return;
		memset(p, 0, size);
		__asm__ volatile("" : : "r"(p) : "memory");
	#endif
	}

	static inline unsigned char mp_arch_crypto_lock(void) {
	#ifdef SUPPORT_COMMON_CRYPTO_LOCK
		return((unsigned char)mp_crypto_engine_lock());
	#else
		return(0);
	#endif
	}

	static inline void mp_arch_crypto_unlock(unsigned char key) {
	#ifdef SUPPORT_COMMON_CRYPTO_LOCK
		mp_crypto_engine_unlock((mp_crypto_lock_t)key);
	#else
		(void)key;
	#endif
	}

#endif
