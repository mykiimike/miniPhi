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

#ifdef SUPPORT_COMMON_CRYPTO_MASK

#ifndef _HAVE_MP_COMMON_CRYPTO_MASK_H
	#define _HAVE_MP_COMMON_CRYPTO_MASK_H

	#include <stddef.h>
	#include <stdint.h>
	#include <crypto/ct.h>

	/**
	 * @defgroup mpCommonCryptoMask First-order masking
	 * @{
	 *
	 * Everything here exists only when MP_CRYPTO_SCA is defined. A value
	 * is carried as two shares that are never combined outside a gadget:
	 * Boolean x = x[0] ^ x[1], arithmetic x = x[0] + x[1] mod 2^k or mod q.
	 * Two inputs of one gadget may share randomness: and() refreshes its
	 * second operand, and add() refreshes one operand before the carry
	 * chain, so a caller does not have to.
	 *
	 * Every protected operation starts one generator with
	 * mp_crypto_mask_start(), which fails when no entropy is available:
	 * the operation then fails too, it never runs unmasked.
	 *
	 * MP_CRYPTO_MASK_PROBE(v) marks an intermediate for the host leakage
	 * test (MP_CRYPTO_MASK_TVLA); it is empty in a firmware. The test also
	 * samples the distance between consecutive probes, so probe one share
	 * of a word, never both in a row.
	 */

	#ifdef MP_CRYPTO_MASK_TVLA
		void mp_crypto_mask_tvla_probe(uint32_t v);
		#define MP_CRYPTO_MASK_PROBE(v) mp_crypto_mask_tvla_probe((uint32_t)(v))
	#else
		#define MP_CRYPTO_MASK_PROBE(v) ((void)0)
	#endif

	#ifdef MP_CRYPTO_SCA

	/** randomness of one protected operation: ChaCha8 keyed from entropy */
	typedef struct mp_crypto_mask_rng_s {
		uint32_t key[8];
		uint32_t counter;
		uint32_t block[16];
		unsigned int pos;
	} mp_crypto_mask_rng_t;

	/** @} */

	/** Entropy for a blinding value or a generator key. FALSE when the source has none. */
	mp_ret_t mp_crypto_mask_entropy(void *out, size_t len);
	/** Keys the generator from mp_crypto_mask_entropy(). FALSE, and rng wiped, when it fails. */
	mp_ret_t mp_crypto_mask_start(mp_crypto_mask_rng_t *rng);
	uint32_t mp_crypto_mask_word(mp_crypto_mask_rng_t *rng);
	void mp_crypto_mask_fill(mp_crypto_mask_rng_t *rng, void *out, size_t len);
	/** Wipes the generator. */
	void mp_crypto_mask_stop(mp_crypto_mask_rng_t *rng);

	/**
	 * Clear four registers, then wipe p when n is not 0, between two shares.
	 * HQC cleared one register after the wipe. The extra clears sit in front
	 * of the same barrier, so a probed word does not move.
	 */
	static inline void mp_crypto_mask_gap(void *p, size_t n) {
		uint32_t r0, r1, r2, r3;

		r0 = mp_ct_barrier(0);
		r1 = mp_ct_barrier(0);
		r2 = mp_ct_barrier(0);
		r3 = mp_ct_barrier(0);
		__asm__ volatile("" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3) :: "memory");
		if(p && n)
			mp_crypto_wipe(p, n);
	}

	/** Fresh mask word in a register, and a compiler barrier, between two shares. */
	static inline void mp_crypto_mask_scrub(mp_crypto_mask_rng_t *rng) {
		uint32_t z = mp_ct_barrier(mp_crypto_mask_word(rng));

		__asm__ volatile("" : "+r"(z) : : "memory");
	}

	/* Boolean shares, 32 bits. z may alias x or y. */
	void mp_crypto_mask_refresh(mp_crypto_mask_rng_t *rng, uint32_t x[2]);
	void mp_crypto_mask_and(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]);
	/** z = x + y mod 2^32 on Boolean shares (Kogge-Stone). x and y may come from one sharing. */
	void mp_crypto_mask_add(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]);
	/** z = x - y mod 2^32 on Boolean shares. x and y may come from one sharing. */
	void mp_crypto_mask_sub(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]);

	/* Boolean shares, 64 bits */
	void mp_crypto_mask_refresh64(mp_crypto_mask_rng_t *rng, uint64_t x[2]);
	void mp_crypto_mask_and64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]);
	/** z = x + y mod 2^64. x and y may come from one sharing. */
	void mp_crypto_mask_add64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]);
	/**
	 * In place, Boolean shares to arithmetic shares mod 2^64 (Goubin).
	 * x[0] ^ x[1] in, x[0] + x[1] out.
	 */
	void mp_crypto_mask_b2a64(mp_crypto_mask_rng_t *rng, uint64_t x[2]);
	/**
	 * In place, arithmetic shares mod 2^64 to Boolean shares.
	 * Each share is refreshed as a Boolean sharing of itself, then one
	 * mp_crypto_mask_add64. x[0] + x[1] in, x[0] ^ x[1] out.
	 */
	void mp_crypto_mask_a2b64(mp_crypto_mask_rng_t *rng, uint64_t x[2]);
	/**
	 * z = x * y mod 2^64 on arithmetic shares. DOM order: the cross terms
	 * are masked with a fresh word and no pair of shares is added back
	 * into the secret. z must not alias x or y. The 64-bit product uses
	 * mp_ct_mul, so a variable-time long multiply is not used.
	 */
	void mp_crypto_mask_mul_a64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]);

	/**
	 * In place, arithmetic mod 2^k to Boolean, through one masked addition.
	 * k is 1 to 32. The result keeps the low k bits.
	 */
	void mp_crypto_mask_a2b(mp_crypto_mask_rng_t *rng, uint32_t x[2], unsigned int k);
	/** In place, Boolean to arithmetic mod 2^k (Goubin). k is 1 to 32. */
	void mp_crypto_mask_b2a(mp_crypto_mask_rng_t *rng, uint32_t x[2], unsigned int k);
	/** In place, arithmetic mod q to Boolean. q < 2^30; both shares in [0, q). */
	void mp_crypto_mask_a2b_q(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t q);
	/** In place, Boolean x in [0, q) to arithmetic mod q. q < 2^30. */
	void mp_crypto_mask_b2a_q(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t q);

	/* 1: masked modules visit independent coefficients, rows or blocks in an
	 * order from mp_crypto_mask_shuffle(). The result does not change. */
	#ifndef MP_CRYPTO_SCA_SHUFFLE
		#define MP_CRYPTO_SCA_SHUFFLE 1
	#endif

	/** the most words mp_crypto_mask_b2a_wide() converts at once */
	#define MP_CRYPTO_MASK_WIDE_MAX 24
	/** statistical margin, in bits, of an integer sharing from mp_crypto_mask_b2a_wide() */
	#define MP_CRYPTO_MASK_WIDE_PAD 64
	/**
	 * In place, multi-word Boolean shares of x < 2^bits to integer shares:
	 * x = x0 + x1 - 2^(bits + MP_CRYPTO_MASK_WIDE_PAD) over the integers,
	 * each share below 2^(bits + MP_CRYPTO_MASK_WIDE_PAD + 1) and independent
	 * of x up to 2^-MP_CRYPTO_MASK_WIDE_PAD. Reduce each share mod n on its own
	 * and subtract the public offset mod n. FALSE, nothing written, when
	 * 32 * words < bits + MP_CRYPTO_MASK_WIDE_PAD + 1 or words > MP_CRYPTO_MASK_WIDE_MAX.
	 */
	mp_ret_t mp_crypto_mask_b2a_wide(mp_crypto_mask_rng_t *rng, uint32_t *x0, uint32_t *x1, unsigned int bits, unsigned int words);
	/**
	 * Boolean shares of 0xFFFFFFFF when x is 0, else of 0, without opening
	 * the bit (mp_crypto_mask_is_zero() opens it).
	 */
	void mp_crypto_mask_zero_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2]);
	/** Uniform permutation of 0..n-1 from the generator, for shuffling. n <= 65535. */
	void mp_crypto_mask_shuffle(mp_crypto_mask_rng_t *rng, uint16_t *perm, unsigned int n);

	/**
	 * 1 when the Boolean-shared x is 0. This bit is unmasked: only for a
	 * decision the protocol reveals anyway (a rejection, a retry). A secret
	 * decision uses mp_crypto_mask_zero_mask().
	 */
	uint32_t mp_crypto_mask_is_zero(mp_crypto_mask_rng_t *rng, const uint32_t x[2]);

	/**
	 * Boolean refresh of n bytes. Share 0 is updated over the whole span,
	 * then share 1. Each group of 4 bytes takes one mask word, through
	 * byte loads so the pointer need not be aligned; a shorter tail takes
	 * a mask byte. One share of the first word is probed when n is at least 4.
	 */
	void mp_crypto_mask_refresh_bytes(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, size_t n);
	/** z = x | y. z may alias x or y. x and y may come from one sharing. */
	void mp_crypto_mask_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]);
	/**
	 * dst = a when mask is all ones, dst = b when mask is 0.
	 * dst may alias a, b or mask. a and b may come from one sharing.
	 */
	void mp_crypto_mask_select(mp_crypto_mask_rng_t *rng, uint32_t dst[2], const uint32_t mask[2], const uint32_t a[2], const uint32_t b[2]);
	/** Shares of 0 or all ones from the low bit of bit. m may alias bit. */
	void mp_crypto_mask_bit_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t bit[2]);
	/** Shares of 0 or all ones from bit 31 of v. */
	void mp_crypto_mask_msb(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t v[2]);
	/**
	 * Shares of all ones when x equals y, else of 0. x and y may come
	 * from one sharing. Same result as mp_crypto_mask_zero_mask() on
	 * x ^ y, after one operand is refreshed.
	 */
	void mp_crypto_mask_eq_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2], const uint32_t y[2]);
	/** Shares of all ones when x is not 0, else of 0. Complement of the zero mask. */
	void mp_crypto_mask_nz_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2]);
	/**
	 * lo/hi are the low and high halves of a * pub, pub a public 32-bit
	 * constant. Either pointer may be NULL. Built from masked additions:
	 * no widening multiply.
	 */
	void mp_crypto_mask_mul_pub(mp_crypto_mask_rng_t *rng, uint32_t lo[2], uint32_t hi[2], const uint32_t a[2], uint32_t pub);
	/** High half of mp_crypto_mask_mul_pub(). A register gap sits between the two shares. */
	void mp_crypto_mask_mulhi(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2], uint32_t pub);
	/**
	 * r = a mod n. mu is floor(2^32 / n). q is the high half of a * mu,
	 * then one masked subtraction of n when a - q*n is still at least n.
	 * n > 1, and the estimate is at most one low.
	 */
	void mp_crypto_mask_barrett(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2], uint32_t n, uint32_t mu);

	/**
	 * Keccak-f[1600] sponge on Boolean shares (keccak.c). rate is in bytes
	 * (168 SHAKE128, 136 SHAKE256 and SHA3-256, 72 SHA3-512), pad is the
	 * domain byte (0x1F SHAKE, 0x06 SHA3). An input share pointer in1 may
	 * be NULL: the input is public. Squeezing pads first.
	 */
	typedef struct mp_crypto_mask_keccak_s {
		uint64_t a[2][25];
		unsigned int rate;
		unsigned int pos;
		uint8_t pad;
		uint8_t squeezing;
	} mp_crypto_mask_keccak_t;

	void mp_crypto_mask_keccak_init(mp_crypto_mask_keccak_t *ctx, unsigned int rate, uint8_t pad);
	void mp_crypto_mask_keccak_absorb(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len);
	void mp_crypto_mask_keccak_squeeze(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1, size_t len);
	void mp_crypto_mask_keccak_wipe(mp_crypto_mask_keccak_t *ctx);

	/**
	 * SHA-256 and SHA-512 on Boolean shares (sha2.c). The message length is
	 * public. in1 may be NULL for a public input. SHA-384 is SHA-512 with
	 * its own initial value and a 48-byte output.
	 */
	typedef struct mp_crypto_mask_sha256_s {
		uint32_t h[2][8];
		uint8_t buf[2][64];
		uint64_t len;
		unsigned int pos;
	} mp_crypto_mask_sha256_t;

	typedef struct mp_crypto_mask_sha512_s {
		uint64_t h[2][8];
		uint8_t buf[2][128];
		uint64_t len;
		unsigned int pos;
		unsigned int outlen;
	} mp_crypto_mask_sha512_t;

	void mp_crypto_mask_sha256_init(mp_crypto_mask_sha256_t *ctx);
	void mp_crypto_mask_sha256_update(mp_crypto_mask_sha256_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len);
	/** 32 bytes as two shares */
	void mp_crypto_mask_sha256_final(mp_crypto_mask_sha256_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t out0[32], uint8_t out1[32]);
	/** outlen 64 for SHA-512, 48 for SHA-384 */
	void mp_crypto_mask_sha512_init(mp_crypto_mask_sha512_t *ctx, unsigned int outlen);
	void mp_crypto_mask_sha512_update(mp_crypto_mask_sha512_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len);
	void mp_crypto_mask_sha512_final(mp_crypto_mask_sha512_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1);

	/**
	 * SHA-1 on Boolean shares, for HMAC. The message length is public.
	 * in1 may be NULL for a public input. The digest is 20 bytes as two shares.
	 */
	typedef struct mp_crypto_mask_sha1_s {
		uint32_t h[2][5];
		uint8_t buf[2][64];
		uint64_t len;
		unsigned int pos;
	} mp_crypto_mask_sha1_t;

	void mp_crypto_mask_sha1_init(mp_crypto_mask_sha1_t *ctx);
	void mp_crypto_mask_sha1_update(mp_crypto_mask_sha1_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len);
	void mp_crypto_mask_sha1_final(mp_crypto_mask_sha1_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t out0[20], uint8_t out1[20]);

	#endif /* MP_CRYPTO_SCA */
#endif
#endif
