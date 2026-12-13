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
#ifdef SUPPORT_COMMON_CRYPTO_CT

#ifndef _HAVE_MP_COMMON_CRYPTO_CT_H
	#define _HAVE_MP_COMMON_CRYPTO_CT_H

	#include <stddef.h>
	#include <stdint.h>

	/**
	 * @defgroup mpCommonCryptoCt Constant time
	 * @{
	 *
	 * Every helper takes and returns plain words: a bit is 0 or 1, a mask
	 * is 0 or all ones. None branches, none indexes memory with its
	 * operands, none multiplies or divides. The C source is not the proof:
	 * the compiled code of each target is what the host lint reads.
	 */

	/**
	 * A word the optimiser cannot see through. GCC and Clang turn a mask
	 * they can prove is 0 or ~0 back into a branch; this stops them.
	 */
#ifdef MP_CT_TAINT
	/* Host taint build (config/cttaint.js): MemorySanitizer treats an asm
	 * output as initialised, so the barrier carries the secret's shadow over. */
	#include <sanitizer/msan_interface.h>

	static inline uint32_t mp_ct_barrier(uint32_t x) {
		uint32_t r = x;

		__msan_unpoison(&r, sizeof(r));
		__asm__ volatile("" : "+r"(r));
		__msan_copy_shadow(&r, &x, sizeof(r));
		return(r);
	}
#else
	static inline uint32_t mp_ct_barrier(uint32_t x) {
		__asm__ volatile("" : "+r"(x));
		return(x);
	}
#endif

	/** Both halves of a 64-bit word, each through mp_ct_barrier(). */
	static inline uint64_t mp_ct_barrier64(uint64_t x) {
		uint32_t lo = mp_ct_barrier((uint32_t)x);
		uint32_t hi = mp_ct_barrier((uint32_t)(x >> 32));

		return(((uint64_t)hi << 32) | lo);
	}

	/** Little-endian 32 bits at p. p need not be aligned. */
	static inline uint32_t mp_ct_load32(const uint8_t *p) {
		return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
	}

	static inline void mp_ct_store32(uint8_t *p, uint32_t w) {
		p[0] = (uint8_t)w;
		p[1] = (uint8_t)(w >> 8);
		p[2] = (uint8_t)(w >> 16);
		p[3] = (uint8_t)(w >> 24);
	}

	/**
	 * A secret-derived value the protocol publishes: a tag check, a
	 * rejection decision, a signature field. No code in the firmware; the
	 * taint build stops tracking it, so every declassification is visible
	 * at its call site.
	 */
	static inline uint32_t mp_ct_public(uint32_t x) {
#ifdef MP_CT_TAINT
		__msan_unpoison(&x, sizeof(x));
#endif
		return(x);
	}

	static inline void mp_ct_public_mem(const void *p, size_t size) {
#ifdef MP_CT_TAINT
		__msan_unpoison(p, size);
#else
		(void)p;
		(void)size;
#endif
	}

	/** 0 or 0xFFFFFFFF from the low bit of bit */
	static inline uint32_t mp_ct_mask(uint32_t bit) {
		/* the outer barrier hides that the mask is 0 or ~0: GCC 16 on rv32imc branched on it otherwise */
		return(mp_ct_barrier(0u - (mp_ct_barrier(bit) & 1u)));
	}

	/** 1 when x is 0 */
	static inline uint32_t mp_ct_is_zero(uint32_t x) {
		return((~x & (x - 1u)) >> 31);
	}

	/** 1 when a != b */
	static inline uint32_t mp_ct_neq(uint32_t a, uint32_t b) {
		uint32_t d = a ^ b;

		return((d | (0u - d)) >> 31);
	}

	/** 1 when a == b */
	static inline uint32_t mp_ct_eq(uint32_t a, uint32_t b) {
		return(1u ^ mp_ct_neq(a, b));
	}

	/** 1 when a < b, unsigned, from the borrow of a - b */
	static inline uint32_t mp_ct_lt(uint32_t a, uint32_t b) {
		return((a ^ ((a ^ b) | ((a - b) ^ b))) >> 31);
	}

	/** 1 when a >= b, unsigned */
	static inline uint32_t mp_ct_ge(uint32_t a, uint32_t b) {
		return(1u ^ mp_ct_lt(a, b));
	}

	/** a when mask is all ones, b when it is 0 */
	static inline uint32_t mp_ct_select(uint32_t mask, uint32_t a, uint32_t b) {
		return(b ^ (mask & (a ^ b)));
	}

	/** dst = src when bit is 1, unchanged when 0; every byte is written */
	static inline void mp_ct_cmov(void *dst, const void *src, size_t size, uint32_t bit) {
		uint8_t *d = dst;
		const uint8_t *s = src;
		uint8_t m = (uint8_t)mp_ct_mask(bit);
		size_t i;

		for(i = 0; i < size; i++)
			d[i] ^= (uint8_t)(m & (d[i] ^ s[i]));
	}

	/**
	 * a * b, all 64 bits. A series whose long multiply ends early on small
	 * operands (Cortex-M3 UMULL, SMULL) declares mulVartime and gets four
	 * 16 x 16 products, each a single-cycle MUL. The barriers stop the
	 * compiler from fusing them back into one long multiply.
	 */
	static inline uint64_t mp_ct_mul(uint32_t a, uint32_t b) {
	#if defined(MP_ARCH_MUL_VARTIME) && MP_ARCH_MUL_VARTIME
		uint32_t al = a & 0xFFFFu, ah = a >> 16;
		uint32_t bl = b & 0xFFFFu, bh = b >> 16;
		uint32_t ll = mp_ct_barrier(al * bl);
		uint32_t lh = mp_ct_barrier(al * bh);
		uint32_t hl = mp_ct_barrier(ah * bl);
		uint32_t hh = mp_ct_barrier(ah * bh);
		uint32_t mid = (ll >> 16) + (lh & 0xFFFFu) + (hl & 0xFFFFu);
		uint32_t lo = (ll & 0xFFFFu) | (mid << 16);
		uint32_t hi = hh + (lh >> 16) + (hl >> 16) + (mid >> 16);

		return(((uint64_t)hi << 32) | lo);
	#else
		return((uint64_t)a * b);
	#endif
	}

	/** a * b signed, through mp_ct_mul and a masked correction of the high word */
	static inline int64_t mp_ct_muls(int32_t a, int32_t b) {
	#if defined(MP_ARCH_MUL_VARTIME) && MP_ARCH_MUL_VARTIME
		uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
		uint64_t p = mp_ct_mul(ua, ub);
		uint32_t hi = (uint32_t)(p >> 32);

		hi -= (mp_ct_mask(ua >> 31) & ub) + (mp_ct_mask(ub >> 31) & ua);
		return((int64_t)(((uint64_t)hi << 32) | (uint32_t)p));
	#else
		return((int64_t)a * b);
	#endif
	}

	/** 1 when the buffers differ; reads every byte of both */
	static inline uint32_t mp_ct_memneq(const void *a, const void *b, size_t size) {
		const volatile uint8_t *x = a;
		const volatile uint8_t *y = b;
		uint32_t d = 0;
		size_t i;

		for(i = 0; i < size; i++)
			d |= (uint32_t)(x[i] ^ y[i]);
		return(mp_ct_neq(d, 0));
	}

	/** @} */

	void mp_crypto_wipe(void *p, size_t size);

#endif
#endif
