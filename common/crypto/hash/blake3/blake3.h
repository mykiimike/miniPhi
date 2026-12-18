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

#ifdef SUPPORT_COMMON_CRYPTO_HASH_BLAKE3

#ifndef _HAVE_MP_COMMON_BLAKE3_H
	#define _HAVE_MP_COMMON_BLAKE3_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonBlake3
	 * @{
	 *
	 * BLAKE3 (BLAKE3 spec, 18 January 2020), streaming Merkle tree.
	 * The caller owns the context. It is not a member of the hash
	 * dispatcher: a tree stack of 54 chaining values would inflate every
	 * hash context. Include this header after <mp.h>.
	 *
	 * MP_CRYPTO_BLAKE3_MAX_DEPTH is 54. 2^54 chunks of 1024 bytes is 2^64
	 * bytes, so the stack covers every length the 64-bit counter can name.
	 * The reservation is sizeof(mp_crypto_blake3_t), also
	 * MP_CRYPTO_BLAKE3_CTX_BYTES. Share arrays exist only when
	 * MP_CRYPTO_SCA is set; a normal build does not carry them. One-shot
	 * calls reserve a context on the stack. For small task stacks use the
	 * streaming API with caller-owned storage outside the stack.
	 * No streaming input or output buffer may overlap the context.
	 *
	 * final and final_at write an XOF and then wipe the context. A later
	 * update or final returns FALSE and writes nothing. Seek is an output
	 * offset in that one call, not a second squeeze.
	 */

	#define MP_CRYPTO_BLAKE3_OUT 32
	#define MP_CRYPTO_BLAKE3_BLOCK 64
	#define MP_CRYPTO_BLAKE3_CHUNK 1024
	#define MP_CRYPTO_BLAKE3_KEY 32
	/** Chaining values kept for the incremental tree. 2^54 * 1024 = 2^64. */
	#define MP_CRYPTO_BLAKE3_MAX_DEPTH 54
	/** Bytes of the public CV stack inside the context. */
	#define MP_CRYPTO_BLAKE3_STACK_BYTES (MP_CRYPTO_BLAKE3_MAX_DEPTH * MP_CRYPTO_BLAKE3_OUT)

	typedef struct mp_crypto_blake3_s mp_crypto_blake3_t;

	struct mp_crypto_blake3_s {
		uint32_t cv[8];
		uint32_t key[8];
		/** Left siblings not yet merged. stack_len is the live count. */
		uint32_t stack[MP_CRYPTO_BLAKE3_MAX_DEPTH][8];
		uint64_t chunk_counter;
		/** Mode flags only. Chunk and root flags are applied per compression. */
		uint32_t flags;
		uint8_t block[MP_CRYPTO_BLAKE3_BLOCK];
		uint8_t block_len;
		uint8_t blocks_compressed;
		uint8_t stack_len;
		/**
		 * 1 when the context must not be used. Set when init is refused
		 * and after a successful final. update and final then return FALSE
		 * and leave the output untouched.
		 */
		uint8_t dead;

	#ifdef MP_CRYPTO_SCA
		/** Masked mode: chunk chaining value, Boolean shares. */
		uint32_t sh_cv[8][2];
		/** Masked mode: key or IV, Boolean shares. Not stored in key[]. */
		uint32_t sh_key[8][2];
		/** Masked mode: pending block, Boolean shares. */
		uint32_t sh_block[16][2];
		/** Masked mode: tree stack, Boolean shares. The clear stack is unused. */
		uint32_t sh_stack[MP_CRYPTO_BLAKE3_MAX_DEPTH][8][2];
		/** 1 when the share fields hold the chaining value and the tree. */
		uint8_t masked;
	#endif
	};

	/** Bytes the caller reserves for one context in this build. */
	#define MP_CRYPTO_BLAKE3_CTX_BYTES sizeof(mp_crypto_blake3_t)
	#ifdef MP_CRYPTO_SCA
		/** Bytes of the shared CV stack. Present only in a protected build. */
		#define MP_CRYPTO_BLAKE3_SHARE_STACK_BYTES (MP_CRYPTO_BLAKE3_MAX_DEPTH * 8u * 2u * 4u)
	#endif

	/** Unkeyed, public input. FALSE when ctx is NULL. */
	mp_ret_t mp_crypto_blake3_init(mp_crypto_blake3_t *ctx);
	/**
	 * Key of exactly MP_CRYPTO_BLAKE3_KEY bytes, or keylen 0 for the
	 * unkeyed digest (key may be NULL). Any other length, or a NULL key
	 * with a non-zero length, wipes the context, marks it dead, and
	 * returns FALSE. Under MP_CRYPTO_SCA a real key is split a byte at a
	 * time and is not copied into key[]. FALSE, context dead and holding
	 * no key, when that split has no entropy. There is no plain fallback.
	 */
	mp_ret_t mp_crypto_blake3_init_key(mp_crypto_blake3_t *ctx, const void *key, unsigned int keylen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Key already split into two Boolean shares, only read. Both
		 * pointers are required when keylen is not 0. A raw key uses
		 * mp_crypto_blake3_init_key(). keylen 0 is the public unkeyed
		 * digest, not the secret mode. A missing share does not fall
		 * back to one half.
		 */
		mp_ret_t mp_crypto_blake3_init_key_shares(mp_crypto_blake3_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen);
		/**
		 * Unkeyed digest whose chaining value is shared from the start.
		 * The domain matches mp_crypto_blake3_init() (no key flag).
		 * FALSE, context wiped and dead, when the generator has no
		 * entropy. There is no plain fallback.
		 */
		mp_ret_t mp_crypto_blake3_init_secret(mp_crypto_blake3_t *ctx);
	#endif
	/**
	 * Derive-key mode. context is a public domain string, not a key.
	 * The material is then fed with update(), or update_secret() when
	 * the hasher is masked. Under MP_CRYPTO_SCA the context string is
	 * hashed in the clear (it is public) and the material hasher is
	 * masked. FALSE, and the caller's context is dead, when context is
	 * missing for a non-zero length or that mask has no entropy. There
	 * is no unmasked material hasher in that case.
	 */
	mp_ret_t mp_crypto_blake3_init_derive(mp_crypto_blake3_t *ctx, const void *context, unsigned int context_len);
	/**
	 * FALSE, context unchanged, when the context is dead, data is NULL
	 * and size is not 0, the input overlaps the context, or a masked context has no entropy. TRUE
	 * otherwise. The bytes are public. A secret message uses
	 * mp_crypto_blake3_update_secret(). A length that would pass 2^64-1
	 * bytes kills the context and returns FALSE.
	 */
	mp_ret_t mp_crypto_blake3_update(mp_crypto_blake3_t *ctx, const void *data, unsigned int size);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Both shares of a message on a masked context. in0 and in1 are
		 * required when size is not 0. FALSE, context unchanged, when the
		 * generator has no entropy. FALSE and the context is wiped when
		 * it is not masked, a share pointer is missing, or a share overlaps
		 * the context.
		 */
		mp_ret_t mp_crypto_blake3_update_shares(mp_crypto_blake3_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/** Secret message bytes. Masked inside; data is not modified. Same failure rule as update_shares. */
		mp_ret_t mp_crypto_blake3_update_secret(mp_crypto_blake3_t *ctx, const void *data, unsigned int size);
	#endif
	/**
	 * XOF of out_len bytes at offset 0. out_len 0 consumes the context
	 * and out may be NULL. FALSE, output and context unchanged, when the
	 * context is dead, out is NULL while out_len is not 0, out overlaps
	 * the context, or a masked context has no entropy. On success the
	 * context is wiped and stays dead. A masked digest is recombined
	 * here because this buffer is handed back to the caller.
	 */
	mp_ret_t mp_crypto_blake3_final(mp_crypto_blake3_t *ctx, uint8_t *out, unsigned int out_len);
	/** Same as final, writing out_len bytes starting at seek. */
	mp_ret_t mp_crypto_blake3_final_at(mp_crypto_blake3_t *ctx, uint64_t seek, uint8_t *out, unsigned int out_len);
	#ifdef MP_CRYPTO_SCA
		/**
		 * XOF into two shares. out0[i] ^ out1[i] is output byte i.
		 * Both buffers are required when out_len is not 0, must not
		 * overlap each other, and must not overlap the context. This
		 * call does not recombine. FALSE and nothing is written when the
		 * context is dead or the generator has no entropy: the context
		 * is left as it is. FALSE and the context is wiped when it is
		 * not masked, either buffer is missing, or the buffers overlap.
		 * On success the context is wiped and stays dead.
		 */
		mp_ret_t mp_crypto_blake3_final_shares(mp_crypto_blake3_t *ctx, uint8_t *out0, uint8_t *out1, unsigned int out_len);
		/** Same as final_shares, starting at seek. */
		mp_ret_t mp_crypto_blake3_final_at_shares(mp_crypto_blake3_t *ctx, uint64_t seek, uint8_t *out0, uint8_t *out1, unsigned int out_len);
	#endif
	/**
	 * One shot, unkeyed. FALSE, out untouched, when out is missing for a
	 * non-zero length, data is missing for a non-zero size, or the
	 * counter would wrap.
	 */
	mp_ret_t mp_crypto_blake3(const void *data, unsigned int size, uint8_t *out, unsigned int out_len);
	/** One shot, keyed, with public message data. The key is MP_CRYPTO_BLAKE3_KEY bytes. */
	mp_ret_t mp_crypto_blake3_keyed(const void *key, const void *data, unsigned int size, uint8_t *out, unsigned int out_len);
	/** One shot derive-key. context is public; MP_CRYPTO_SCA masks the material on input. */
	mp_ret_t mp_crypto_blake3_derive(const void *context, unsigned int context_len, const void *material, unsigned int material_len, uint8_t *out, unsigned int out_len);

	/** @} */

#endif
#endif
