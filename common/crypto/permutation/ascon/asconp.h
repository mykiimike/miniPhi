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

#ifdef SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON

#ifndef _HAVE_MP_COMMON_CRYPTO_ASCONP_H
	#define _HAVE_MP_COMMON_CRYPTO_ASCONP_H

	#include <stdint.h>

	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonAsconP Ascon permutation
	 * @ingroup mpCommon
	 * @brief Ascon-p[n], NIST SP 800-232 section 3
	 *
	 * The state is five 64-bit words, little-endian on the wire (Appendix A).
	 * Word 0 holds bits S[0:63], word 4 holds S[256:319]. Rounds are 1 to 16.
	 * Ascon-p[8] and Ascon-p[12] are the rounds the standardized modes call.
	 * A round count outside that pair is not a mode parameter set.
	 *
	 * The four initial values live with the mode that owns them:
	 * Ascon-AEAD128 0x00001000808c0001, Ascon-Hash256 0x0000080100cc0002,
	 * Ascon-XOF128 0x0000080000cc0003, Ascon-CXOF128 0x0000080000cc0004.
	 *
	 * mp_crypto_ascon_permute is the public-state permutation. Under
	 * MP_CRYPTO_SCA a secret state uses mp_crypto_ascon_permute_shares.
	 * That call does not open a word. The caller starts the mask generator
	 * and wipes the shares.
	 * @{
	 */

	/** words in the 320-bit state */
	#define MP_CRYPTO_ASCON_WORDS 5u
	/** inclusive bounds of Ascon-p[n] in SP 800-232 */
	#define MP_CRYPTO_ASCON_ROUNDS_MIN 1u
	#define MP_CRYPTO_ASCON_ROUNDS_MAX 16u

	/**
	 * @brief Load up to 8 little-endian bytes
	 * @param[in] p Bytes, or NULL when n is 0
	 * @param[in] n 0 to 8
	 * @return The word. Bytes past n are 0. n above 8 reads 8.
	 */
	uint64_t mp_crypto_ascon_le(const uint8_t *p, unsigned int n);
	/**
	 * @brief Store the low n bytes of a little-endian word
	 * @param[out] p Bytes, ignored when n is 0
	 * @param[in] n 0 to 8
	 * @param[in] w Word
	 */
	void mp_crypto_ascon_le_put(uint8_t *p, unsigned int n, uint64_t w);

	/**
	 * @brief Ascon-p[rounds] on a public state
	 * @param[in,out] s Five words
	 * @param[in] rounds 1 to 16
	 * @return FALSE, state unchanged, when s is NULL or rounds is out of range
	 */
	mp_ret_t mp_crypto_ascon_permute(uint64_t s[MP_CRYPTO_ASCON_WORDS], unsigned int rounds);

	#ifdef MP_CRYPTO_SCA
		/**
		 * @brief Ascon-p[rounds] on Boolean shares
		 *
		 * s[word][0] and s[word][1] are the shares. rng is the caller's
		 * generator and must already have been started. Nothing is opened.
		 *
		 * @param[in,out] rng Generator
		 * @param[in,out] s Five shared words
		 * @param[in] rounds 1 to 16
		 * @return FALSE, state unchanged, when rng or s is NULL or rounds is out of range
		 */
		mp_ret_t mp_crypto_ascon_permute_shares(mp_crypto_mask_rng_t *rng, uint64_t s[MP_CRYPTO_ASCON_WORDS][2], unsigned int rounds);
	#endif

	/** @} */

#endif
#endif
