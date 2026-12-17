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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_MONTGOMERY_CURVE25519

#ifndef _HAVE_MP_COMMON_CURVE25519_H
	#define _HAVE_MP_COMMON_CURVE25519_H

	#include <stdint.h>
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonCurve25519
	 * @{
	 */

	/** RFC 7748 base point, u = 9. */
	extern const uint8_t mp_crypto_curve25519_base[32];

	/** @} */

	/**
	 * Montgomery ladder. The caller owns rng when MP_CRYPTO_SCA is set, so
	 * two ladders of one operation share one mask generator. scalar is
	 * clamped inside. point and out are 32-byte little-endian u-coordinates.
	 */
	void mp_crypto_curve25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]
	#ifdef MP_CRYPTO_SCA
		, mp_crypto_mask_rng_t *rng
	#endif
	);
	/**
	 * RFC 7748. Starts the mask generator when MP_CRYPTO_SCA is set. A missing
	 * entropy source writes 32 zero bytes and does not run the ladder.
	 */
	void mp_crypto_x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);

#endif
#endif
