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
#ifdef SUPPORT_COMMON_CRYPTO_LOCK

#ifndef _HAVE_MP_COMMON_CRYPTO_LOCK_H
	#define _HAVE_MP_COMMON_CRYPTO_LOCK_H

	/**
	 * @defgroup mpCommonCryptoLock
	 * @{
	 */

	/**
	 * One holder at a time for the asymmetric scratch. Recursive: a public
	 * operation may call another, and RSA key generation calls the prime test.
	 * An interrupt must not call this. The holder runs at MP_CRYPTO_LOCK_CEILING,
	 * so a task above that still runs. A caller whose own priority is already
	 * above it is outside that contract: one notice, and that call uses the
	 * kernel ceiling. With more than one core the owner is the task. The
	 * cooperative and priority schedulers do not preempt, so the boost is
	 * nothing there and the callback itself keeps the core.
	 */
	#ifndef MP_CRYPTO_LOCK_CEILING
		#define MP_CRYPTO_LOCK_CEILING MP_TASK_CEILING_KERNEL
	#endif

	typedef mp_task_lock_t mp_crypto_lock_t;

	/**
	 * One workspace of a pool. owner is the task, or the core outside a
	 * callback; depth counts the recursive takes of that owner.
	 */
	typedef struct {
		void *owner;
		unsigned int depth;
	} mp_crypto_slot_t;

	/**
	 * N workspaces of one resource. A caller holds at most one slot of a
	 * pool; a second take by the same owner returns that slot. With every
	 * slot held by others, a caller on another core waits. On one core the
	 * ceiling already keeps every other crypto caller off the core, so
	 * there is no wait to make. Pools are taken in a fixed order (module,
	 * curve, bignum, RNG, HSM, engine) so two cores cannot hold them crosswise.
	 */
	typedef struct {
		mp_crypto_slot_t *slot;
		unsigned int count;
	} mp_crypto_pool_t;

	/** Static storage for a pool of n slots. n is at least 1. */
	#define MP_CRYPTO_POOL(name, n) \
		static mp_crypto_slot_t name##_slots[(n)]; \
		static mp_crypto_pool_t name = { name##_slots, (n) }

	/** @} */

	mp_crypto_lock_t mp_crypto_lock(void);
	void mp_crypto_unlock(mp_crypto_lock_t key);

	/**
	 * Takes a slot of pool at the crypto ceiling and stores its index in
	 * *index. Never fails: a full pool on another core is waited on.
	 */
	mp_crypto_lock_t mp_crypto_pool_take(mp_crypto_pool_t *pool, unsigned int *index);
	void mp_crypto_pool_give(mp_crypto_pool_t *pool, unsigned int index, mp_crypto_lock_t key);
	/** The slot this caller holds in pool, or -1. */
	int mp_crypto_pool_mine(const mp_crypto_pool_t *pool);

	/** The hardware engines of the arch. Innermost: nothing inside takes a pool. */
	mp_crypto_lock_t mp_crypto_engine_lock(void);
	void mp_crypto_engine_unlock(mp_crypto_lock_t key);

#endif
#endif
