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

#if defined(SUPPORT_COMMON_CRYPTO_CT) && !defined(_MP_COMMON_CRYPTO_CT_C)
#define _MP_COMMON_CRYPTO_CT_C

/**
@defgroup mpCommonCryptoCt Constant time

@ingroup mpCommon

@brief Shared constant-time helpers and the secret wipe

ct.h holds the branchless word helpers. mp_crypto_wipe() is the one way a
module clears a secret: a plain memset() on a buffer that is not read
again is a dead store, and GCC drops it at -O2.

@{
*/

/**
 * @brief Clear a secret
 *
 * The empty asm reads the pointer and clobbers memory, so the compiler
 * must assume the zeros are observed and keeps the stores, inlined or not.
 *
 * @param[out] p Buffer, may be NULL when size is 0
 * @param[in] size Bytes
 */
void mp_crypto_wipe(void *p, size_t size) {
	if(!p || !size)
		return;
	memset(p, 0, size);
	__asm__ volatile("" : : "r"(p) : "memory");
}

/**@}*/

#endif
