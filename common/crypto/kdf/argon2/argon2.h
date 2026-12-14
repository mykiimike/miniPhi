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
#ifdef SUPPORT_COMMON_CRYPTO_KDF_ARGON2

#ifndef _HAVE_MP_COMMON_ARGON2_H
	#define _HAVE_MP_COMMON_ARGON2_H

	#include <stddef.h>
	#include <stdint.h>

	#ifdef MP_CRYPTO_SCA
		struct mp_crypto_mask_rng_s;
	#endif

	/**
	 * @defgroup mpCommonArgon2
	 * @{
	 */

	/**
	 * RFC 9106 version. The only one this module accepts.
	 * Without MP_CRYPTO_SCA, d, i and id all run and stay interoperable.
	 * With MP_CRYPTO_SCA the same three variants run on Boolean shares.
	 * Argon2i addresses stay a function of the public counters.
	 * Argon2d, and the data-dependent half of Argon2id, recombine one
	 * 64-bit word (the first word of the previous block, RFC 9106
	 * section 3.4) and use it as an address. That leak is inherent to
	 * the specification: there is no oblivious scan. Argon2i is the
	 * variant to use under MP_CRYPTO_SCA. Argon2id's data-dependent
	 * half gives an attacker a filter of about half a pass per guess.
	 * Early intermediates (H0, H', the first blocks) stay shared, so a
	 * trace of them is not a cheap offline dictionary filter.
	 * t * m' must fit in uint32_t: the accept check compares the
	 * completed block count with that product.
	 */
	#define MP_CRYPTO_ARGON2_VERSION 0x13u

	#define MP_CRYPTO_ARGON2_SALT_MIN 8u
	/** RFC 9106 recommends at least 16. The check is 8; a policy can require 16. */
	#define MP_CRYPTO_ARGON2_SALT_RECOMMENDED 16u
	#define MP_CRYPTO_ARGON2_TAG_MIN 4u
	/** lanes. 8*p must fit the memory parameter. */
	#define MP_CRYPTO_ARGON2_P_MAX 0x00FFFFFFu

	enum {
		MP_CRYPTO_ARGON2_D = 0,
		MP_CRYPTO_ARGON2_I = 1,
		MP_CRYPTO_ARGON2_ID = 2,
	};

	typedef struct mp_crypto_argon2_param_s mp_crypto_argon2_param_t;

	/** All fields are the RFC uint32 parameters. m is kibibytes, as requested, before rounding. */
	struct mp_crypto_argon2_param_s {
		uint32_t m;
		uint32_t t;
		uint32_t p;
		/** must be MP_CRYPTO_ARGON2_VERSION */
		uint32_t version;
		/** MP_CRYPTO_ARGON2_D, _I or _ID */
		int type;
	};

	/**
	 * Limits for untrusted parameters (a PHC string, a PIN length).
	 * NULL is refused by verify and by the PIN call: there is no
	 * unbounded parse. The raw mp_crypto_argon2() call does not take a
	 * policy; the caller already chose m, t and p.
	 *
	 * RFC floors always apply (m >= 8*p, t >= 1, p >= 1, salt >= 8,
	 * tag >= 4, version 0x13). A policy can only tighten those. A
	 * minimum below the floor is raised to the floor. A maximum below
	 * the floor matches nothing.
	 *
	 * pin_min and pin_max are used only by mp_crypto_argon2_pin().
	 * password_min and password_max are used only by
	 * mp_crypto_argon2_password(). The two ranges are independent.
	 * 0 is a legal minimum (the RFC allows an empty password).
	 * types is a bitset of (1u << MP_CRYPTO_ARGON2_*); 0 allows all.
	 * Set it to the variants your application accepts before verifying
	 * untrusted PHC strings.
	 */
	typedef struct mp_crypto_argon2_policy_s mp_crypto_argon2_policy_t;

	struct mp_crypto_argon2_policy_s {
		uint32_t m_min, m_max;
		uint32_t t_min, t_max;
		uint32_t p_min, p_max;
		uint32_t salt_min, salt_max;
		uint32_t tag_min, tag_max;
		uint32_t pin_min, pin_max;
		uint32_t password_min, password_max;
		unsigned int types;
	};

	/* Workspace may be a declared byte array, not just allocator storage. */
	typedef uint64_t mp_crypto_argon2_word_t __attribute__((__may_alias__));

	/**
	 * Caller-owned progress. Zero-initialize before the first begin.
	 * Keep the context, workspace and output exclusively reserved until
	 * pump finishes or cancel runs. Do not copy a live context.
	 */
	typedef struct mp_crypto_argon2_ctx_s mp_crypto_argon2_ctx_t;

	struct mp_crypto_argon2_ctx_s {
		mp_crypto_argon2_param_t param;
		uint32_t m_prime;
		uint32_t lane_length;
		uint32_t segment_length;
		uint64_t lane_reciprocal;
		uint32_t outlen;
		uint32_t pass, slice, lane, index;
		uint32_t blocks_done, blocks_total;
		uint8_t h0[64];
		uint8_t *workspace;
		size_t workspace_len;
		mp_crypto_argon2_word_t *matrix;
		mp_crypto_argon2_word_t *scratch;
		uint8_t *stage;
		uint8_t *out;
		/** 0 while the first two blocks of each lane are still being built, then 1 */
		uint8_t phase;
		uint8_t head_i;
		uint8_t addr_on;
		/** 1 after begin has accepted the buffers, until they are wiped */
		uint8_t live;
		/** t * m'. The accept check requires blocks_done to equal this. */
		uint64_t blocks_expect;
		/**
		 * Optional. begin clears it. A caller may set it after begin;
		 * pump writes the completed-block count it checked. NULL is ignored.
		 * Applications leave it NULL.
		 */
		uint32_t *blocks_report;
#ifdef MP_CRYPTO_SCA
		struct mp_crypto_mask_rng_s *mask;
		mp_crypto_argon2_word_t *matrix1;
		mp_crypto_argon2_word_t *sh_r;
		mp_crypto_argon2_word_t *sh_tmp;
		uint8_t h0_sh[2][64];
		/** Second tag share. NULL means the raw API recombines into out. */
		uint8_t *out1;
#endif
	};

	/**
	 * TRUE to keep going. Anything else cancels: the workspace and the
	 * context are wiped, and the tag is not written. Called with no
	 * lock held. The implementation does not call the scheduler; pet
	 * the watchdog or call mp_task_pend() from here. user is not
	 * overlap-checked: it must not point into the workspace.
	 * done/total count every block, including the first two of each lane.
	 * total is t * m' and saturates at UINT32_MAX. The one-shot calls
	 * this between blocks; final reduction and wiping are synchronous.
	 */
	typedef mp_ret_t (*mp_crypto_argon2_yield_t)(void *user, uint32_t done, uint32_t total);

	/**
	 * Bytes and alignment for one run. bytes includes 7 bytes of slack
	 * so any pointer of that size can hold an 8-aligned region.
	 * Without MP_CRYPTO_SCA that region is the matrix, four scratch
	 * blocks and the tag. With MP_CRYPTO_SCA it is two shares of the
	 * matrix, eight 1 KiB scratch blocks and two tag shares.
	 * FALSE, and *bytes / *align untouched, when param is missing or
	 * illegal, outlen is below 4, a size does not fit in size_t, or a
	 * multiply would wrap. Does not write the workspace.
	 */
	mp_ret_t mp_crypto_argon2_workspace(const mp_crypto_argon2_param_t *param, uint32_t outlen, size_t *bytes, size_t *align);

	/**
	 * Same for a PHC verify buffer: room for the largest allowed matrix,
	 * decoded salt and tag, and the recomputed tag.
	 * FALSE when policy is NULL or cannot describe a legal parameter.
	 */
	mp_ret_t mp_crypto_argon2_phc_workspace(const mp_crypto_argon2_policy_t *policy, size_t *bytes, size_t *align);

	/**
	 * Validate, then build H0. The first blocks are pumped, so a yield
	 * can cancel them. Invalid input or a live context is rejected without
	 * writes. A later failure wipes an accepted context and workspace.
	 * After TRUE the context holds H0 until pump finishes or cancel runs.
	 * The workspace is reserved and wiped with the context; begin itself
	 * does not fill it.
	 * password, secret and ad may be NULL when their length is 0.
	 * salt is required (at least 8 bytes). K and X are the raw RFC
	 * secret and associated data, not a PHC field.
	 */
	mp_ret_t mp_crypto_argon2_begin(mp_crypto_argon2_ctx_t *ctx, const mp_crypto_argon2_param_t *param,
		const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
		const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
		void *workspace, size_t workspace_len, uint8_t *out, uint32_t outlen);

	/**
	 * Run up to max_blocks fill steps. 0 runs until the tag is done.
	 * TRUE and *done == NO: call again. TRUE and *done == YES: out holds
	 * the tag, and the context and workspace have been wiped. FALSE: out
	 * is untouched; a processing failure wipes the context and workspace.
	 * An invalid done pointer (missing or aliased) leaves the live context
	 * unchanged. A second call after success returns FALSE.
	 */
	mp_ret_t mp_crypto_argon2_pump(mp_crypto_argon2_ctx_t *ctx, uint32_t max_blocks, mp_bool_t *done);

	/**
	 * Wipe a context that begin accepted and that has not finished.
	 * Does not write out, and does not wipe a tag already returned.
	 * A zero-initialized or finished context is left unchanged.
	 */
	void mp_crypto_argon2_cancel(mp_crypto_argon2_ctx_t *ctx);

	/**
	 * One shot. yield NULL runs to the end with no callback. Otherwise
	 * yield is called after every fill block, never under a lock.
	 * FALSE leaves out untouched. Inputs stay the caller's; they are
	 * not wiped.
	 */
	mp_ret_t mp_crypto_argon2(const mp_crypto_argon2_param_t *param,
		const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
		const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
		void *workspace, size_t workspace_len, uint8_t *out, uint32_t outlen,
		mp_crypto_argon2_yield_t yield, void *user);

	#ifdef MP_CRYPTO_SCA
		/**
		 * Same derivation as mp_crypto_argon2_begin(), but the tag is
		 * written as two Boolean shares by pump. Both buffers are
		 * required. Either missing, or an overlap between them or with
		 * the context, the workspace or an input, is FALSE and writes
		 * nothing. The shares are not recombined.
		 */
		mp_ret_t mp_crypto_argon2_begin_shares(mp_crypto_argon2_ctx_t *ctx, const mp_crypto_argon2_param_t *param,
			const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
			const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
			void *workspace, size_t workspace_len, uint8_t *out0, uint8_t *out1, uint32_t outlen);

		/** One shot of mp_crypto_argon2_begin_shares(). */
		mp_ret_t mp_crypto_argon2_shares(const mp_crypto_argon2_param_t *param,
			const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
			const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
			void *workspace, size_t workspace_len, uint8_t *out0, uint8_t *out1, uint32_t outlen,
			mp_crypto_argon2_yield_t yield, void *user);
	#endif

	/**
	 * Canonical PHC string, unpadded standard base64, no K and no X.
	 * "$argon2id$v=19$m=16,t=2,p=1$<salt>$<tag>". Returns the length
	 * without the NUL, or 0 without writing. out must have room for
	 * the length plus the NUL and must not overlap any input.
	 */
	size_t mp_crypto_argon2_phc_encode(const mp_crypto_argon2_param_t *param,
		const void *salt, uint32_t salt_len, const uint8_t *tag, uint32_t tag_len,
		char *out, size_t out_cap);

	/**
	 * Parse and check a PHC string, then recompute the tag.
	 * policy is required. Malformed, overflow, a duplicate or extra
	 * field, padding, trailing junk, or a parameter outside the policy
	 * returns FALSE and does not touch the workspace. A mismatch, a
	 * cancel, or a late failure wipes the workspace and returns FALSE.
	 * TRUE only when both comparisons match and the completed block
	 * count is t * m'. The comparisons are independent; under
	 * MP_CRYPTO_SCA they are share comparisons and only the equality
	 * bit is opened. No K or X: those strings are not PHC. Does not
	 * use a fuse.
	 *
	 * @param[in] password The password. NULL only when password_len is 0.
	 * K and X are not in the string and are empty here.
	 */
	mp_ret_t mp_crypto_argon2_phc_verify(const mp_crypto_argon2_policy_t *policy,
		const void *password, uint32_t password_len, const char *phc, size_t phc_len,
		void *workspace, size_t workspace_len, mp_crypto_argon2_yield_t yield, void *user);

	#if defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC)
		#if !defined(_HAVE_MP_COMMON_FUSE_H) && !defined(_HAVE_MP_FUSE_T)
			#define _HAVE_MP_FUSE_T
			typedef struct mp_crypto_fuse_s mp_crypto_fuse_t;
		#endif

		/**
		 * Device-bound PIN verifier. Not a PHC string and not a raw
		 * Argon2 tag. Requires Argon2id, version 0x13, a non-NULL
		 * policy, and a fuse slot. The pepper is HMAC-SHA-256 of a
		 * length-framed transcript (domain, PIN, salt) keyed by
		 * mp_crypto_hmac_init_fuse(). That pepper is K. The stored
		 * value is a second fuse HMAC over the raw tag and the PIN,
		 * so a pepper captured from RAM matches only that one PIN and
		 * still needs the fuse to check. A salt-only pepper would let
		 * a RAM capture be guessed offline; this path does not do that.
		 *
		 * FALSE, tag untouched, when the fuse is missing, init_fuse
		 * fails, or the hash is not SHA-256. There is no software
		 * pepper and no fallback. The pepper is wiped after building H0.
		 * The caller owns rate limits: this function does not count
		 * attempts, wipe a store, or touch a chip. Policy
		 * pin_min/pin_max apply. Writes 32 bytes on success.
		 * With MP_CRYPTO_SCA the Argon2id core is the masked one. The
		 * raw tag is recombined only to feed the second fuse HMAC: that
		 * record is bound to the fuse key and is useless without it,
		 * including offline. The HMAC API takes clear bytes; this is
		 * not a silent unmask of the matrix or of H0. The PIN itself is
		 * also a clear message of both fuse HMACs: its protection there
		 * is the fuse engine's, not this masking.
		 * Accept compares the 32-byte record twice and checks that the
		 * completed block count is t * m'.
		 */
		mp_ret_t mp_crypto_argon2_pin(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
			const void *pin, uint32_t pin_len, const void *salt, uint32_t salt_len,
			const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
			uint8_t tag[32], mp_crypto_argon2_yield_t yield, void *user);

		/** Same policy and fuse requirements. Two comparisons, then the block-count check. */
		mp_ret_t mp_crypto_argon2_pin_verify(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
			const void *pin, uint32_t pin_len, const void *salt, uint32_t salt_len,
			const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
			const uint8_t expected[32], mp_crypto_argon2_yield_t yield, void *user);

		/**
		 * Device-bound password verifier. Same construction as
		 * mp_crypto_argon2_pin(), with a different domain label, so a
		 * PIN record does not verify as a password and the reverse.
		 * password_min and password_max apply. The stored value is a
		 * fuse HMAC, not a PHC string and not a raw Argon2 tag.
		 * Under MP_CRYPTO_SCA the core is masked and the raw tag is
		 * recombined only as the HMAC input, for the same reason as
		 * the PIN path.
		 */
		mp_ret_t mp_crypto_argon2_password(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
			const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
			const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
			uint8_t tag[32], mp_crypto_argon2_yield_t yield, void *user);

		/** Same policy and fuse requirements as mp_crypto_argon2_password(). */
		mp_ret_t mp_crypto_argon2_password_verify(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
			const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
			const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
			const uint8_t expected[32], mp_crypto_argon2_yield_t yield, void *user);
	#endif

	/** @} */

#endif
#endif
