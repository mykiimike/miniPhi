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
#ifdef SUPPORT_COMMON_CRYPTO_BN

#ifndef _HAVE_MP_COMMON_BN_H
	#define _HAVE_MP_COMMON_BN_H

	#include <stdint.h>
	#include <crypto/lock.h>

	/**
	 * @defgroup mpCommonBn
	 * @{
	 */

	/**
	 * Words of 32 bits. With RSA this is the modulus width (MP_CRYPTO_RSA_BITS / 32).
	 * Without it, 17 words cover a 521-bit field element or scalar.
	 */
	#ifdef MP_CRYPTO_RSA_BITS
		#define MP_CRYPTO_BN_MAX (MP_CRYPTO_RSA_BITS / 32)
	#else
		#define MP_CRYPTO_BN_MAX 17
	#endif
	/** Miller-Rabin is only asked of an RSA prime, half a modulus */
	#if MP_CRYPTO_BN_MAX > 32
		#define MP_CRYPTO_BN_PRIME_MAX (MP_CRYPTO_BN_MAX / 2)
	#else
		#define MP_CRYPTO_BN_PRIME_MAX MP_CRYPTO_BN_MAX
	#endif
	/** Scratch copies: that many callers on different cores at once. */
	#ifndef MP_CRYPTO_BN_SLOTS
		#define MP_CRYPTO_BN_SLOTS 1
	#endif

	/** @} */

	/**
	 * Holds one scratch for this caller until the matching leave. Every
	 * call below runs between the two. Recursive. Never refuses: with
	 * every copy held on other cores it waits. Taken after the caller's
	 * own pool and before the RNG. An interrupt must not enter.
	 * A call that needs scratch outside enter is refused: it zeroes its
	 * result and returns FALSE, NO or 0, and prints once.
	 */
	mp_crypto_lock_t mp_crypto_bn_enter(void);
	void mp_crypto_bn_leave(mp_crypto_lock_t key);

	/**
	 * Little-endian words: w[0] is the least significant.
	 * n is the word count, at most MP_CRYPTO_BN_MAX. A result may not overlap its inputs
	 * unless the call says so. Every call runs between mp_crypto_bn_enter() and
	 * mp_crypto_bn_leave(); these functions do not take it. An interrupt must not enter.
	 */

	void mp_crypto_bn_zero(uint32_t *a, int n);
	void mp_crypto_bn_copy(uint32_t *dst, const uint32_t *src, int n);
	void mp_crypto_bn_clean(void);
	/**
	 * 1, 0 or -1. Variable time: it returns at the first word that differs,
	 * from the top. Public values only (a length, a signature the caller
	 * treats as public, a bound already revealed). A secret uses
	 * mp_crypto_bn_cmp_ct.
	 */
	int mp_crypto_bn_cmp(const uint32_t *a, const uint32_t *b, int n);
	/**
	 * Same results as mp_crypto_bn_cmp. Every word is read; the scan does
	 * not stop early. Secret values.
	 */
	int mp_crypto_bn_cmp_ct(const uint32_t *a, const uint32_t *b, int n);
	/** 1 when a >= b. Every word is read. Secret values. */
	uint32_t mp_crypto_bn_ge_ct(const uint32_t *a, const uint32_t *b, int n);
	/**
	 * 1 when a is 0. Variable time: it returns at the first non-zero word.
	 * Public values only. A secret uses mp_crypto_bn_is_zero_ct.
	 */
	int mp_crypto_bn_is_zero(const uint32_t *a, int n);
	/** 1 when every word is 0. Every word is read. Secret values. */
	int mp_crypto_bn_is_zero_ct(const uint32_t *a, int n);
	/** returns the carry */
	uint32_t mp_crypto_bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b, int n);
	/** returns the borrow; the words are the wrapped result either way */
	uint32_t mp_crypto_bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, int n);
	uint32_t mp_crypto_bn_shl1(uint32_t *r, const uint32_t *a, int n);
	/** returns the bit that fell off */
	uint32_t mp_crypto_bn_shr1(uint32_t *r, const uint32_t *a, int n);
	/**
	 * bit is 0 or 1. Copies src over dst when it is 1. Every word is written.
	 * The mask goes through mp_ct_mask so a compiler that can see that bit
	 * is 0 or 1 does not turn the select back into a branch.
	 */
	void mp_crypto_bn_cmov(uint32_t *dst, const uint32_t *src, int n, uint32_t bit);

	/** big-endian bytes, the last byte least significant; extra high words are 0 */
	void mp_crypto_bn_from_be(uint32_t *a, int n, const uint8_t *be, unsigned int len);
	void mp_crypto_bn_to_be(uint8_t *be, unsigned int len, const uint32_t *a, int n);
	/** little-endian bytes */
	void mp_crypto_bn_from_le(uint32_t *a, int n, const uint8_t *le, unsigned int len);
	void mp_crypto_bn_to_le(uint8_t *le, unsigned int len, const uint32_t *a, int n);

	/**
	 * r has 2n words and does not overlap a or b.
	 * Each 32 x 32 limb product is mp_ct_mul, so a Cortex-M3 long multiply
	 * is not used on a secret limb.
	 */
	void mp_crypto_bn_mul(uint32_t *r, const uint32_t *a, const uint32_t *b, int n);
	/**
	 * r = num mod den. num has nn words, den and r have n, den != 0.
	 * r does not overlap num or den.
	 */
	void mp_crypto_bn_mod(uint32_t *r, const uint32_t *num, int nn, const uint32_t *den, int n);
	/** a and b both reduced; r = (a + b) mod m */
	void mp_crypto_bn_add_mod(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n);
	/** a and b both reduced; r = (a - b) mod m */
	void mp_crypto_bn_sub_mod(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n);
	/** a mod m. m == 0 returns 0. The loop is n*32 steps and does not divide. */
	uint32_t mp_crypto_bn_mod_u32(const uint32_t *a, int n, uint32_t m);
	/** q = floor(a / m), n words, and may alias a; returns a mod m. Same loop, n <= MP_CRYPTO_BN_MAX * 2. */
	uint32_t mp_crypto_bn_div_u32(uint32_t *q, const uint32_t *a, int n, uint32_t m);

	/**
	 * r = base^exp mod m, m odd, n words. exp has en words.
	 * The time follows en, not the value of exp. r, base and m are n words.
	 * FALSE when m is even, en is above n, or a length is out of range; r is
	 * then unchanged. A wider fixed-width exponent is mp_crypto_bn_modexp_blind.
	 */
	mp_ret_t mp_crypto_bn_modexp(uint32_t *r, const uint32_t *base, const uint32_t *exp, int en, const uint32_t *m, int n);
	/**
	 * r = base^(exp + mask * (m - 1)) mod m. exp, base, m and r are n words,
	 * n <= MP_CRYPTO_BN_MAX - 2, m odd. mask is mask_lo + (mask_hi << 32).
	 * The exponent is held in n + 2 words and every one of those bits is
	 * consumed, leading zeros included, so the work does not follow the mask.
	 * When m is prime (Fermat: lambda(m) divides m - 1) and gcd(base, m) is 1,
	 * or when base is 0 mod m and the exponent stays positive, this is
	 * base^exp mod m. FALSE when m is even or n is out of range; r is then
	 * unchanged. r may alias base. Under MP_CRYPTO_MASK_TVLA the low words of
	 * the accumulator are probed after each bit: a caller that has blinded
	 * the base and the exponent is probing a randomised value, not the secret.
	 */
	mp_ret_t mp_crypto_bn_modexp_blind(uint32_t *r, const uint32_t *base, const uint32_t *exp, const uint32_t *m, int n, uint32_t mask_lo, uint32_t mask_hi);

	/**
	 * r = a^{-1} mod m, m odd, n words, a reduced or not (it is reduced here).
	 * The loop is 3 * n * 32 steps and does not divide, including when a is 0.
	 * FALSE when m is even, a length is out of range, or gcd(a, m) is not 1;
	 * r is then unchanged. The boolean is the return value. Does not nest with
	 * mp_crypto_bn_modexp, mp_crypto_bn_gcd or mp_crypto_bn_prime: one scratch.
	 */
	mp_ret_t mp_crypto_bn_modinv(uint32_t *r, const uint32_t *a, const uint32_t *m, int n);
	/**
	 * g = gcd(a, b), n words. a and b are not modified. g may alias either.
	 * Common factors of two are a fixed n*32 scan, then 3*n*32 Stein steps.
	 * gcd(0, 0) is 0. Does not nest with mp_crypto_bn_modexp, mp_crypto_bn_modinv
	 * or mp_crypto_bn_prime: one scratch.
	 */
	void mp_crypto_bn_gcd(uint32_t *g, const uint32_t *a, const uint32_t *b, int n);

	/**
	 * Miller-Rabin. fill writes len random bytes; rounds witnesses are drawn from it.
	 * FALSE when a is composite, even, or shorter than 2 bits. The caller picks
	 * rounds (RSA uses FIPS 186-5 Table B.1). A later square stops when the
	 * witness hits -1, so the trip count follows the 2-valuation of a-1.
	 */
	typedef void (*mp_crypto_bn_fill_t)(void *user, uint8_t *dst, unsigned int len);
	mp_bool_t mp_crypto_bn_prime(const uint32_t *a, int n, int rounds, mp_crypto_bn_fill_t fill, void *user);

#endif
#endif
