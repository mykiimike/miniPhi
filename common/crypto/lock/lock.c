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

#ifdef SUPPORT_COMMON_CRYPTO_LOCK

/**
@defgroup mpCommonCryptoLock Crypto lock

@ingroup mpCommon

@brief Workspace pools for the asymmetric modules

Each module keeps N copies of its scratch behind a pool; a caller holds
one copy until it gives it back, and waits on another core when all are
held. Pools nest in a fixed order: module, curve, bignum, RNG, HSM, engine.
mp_crypto_lock() is the legacy global lock, a pool of one, outermost.
Everything below about the ceiling holds for every pool. It is recursive. An interrupt must not take it:
the lock spins, and the holder runs at MP_CRYPTO_LOCK_CEILING. A task
above that is not a crypto caller. One notice, and that call is held at
the kernel ceiling instead. With more than one core the owner is the
task, and the words sit under a cpu mutex that is not held for the
operation. The cooperative and priority schedulers never preempt, so
the boost compiles to nothing and the callback keeps the core until it
returns. A task above the ceiling that calls in on top of a same-core
holder does not return: this scheduler nests that task on the holder's
stack, and the holder cannot resume underneath it.

@{
*/

#include "lock.h"

/* Once per boot. A task above the ceiling is a configuration error. */
static volatile int _mp_crypto_above;

/* The configured ceiling, or the kernel ceiling when this caller's base
 * priority is already above it. No task can sit above the kernel ceiling. */
static unsigned char _mp_crypto_ceiling(void) {
	mp_task_t *task;
	unsigned char ceiling;

	ceiling = MP_CRYPTO_LOCK_CEILING;
	if(ceiling >= MP_TASK_PRIORITIES)
		ceiling = (unsigned char)(MP_TASK_PRIORITIES - 1);
	if(ceiling >= MP_TASK_CEILING_KERNEL)
		return(MP_TASK_CEILING_KERNEL);
	task = mp_task_current();
	if(!task || task->priority <= ceiling)
		return(ceiling);
	if(!__atomic_exchange_n(&_mp_crypto_above, 1, __ATOMIC_RELAXED))
		mp_printk("crypto lock: task above the ceiling\n");
	return(MP_TASK_CEILING_KERNEL);
}

/* The global lock and the engines are pools of one. */
MP_CRYPTO_POOL(_mp_crypto_global, 1);
MP_CRYPTO_POOL(_mp_crypto_engine, 1);

/* A call from outside a callback belongs to this core, not to a task. */
static char _mp_crypto_idle[MP_CPUS];

static void *_mp_crypto_self(void) {
	mp_task_t *task;

	task = mp_task_current();
	if(task)
		return(task);
#if MP_CPUS > 1
	return(&_mp_crypto_idle[mp_cpu_id()]);
#else
	return(&_mp_crypto_idle[0]);
#endif
}

/* The slot this owner holds, else a free one, else -1. */
static int _mp_crypto_pick(const mp_crypto_pool_t *pool, void *me) {
	unsigned int i;
	int free;

	free = -1;
	for(i = 0; i < pool->count; i++) {
		if(pool->slot[i].depth && pool->slot[i].owner == me)
			return((int)i);
		if(!pool->slot[i].depth && free < 0)
			free = (int)i;
	}
	return(free);
}

static void _mp_crypto_hold(mp_crypto_slot_t *slot, void *me) {
	if(slot->depth++ == 0)
		__atomic_store_n(&slot->owner, me, __ATOMIC_RELAXED);
}

int mp_crypto_pool_mine(const mp_crypto_pool_t *pool) {
	unsigned int i;
	void *me;

	if(!pool)
		return(-1);
	me = _mp_crypto_self();
	for(i = 0; i < pool->count; i++) {
		if(__atomic_load_n(&pool->slot[i].owner, __ATOMIC_RELAXED) == me)
			return((int)i);
	}
	return(-1);
}

#if MP_CPUS > 1
/* Owner and depth only. Not held across the operation. */
static mp_cpu_mutex_t _mp_crypto_gate = MP_CPU_MUTEX_INIT;

/* The other core is the one making progress. Every few tries, let a task
 * above the ceiling run on this core. Coop has no pend: the spin is enough,
 * because a callback there is not interrupted. */
static void _mp_crypto_wait(unsigned n) {
#if MP_TASK_SCHEDULER == MP_TASK_SCHED_PREEMPT
	if((n & 15u) == 0u)
		mp_task_pend();
#else
	(void)n;
#endif
}

mp_crypto_lock_t mp_crypto_pool_take(mp_crypto_pool_t *pool, unsigned int *index) {
	void *me;
	mp_crypto_lock_t key;
	unsigned n;
	int i;

	me = _mp_crypto_self();
	/* Before the claim. A task at or below the ceiling must not start
	 * on this core and then wait for us: it would sit on our stack. */
	key = mp_task_boost(_mp_crypto_ceiling());
	n = 0;
	for(;;) {
		mp_cpu_mutex_take(&_mp_crypto_gate);
		i = _mp_crypto_pick(pool, me);
		if(i >= 0) {
			_mp_crypto_hold(&pool->slot[i], me);
			mp_cpu_mutex_give(&_mp_crypto_gate);
			*index = (unsigned int)i;
			return(key);
		}
		mp_cpu_mutex_give(&_mp_crypto_gate);
		_mp_crypto_wait(n++);
	}
}

void mp_crypto_pool_give(mp_crypto_pool_t *pool, unsigned int index, mp_crypto_lock_t key) {
	mp_crypto_slot_t *slot;

	mp_cpu_mutex_take(&_mp_crypto_gate);
	if(index < pool->count) {
		slot = &pool->slot[index];
		if(slot->depth && --slot->depth == 0)
			__atomic_store_n(&slot->owner, NULL, __ATOMIC_RELAXED);
	}
	mp_cpu_mutex_give(&_mp_crypto_gate);
	/* The boost is still up across the give, so a task at or below the
	 * ceiling cannot start and take a boost this restore would wipe.
	 * Another core restores its own running priority. */
	mp_task_unboost(key);
}
#else
mp_crypto_lock_t mp_crypto_pool_take(mp_crypto_pool_t *pool, unsigned int *index) {
	mp_crypto_lock_t key;
	void *me;
	int i;

	me = _mp_crypto_self();
	key = mp_task_lock(_mp_crypto_ceiling());
	i = _mp_crypto_pick(pool, me);
	/* Full on one core: the caller is above the ceiling and the holder
	 * sits under it on this stack, so waiting cannot end. It shares slot 0
	 * as the single lock always did; that task is a configuration error. */
	if(i < 0) {
		pool->slot[0].depth++;
		*index = 0;
		return(key);
	}
	_mp_crypto_hold(&pool->slot[i], me);
	*index = (unsigned int)i;
	return(key);
}

void mp_crypto_pool_give(mp_crypto_pool_t *pool, unsigned int index, mp_crypto_lock_t key) {
	mp_crypto_slot_t *slot;

	if(index < pool->count) {
		slot = &pool->slot[index];
		if(slot->depth && --slot->depth == 0)
			__atomic_store_n(&slot->owner, NULL, __ATOMIC_RELAXED);
	}
	mp_task_unlock(key);
}
#endif

mp_crypto_lock_t mp_crypto_lock(void) {
	unsigned int index;

	return(mp_crypto_pool_take(&_mp_crypto_global, &index));
}

void mp_crypto_unlock(mp_crypto_lock_t key) {
	mp_crypto_pool_give(&_mp_crypto_global, 0, key);
}

mp_crypto_lock_t mp_crypto_engine_lock(void) {
	unsigned int index;

	return(mp_crypto_pool_take(&_mp_crypto_engine, &index));
}

void mp_crypto_engine_unlock(mp_crypto_lock_t key) {
	mp_crypto_pool_give(&_mp_crypto_engine, 0, key);
}

/**@}*/

#endif
