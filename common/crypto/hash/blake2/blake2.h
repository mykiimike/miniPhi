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

/* Either module define pulls in both. Older trees say BLAKE2S. */
#if defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S) && !defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2)
	#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#endif
#if defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && !defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)
	#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S
#endif

/*
 * The catalog name is CRYPTO_HASH_BLAKE2. The accelerator key stays BLAKE2,
 * so the macro is MP_ARCH_BLAKE2.
 * That block is unkeyed BLAKE2s-256 only. There is no BLAKE2b accelerator.
 * The sources keep the BLAKE2S name so the block cannot be taken for b.
 */
#if defined(MP_ARCH_BLAKE2) && !defined(MP_ARCH_BLAKE2S)
	#define MP_ARCH_BLAKE2S 1
#endif

/* 0 drops BLAKE2b. Argon2 needs it. Default on when the board does not say. */
#ifndef MP_CRYPTO_BLAKE2B
	#define MP_CRYPTO_BLAKE2B 1
#endif

#ifdef SUPPORT_COMMON_CRYPTO_HASH_BLAKE2

#ifndef _HAVE_MP_COMMON_BLAKE2_H
	#define _HAVE_MP_COMMON_BLAKE2_H
	#define _HAVE_MP_COMMON_BLAKE2S_H

	#include <stdint.h>

	#ifdef MP_ARCH_BLAKE2S
		#include <arch/blake2s.h>
	#endif

	/**
	 * @defgroup mpCommonBlake2
	 * @{
	 */

	#define MP_CRYPTO_BLAKE2S_SIZE 32
	#define MP_CRYPTO_BLAKE2S_BLOCK 64
	#define MP_CRYPTO_BLAKE2S_KEY 32

	typedef struct mp_crypto_blake2s_s mp_crypto_blake2s_t;

	struct mp_crypto_blake2s_s {
		uint32_t state[8];

		/** bytes compressed so far, not counting what is still in block */
		uint64_t count;

		uint8_t block[MP_CRYPTO_BLAKE2S_BLOCK];
		uint8_t used;

		/**
		 * 1 when the context must not be used. Set when the key is rejected
		 * and after a successful final. update and final then return FALSE
		 * and leave the digest untouched. mp_crypto_blake2s_init() clears it.
		 */
		uint8_t dead;

	#ifdef MP_CRYPTO_SCA
		/** keyed mode: chaining value, Boolean shares */
		uint32_t sh_state[8][2];
		/** keyed mode: pending block, Boolean shares. The key block lives here. */
		uint32_t sh_block[16][2];
		/** 1 when sh_state and sh_block hold the keyed digest */
		uint8_t keyed;
	#endif

	#ifdef MP_ARCH_BLAKE2S
		mp_bool_t onHardware;
		mp_arch_blake2s_t hw;
	#endif
	};

	void mp_crypto_blake2s_init(mp_crypto_blake2s_t *ctx);
	/**
	 * keylen 0 is the unkeyed digest (key may be NULL). A NULL key with a
	 * non-zero length, or a length above MP_CRYPTO_BLAKE2S_KEY, is refused:
	 * the context is wiped and dead, and this returns FALSE. Also FALSE when
	 * MP_CRYPTO_SCA is on, a key is set, and the mask generator has no
	 * entropy: the context then holds no key.
	 */
	mp_ret_t mp_crypto_blake2s_init_key(mp_crypto_blake2s_t *ctx, const void *key, unsigned int keylen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Key already split into two Boolean shares, only read. Both pointers
		 * are required when keylen is not 0. A raw key uses
		 * mp_crypto_blake2s_init_key(). keylen 0 is the unkeyed digest.
		 */
		mp_ret_t mp_crypto_blake2s_init_key_shares(mp_crypto_blake2s_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen);
	#endif
	/**
	 * FALSE when the context is dead, data is NULL and size is not 0, or a
	 * keyed context has no entropy. The context is left unchanged in those
	 * cases. TRUE otherwise. The bytes are public. A secret message uses
	 * mp_crypto_blake2s_update_secret().
	 */
	mp_ret_t mp_crypto_blake2s_update(mp_crypto_blake2s_t *ctx, const void *data, unsigned int size);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Both shares of a message on a keyed context. in0 and in1 are required
		 * when size is not 0. FALSE, context unchanged, when the generator has
		 * no entropy. FALSE and the context is wiped when it is not keyed or
		 * a share pointer is missing.
		 */
		mp_ret_t mp_crypto_blake2s_update_shares(mp_crypto_blake2s_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/** Secret message bytes. Masked inside; data is not modified. Same failure rule as update_shares. */
		mp_ret_t mp_crypto_blake2s_update_secret(mp_crypto_blake2s_t *ctx, const void *data, unsigned int size);
	#endif
	/**
	 * FALSE without writing when ctx is missing or dead, digest is NULL or
	 * overlaps ctx, the counter would wrap, or a keyed context has no entropy.
	 * A missing or overlapping digest leaves the context usable.
	 * The digest of a successful keyed call is recombined
	 * here because it is the MAC handed back to the caller. TRUE otherwise.
	 * On success the context is wiped and stays dead, so a later update or
	 * final returns FALSE and does not write another digest.
	 */
	mp_ret_t mp_crypto_blake2s_final(mp_crypto_blake2s_t *ctx, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);
	#ifdef MP_CRYPTO_SCA
		/**
		 * End a keyed digest into two shares. out0[i] ^ out1[i] is digest byte i.
		 * Both buffers are required and must not overlap each other or ctx;
		 * this call does not recombine. FALSE without writing when ctx is
		 * missing or dead, an output overlaps ctx, or entropy is unavailable. FALSE
		 * and the context is wiped when it is not keyed, either buffer is
		 * missing, or the buffers overlap. On success the context is wiped
		 * and stays dead.
		 */
		mp_ret_t mp_crypto_blake2s_final_shares(mp_crypto_blake2s_t *ctx, uint8_t out0[MP_CRYPTO_BLAKE2S_SIZE], uint8_t out1[MP_CRYPTO_BLAKE2S_SIZE]);
	#endif
	/**
	 * One shot. FALSE, digest left untouched, when digest is missing, data is
	 * missing for a non-zero size, or the 64-bit length would wrap.
	 */
	mp_ret_t mp_crypto_blake2s(const void *data, unsigned int size, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);

	#if defined(SUPPORT_COMMON_CRYPTO_SELFTEST) && defined(MP_ARCH_BLAKE2S)
		/** software digest for the self-test; the accelerator stays off */
		void mp_crypto_blake2s_soft_init(mp_crypto_blake2s_t *ctx);
	#endif

	/* an arch with a BLAKE2s accelerator provides these; init returns NO when the block is busy or off, and the context then runs in software. Keyed digests do not call them. Not used for BLAKE2b. */
	#ifdef MP_ARCH_BLAKE2S
		mp_bool_t mp_arch_blake2s_init(mp_arch_blake2s_t *hw);
		void mp_arch_blake2s_update(mp_arch_blake2s_t *hw, const uint8_t *data, unsigned int size);
		void mp_arch_blake2s_final(mp_arch_blake2s_t *hw, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);
	#endif

	#if MP_CRYPTO_BLAKE2B

	#define MP_CRYPTO_BLAKE2B_SIZE 64
	#define MP_CRYPTO_BLAKE2B_BLOCK 128
	#define MP_CRYPTO_BLAKE2B_KEY 64
	#define MP_CRYPTO_BLAKE2B_OUT_MIN 1
	#define MP_CRYPTO_BLAKE2B_OUT_MAX 64

	typedef struct mp_crypto_blake2b_s mp_crypto_blake2b_t;

	/**
	 * Software BLAKE2b (RFC 7693). outlen is the digest-length parameter of
	 * the domain, not a truncation of a 64-byte digest. There is no
	 * accelerator. Under MP_CRYPTO_SCA a key, or mp_crypto_blake2b_init_secret(),
	 * keeps the chaining value and the block as Boolean shares. The plain
	 * mp_crypto_blake2b_init() stays public input only. It is not a masked
	 * path for an arbitrary hash caller such as HMAC.
	 */
	struct mp_crypto_blake2b_s {
		uint64_t state[8];
		/** 128-bit byte counter, low then high */
		uint64_t t0, t1;
		uint8_t block[MP_CRYPTO_BLAKE2B_BLOCK];
		uint8_t used;
		uint8_t outlen;
		/** 1 after a rejected init or a finished digest. Later calls return FALSE and write nothing. */
		uint8_t dead;
	#ifdef MP_CRYPTO_SCA
		/** masked mode: chaining value, Boolean shares */
		uint64_t sh_state[8][2];
		/** masked mode: pending block, Boolean shares. A key lives here, one byte at a time. */
		uint64_t sh_block[16][2];
		/** 1 when sh_state and sh_block hold the digest (keyed or secret) */
		uint8_t masked;
		/** 1 when a key was installed. Secret mode is masked and not keyed. */
		uint8_t keyed;
	#endif
	};

	/**
	 * Unkeyed digest of outlen bytes (1..64). FALSE, context wiped and dead,
	 * when ctx is NULL or outlen is outside that range.
	 */
	mp_ret_t mp_crypto_blake2b_init(mp_crypto_blake2b_t *ctx, unsigned int outlen);
	/**
	 * keylen 0 is unkeyed and public (key may be NULL). A NULL or
	 * context-overlapping key with a non-zero length, or a length above
	 * 64, wipes the context, marks it dead, and returns FALSE. The same
	 * for a bad outlen. Under
	 * MP_CRYPTO_SCA a non-zero key is split a byte at a time. FALSE, and
	 * the context holds no key, when that split has no entropy. There is
	 * no plain fallback.
	 */
	mp_ret_t mp_crypto_blake2b_init_key(mp_crypto_blake2b_t *ctx, const void *key, unsigned int keylen, unsigned int outlen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Key already split into two Boolean shares, only read. Both pointers
		 * are required when keylen is not 0 and must not overlap ctx. A raw key uses
		 * mp_crypto_blake2b_init_key(). keylen 0 is the public unkeyed digest,
		 * not the secret mode. A missing share does not fall back to one half.
		 */
		mp_ret_t mp_crypto_blake2b_init_key_shares(mp_crypto_blake2b_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen, unsigned int outlen);
		/**
		 * Unkeyed digest whose chaining value is shared from the start.
		 * The parameter block still has key length 0 and this outlen, so the
		 * domain matches mp_crypto_blake2b_init(). The message is then
		 * update(), update_secret() or update_shares(). FALSE, context wiped
		 * and dead, when outlen is outside 1..64 or the generator has no
		 * entropy. There is no plain fallback.
		 */
		mp_ret_t mp_crypto_blake2b_init_secret(mp_crypto_blake2b_t *ctx, unsigned int outlen);
	#endif
	/**
	 * FALSE, context unchanged, when ctx is missing or dead, a nonempty
	 * input is NULL or overlaps ctx, or a masked context has no entropy.
	 * Counter overflow wipes the context and returns FALSE.
	 * The bytes are public. A secret message uses mp_crypto_blake2b_update_secret().
	 */
	mp_ret_t mp_crypto_blake2b_update(mp_crypto_blake2b_t *ctx, const void *data, unsigned int size);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Both shares of a message on a masked context (keyed or secret).
		 * in0 and in1 are required when size is not 0. FALSE, context
		 * unchanged, when either input overlaps ctx or entropy is unavailable.
		 * Counter overflow wipes the context and returns FALSE. FALSE and the
		 * context is wiped when it is not masked or a share pointer is missing.
		 */
		mp_ret_t mp_crypto_blake2b_update_shares(mp_crypto_blake2b_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/** Secret message bytes. Masked inside; data is not modified. Same failure rule as update_shares. */
		mp_ret_t mp_crypto_blake2b_update_secret(mp_crypto_blake2b_t *ctx, const void *data, unsigned int size);
	#endif
	/**
	 * Writes ctx->outlen bytes. FALSE, digest untouched, when ctx is dead,
	 * digest is NULL or overlaps ctx, the 128-bit counter would wrap, or
	 * a masked context has no entropy. A missing or overlapping digest
	 * leaves the context usable. The digest of a successful masked call is
	 * recombined here because it is
	 * the value handed back to the caller. On success the context is wiped
	 * and dead. A counter wrap also kills the context and does not write.
	 */
	mp_ret_t mp_crypto_blake2b_final(mp_crypto_blake2b_t *ctx, uint8_t *digest);
	#ifdef MP_CRYPTO_SCA
		/**
		 * End a masked digest into two shares of ctx->outlen bytes.
		 * out0[i] ^ out1[i] is digest byte i. Both buffers are required and
		 * must not overlap each other or ctx; this call does not recombine.
		 * FALSE and nothing is written when the context is dead, an output
		 * overlaps ctx, or the generator has no entropy. FALSE and the
		 * context is wiped when it is not masked, either buffer is missing,
		 * the buffers overlap each other, or the counter would wrap.
		 * On success the context is wiped and stays dead.
		 */
		mp_ret_t mp_crypto_blake2b_final_shares(mp_crypto_blake2b_t *ctx, uint8_t *out0, uint8_t *out1);
	#endif
	/**
	 * One shot. FALSE, digest untouched, when digest is missing, outlen is
	 * outside 1..64, data is missing for a non-zero size, or the counter
	 * would wrap.
	 */
	mp_ret_t mp_crypto_blake2b(const void *data, unsigned int size, uint8_t *digest, unsigned int outlen);

	#endif

	/** @} */

#endif
#endif
