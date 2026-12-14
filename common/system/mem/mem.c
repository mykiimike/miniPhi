/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2014  Michael VERGOZ                                      *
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

#ifdef SUPPORT_COMMON_MEM

#ifdef MP_COMMON_MEM_USE_MALLOC
	#include <stdlib.h>
#endif

#ifndef MP_CPUS
	#define MP_CPUS 1
#endif

#ifndef MP_COMMON_MEM_USE_MALLOC
	/** linear allocation tab, word typed so chunks keep the alignment of their struct */
	static unsigned long __line[(MP_MEM_SIZE + sizeof(unsigned long) - 1) / sizeof(unsigned long)];
#else
	static unsigned char *__line = NULL;
#endif

static mp_mem_chunk_t *__mem_free = NULL;
static int __mem_allocated = 0;
static int __mem_total = 0;
static int __mem_peak = 0;
static int __mem_corrupt = 0;

/* 0 until mp_mem_rekey() draws one from the RNG */
static unsigned long __mem_key = 0;

#define _MP_MEM_CANARY(chunk, state, key) ((state) ^ (key) ^ (unsigned long)(uintptr_t)(chunk))
#define _MP_MEM_NEXT(value, key) ((value) ^ (uintptr_t)(key))

/*
 * Interrupt masking keeps a handler of this core out. With more than one
 * core the kernel lock also holds the others out. On a port whose
 * MP_INTERRUPT_SAFE already takes that lock the extra take nests.
 */
#if MP_CPUS > 1
	#define _MP_MEM_SMP_BEGIN mp_task_cpu_lock();
	#define _MP_MEM_SMP_END   mp_task_cpu_unlock();
#else
	#define _MP_MEM_SMP_BEGIN
	#define _MP_MEM_SMP_END
#endif

#define _MP_MEM_LOCK_BEGIN \
	_MP_MEM_SMP_BEGIN \
	MP_INTERRUPT_SAFE_BEGIN

#define _MP_MEM_LOCK_END \
	MP_INTERRUPT_SAFE_END \
	_MP_MEM_SMP_END

/**
@defgroup mpCommonMem Memory allocator

@ingroup mpCommon

@brief Fixed-size chunk allocator

@version 1.1.0

@author @htmlonly &copy; @endhtmlonly 2014
Michael Vergoz <mv@verman.fr>

@date 03 Feb 2015

The pool is cut into chunks of @ref MP_MEM_CHUNK bytes (50 by default)
out of @ref MP_MEM_SIZE bytes (1024 by default). Every allocation takes
one chunk whatever its size, so there is no fragmentation. Allocation and
release are interrupt safe. Chunk addresses stay put for the life of the
pool. Each chunk also carries its canary and its free-list link, so the
pool yields @ref MP_MEM_CHUNKS = MP_MEM_SIZE / sizeof(mp_mem_chunk_t)
chunks, fewer than MP_MEM_SIZE / MP_MEM_CHUNK. A handed-out pointer is
aligned for a word, not for a wider type.

The pool is a static array in RAM, or one malloc() block when
@ref MP_COMMON_MEM_USE_MALLOC is defined.

A canary after the data of each chunk says whether it is handed out or
free. mp_mem_free() refuses a pointer outside the pool or inside a
chunk, a chunk already free and a chunk whose canary was overwritten by
a write past its data. mp_mem_alloc() refuses a free chunk that was
written over, or whose next pointer leads out of the pool.

Canaries are mixed with the chunk address, so one copied from another
chunk does not pass, and with a key; the next pointer of a free chunk
is masked with the same key. The key is 0 at boot: with
@ref SUPPORT_COMMON_CRYPTO_RNG the RNG task calls mp_mem_rekey() once
seeded, which draws a secret key and rewrites every chunk with it, so a
write that forges a canary has to guess it.

With @ref SUPPORT_COMMON_PROCESS a handed-out chunk may carry an owner.
mp_mem_alloc_owned() records that owner in the word the free list uses
while the chunk is free. mp_mem_free() then refuses an owned chunk, and
mp_mem_free_owned() refuses a chunk of another owner. Those owned calls
return NULL or FALSE on a NULL owner, a size out of range, an empty pool
or a foreign free, and they do not panic. A legacy mp_mem_free() of an
owned chunk is a misuse and panics, like the other corruption paths.

mp_mem_state() reports the chunks handed out, the pool size, the high
water mark since the last erase and how many corruptions were caught.

<strong>@ref SUPPORT_COMMON_MEM must be defined to use this module</strong>
@{
*/

/* the chunk ptr points at, NULL when it is no chunk of the pool */
static mp_mem_chunk_t *_mp_mem_chunk(void *ptr) {
	unsigned char *base = (unsigned char *)__line;
	unsigned char *p = ptr;
	unsigned long offset;

	if(__mem_total == 0 || p < base || p >= base + MP_MEM_CHUNKS * sizeof(mp_mem_chunk_t))
		return(NULL);
	offset = (unsigned long)(p - base);
	if(offset % sizeof(mp_mem_chunk_t) != 0)
		return(NULL);
	return((mp_mem_chunk_t *)p);
}

#ifdef SUPPORT_COMMON_PROCESS
static const void *_mp_mem_owner(mp_mem_chunk_t *chunk) {
	return(chunk->owner);
}
#endif

/**
  * take one free chunk
  * @param kernel The kernel context
  * @param size Bytes needed, up to MP_MEM_CHUNK
  * @param quiet YES returns NULL without panic on a bad size or an empty pool
  * @return A zeroed chunk, NULL when the request can not be served
  */
#ifdef SUPPORT_COMMON_PROCESS
static void *_mp_mem_take(mp_kernel_t *kernel, int size, mp_bool_t quiet, const void *owner) {
#else
static void *_mp_mem_take(mp_kernel_t *kernel, int size, mp_bool_t quiet) {
#endif
	mp_mem_chunk_t *chunk;
	mp_bool_t corrupted = NO;

	if(size < 0 || size > MP_MEM_CHUNK) {
		if(quiet == NO) {
			mp_kernel_panic(kernel, KPANIC_MEM_SIZE);
			mp_printk("Memory: %d bytes asked, chunks hold %d", size, MP_MEM_CHUNK);
		}
		return(NULL);
	}

	/* pop chunk, interrupt handlers allocate too */
	_MP_MEM_LOCK_BEGIN
	chunk = __mem_free;
	if(chunk) {
		mp_mem_chunk_t *next = (mp_mem_chunk_t *)_MP_MEM_NEXT(chunk->next, __mem_key);

		if(chunk->canary != _MP_MEM_CANARY(chunk, MEM_CANARY_FREE, __mem_key) ||
				(next && !_mp_mem_chunk(next))) {
			/* its next pointer can not be trusted: give up the free list */
			__mem_free = NULL;
			chunk = NULL;
			corrupted = YES;
			__mem_corrupt++;
		}
		else {
			__mem_free = next;
			chunk->canary = _MP_MEM_CANARY(chunk, MEM_CANARY_USED, __mem_key);
			#ifdef SUPPORT_COMMON_PROCESS
				chunk->owner = owner;
			#else
				chunk->next = 0;
			#endif
			__mem_allocated++;
			if(__mem_allocated > __mem_peak)
				__mem_peak = __mem_allocated;
		}
	}
	_MP_MEM_LOCK_END

	if(corrupted == YES) {
		if(quiet == NO) {
			mp_kernel_panic(kernel, KPANIC_MEM_CORRUPT);
			mp_printk("Memory: a free chunk was written over");
		}
		return(NULL);
	}

	if(!chunk) {
		if(quiet == NO) {
			mp_kernel_panic(kernel, KPANIC_MEM_OOM);
			mp_printk("Memory: pool empty, increase MP_MEM_SIZE");
		}
		return(NULL);
	}

	memset(chunk->data, 0, sizeof(chunk->data));

	return((void *)chunk);
}

/**
  * HEAP memory chunk allocation
  * @param kernel The kernel context
  * @param size Bytes needed, up to MP_MEM_CHUNK
  * @return A zeroed chunk, NULL when size is out of range, the pool is empty or corrupted
  */
void *mp_mem_alloc(mp_kernel_t *kernel, int size) {
#ifdef SUPPORT_COMMON_PROCESS
	return(_mp_mem_take(kernel, size, NO, NULL));
#else
	return(_mp_mem_take(kernel, size, NO));
#endif
}

/**
  * free HEAP memory chunk
  * @param kernel The kernel context
  * @param ptr Pointer from mp_mem_alloc(), NULL is ignored
  *
  * Panics on a pointer out of the pool, a double free, a write past the
  * chunk or an owned chunk. Use mp_mem_free_owned() for a chunk from
  * mp_mem_alloc_owned().
  */
void mp_mem_free(mp_kernel_t *kernel, void *ptr) {
	mp_mem_chunk_t *chunk;
	unsigned long state;
	int index;
#ifdef SUPPORT_COMMON_PROCESS
	mp_bool_t owned = NO;
#endif

	if(!ptr)
		return;

	chunk = _mp_mem_chunk(ptr);
	if(!chunk) {
		_MP_MEM_LOCK_BEGIN
		__mem_corrupt++;
		_MP_MEM_LOCK_END
		mp_kernel_panic(kernel, KPANIC_MEM_CORRUPT);
		mp_printk("Memory: freeing a pointer out of the pool");
		return;
	}
	index = (int)(chunk - (mp_mem_chunk_t *)__line);

	/* the canary unmixed: MEM_CANARY_USED, MEM_CANARY_FREE or garbage */
	_MP_MEM_LOCK_BEGIN
	state = _MP_MEM_CANARY(chunk, chunk->canary, __mem_key);
#ifdef SUPPORT_COMMON_PROCESS
	if(state == MEM_CANARY_USED && _mp_mem_owner(chunk)) {
		owned = YES;
		__mem_corrupt++;
	}
	else
#endif
	if(state == MEM_CANARY_USED) {
		chunk->canary = _MP_MEM_CANARY(chunk, MEM_CANARY_FREE, __mem_key);
		chunk->next = _MP_MEM_NEXT((uintptr_t)__mem_free, __mem_key);
		__mem_free = chunk;
		__mem_allocated--;
	}
	else
		__mem_corrupt++;
	_MP_MEM_LOCK_END

#ifdef SUPPORT_COMMON_PROCESS
	if(owned == YES) {
		mp_kernel_panic(kernel, KPANIC_MEM_CORRUPT);
		mp_printk("Memory: chunk %d is owned, use mp_mem_free_owned()", index);
		return;
	}
#endif

	if(state == MEM_CANARY_FREE) {
		mp_kernel_panic(kernel, KPANIC_MEM_CORRUPT);
		mp_printk("Memory: chunk %d freed twice", index);
	}
	else if(state != MEM_CANARY_USED) {
		mp_kernel_panic(kernel, KPANIC_MEM_CORRUPT);
		mp_printk("Memory: chunk %d written past its %d bytes", index, MP_MEM_CHUNK);
	}
}

void mp_mem_state(mp_mem_state_t *state) {
	if(!state)
		return;

	_MP_MEM_LOCK_BEGIN
	state->used = __mem_allocated;
	state->total = __mem_total;
	state->peak = __mem_peak;
	state->corruptions = __mem_corrupt;
	_MP_MEM_LOCK_END
}

/**
  * erase HEAP memory
  *
  * Every chunk goes back to the free list: the pointers handed out before
  * are no longer valid.
  *
  * @param kernel The kernel context
  * @return TRUE or FALSE
  */
mp_ret_t mp_mem_erase(mp_kernel_t *kernel) {
	mp_mem_chunk_t *chunk;
	int a;

	_MP_MEM_LOCK_BEGIN
	__mem_free = NULL;
	__mem_allocated = 0;
	__mem_total = 0;
	__mem_peak = 0;
	__mem_corrupt = 0;
	_MP_MEM_LOCK_END

#ifdef MP_COMMON_MEM_USE_MALLOC
	if(!__line)
		__line = malloc(MP_MEM_SIZE);
	if(!__line) {
		mp_printk("Can not allocate %d using malloc()", MP_MEM_SIZE);
		mp_kernel_panic(kernel, KPANIC_MEM_OOM);
		return(FALSE);
	}
#else
	(void)kernel;
#endif

	memset(__line, 0, MP_MEM_SIZE);

	/* chained back to front so the list starts with the first chunk */
	chunk = (mp_mem_chunk_t *)__line;
	_MP_MEM_LOCK_BEGIN
	for(a=MP_MEM_CHUNKS-1; a>=0; a--) {
		chunk[a].canary = _MP_MEM_CANARY(&chunk[a], MEM_CANARY_FREE, __mem_key);
		chunk[a].next = _MP_MEM_NEXT((uintptr_t)__mem_free, __mem_key);
		__mem_free = &chunk[a];
	}
	__mem_total = MP_MEM_CHUNKS;
	_MP_MEM_LOCK_END

	return(TRUE);
}

/**
  * draw a new canary key from the RNG
  *
  * Every chunk, handed out or free, is rewritten with the new key in one
  * critical section. A chunk whose canary was already bad keeps it, and
  * the next free or alloc of it panics as before.
  *
  * @param kernel The kernel context
  * @return TRUE once rekeyed; FALSE without RNG, before it is seeded or before mp_mem_erase()
  */
mp_ret_t mp_mem_rekey(mp_kernel_t *kernel) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	mp_mem_chunk_t *chunk = (mp_mem_chunk_t *)__line;
	unsigned long key, old, state;
	int a, bad = 0;

	if(__mem_total == 0)
		return(FALSE);

	do {
		if(mp_crypto_rng_bytes(&key, sizeof(key)) != TRUE)
			return(FALSE);
	} while(key == __mem_key);

	_MP_MEM_LOCK_BEGIN
	old = __mem_key;
	for(a=0; a<__mem_total; a++) {
		state = _MP_MEM_CANARY(&chunk[a], chunk[a].canary, old);
		if(state == MEM_CANARY_USED)
			chunk[a].canary = _MP_MEM_CANARY(&chunk[a], MEM_CANARY_USED, key);
		else if(state == MEM_CANARY_FREE) {
			chunk[a].canary = _MP_MEM_CANARY(&chunk[a], MEM_CANARY_FREE, key);
			chunk[a].next = _MP_MEM_NEXT(_MP_MEM_NEXT(chunk[a].next, old), key);
		}
		else
			bad++;
	}
	__mem_corrupt += bad;
	__mem_key = key;
	_MP_MEM_LOCK_END

	key = 0;
	old = 0;

	if(bad) {
		mp_kernel_panic(kernel, KPANIC_MEM_CORRUPT);
		mp_printk("Memory: %d chunks found corrupted while rekeying", bad);
	}
	return(TRUE);
#else
	(void)kernel;
	return(FALSE);
#endif
}

#ifdef SUPPORT_COMMON_PROCESS

/**
  * HEAP memory chunk allocation tagged with an owner
  * @param kernel The kernel context
  * @param size Bytes needed, up to MP_MEM_CHUNK
  * @param owner Non-NULL owner of the chunk
  * @return A zeroed chunk, or NULL when owner is NULL, size is out of range, the pool is empty or corrupted
  */
void *mp_mem_alloc_owned(mp_kernel_t *kernel, int size, const void *owner) {
	if(!owner)
		return(NULL);

	return(_mp_mem_take(kernel, size, YES, owner));
}

/**
  * free a chunk handed out to owner
  * @param kernel The kernel context
  * @param ptr Pointer from mp_mem_alloc_owned()
  * @param owner Owner passed to mp_mem_alloc_owned()
  * @return TRUE when the chunk went back to the pool, FALSE otherwise
  */
mp_ret_t mp_mem_free_owned(mp_kernel_t *kernel, void *ptr, const void *owner) {
	mp_mem_chunk_t *chunk;
	unsigned long state;
	mp_bool_t released = NO;

	(void)kernel;

	if(!ptr || !owner)
		return(FALSE);

	chunk = _mp_mem_chunk(ptr);
	if(!chunk)
		return(FALSE);

	_MP_MEM_LOCK_BEGIN
	state = _MP_MEM_CANARY(chunk, chunk->canary, __mem_key);
	if(state == MEM_CANARY_USED && _mp_mem_owner(chunk) == owner) {
		chunk->canary = _MP_MEM_CANARY(chunk, MEM_CANARY_FREE, __mem_key);
		chunk->next = _MP_MEM_NEXT((uintptr_t)__mem_free, __mem_key);
		__mem_free = chunk;
		__mem_allocated--;
		released = YES;
	}
	_MP_MEM_LOCK_END

	return(released == YES ? TRUE : FALSE);
}

/**
  * free every chunk tagged with owner
  * @param kernel The kernel context
  * @param owner Owner whose chunks go back to the pool, NULL is ignored
  */
void mp_mem_release_owner(mp_kernel_t *kernel, const void *owner) {
	mp_mem_chunk_t *chunk;
	unsigned long state;
	int a;

	(void)kernel;

	if(!owner)
		return;

	chunk = (mp_mem_chunk_t *)__line;
	_MP_MEM_LOCK_BEGIN
	if(__mem_total == 0 || !chunk) {
		_MP_MEM_LOCK_END
		return;
	}
	for(a=0; a<__mem_total; a++) {
		state = _MP_MEM_CANARY(&chunk[a], chunk[a].canary, __mem_key);
		if(state == MEM_CANARY_USED && _mp_mem_owner(&chunk[a]) == owner) {
			chunk[a].canary = _MP_MEM_CANARY(&chunk[a], MEM_CANARY_FREE, __mem_key);
			chunk[a].next = _MP_MEM_NEXT((uintptr_t)__mem_free, __mem_key);
			__mem_free = &chunk[a];
			__mem_allocated--;
		}
	}
	_MP_MEM_LOCK_END
}

#endif

/**@}*/

#endif
