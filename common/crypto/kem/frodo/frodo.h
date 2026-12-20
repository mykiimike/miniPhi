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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_FRODO

#ifndef _HAVE_MP_COMMON_FRODO_H
	#define _HAVE_MP_COMMON_FRODO_H

	#include <stdint.h>
	#ifdef SUPPORT_COMMON_CRYPTO_FUSE
		#include <crypto/fuse.h>
	#else
		#ifndef _HAVE_MP_FUSE_T
			#define _HAVE_MP_FUSE_T
			typedef struct mp_crypto_fuse_s mp_crypto_fuse_t;
		#endif
	#endif

	/**
	 * @defgroup mpCommonFrodo FrodoKEM
	 * @{
	 */

	#ifndef MP_CRYPTO_FRODO_LEVEL
		#error MP_CRYPTO_FRODO_LEVEL is missing
	#endif
	#ifndef MP_CRYPTO_FRODO_PRG
		#error MP_CRYPTO_FRODO_PRG is missing
	#endif
	#ifndef MP_CRYPTO_FRODO_VARIANT
		#error MP_CRYPTO_FRODO_VARIANT is missing
	#endif

	#define _MP_FRODO_JOIN(a, b) _MP_FRODO_JOIN2(a, b)
	#define _MP_FRODO_JOIN2(a, b) a##b
	#define _MP_FRODO_PRG_AES 1
	#define _MP_FRODO_PRG_SHAKE 2
	#define _MP_FRODO_PRG _MP_FRODO_JOIN(_MP_FRODO_PRG_, MP_CRYPTO_FRODO_PRG)
	#if (_MP_FRODO_PRG != 1) && (_MP_FRODO_PRG != 2)
		#error MP_CRYPTO_FRODO_PRG must be AES or SHAKE
	#endif
	#define _MP_FRODO_VAR_FRODO 1
	#define _MP_FRODO_VAR_EFRODO 2
	#define _MP_FRODO_VAR _MP_FRODO_JOIN(_MP_FRODO_VAR_, MP_CRYPTO_FRODO_VARIANT)
	#if (_MP_FRODO_VAR != 1) && (_MP_FRODO_VAR != 2)
		#error MP_CRYPTO_FRODO_VARIANT must be FRODO or EFRODO
	#endif
	/*
	 * Masked encapsulation. Off unless the build asks for it. The masked
	 * path is compiled only together with MP_CRYPTO_SCA.
	 */
	#ifndef MP_CRYPTO_SCA_ENCAPS
		#define MP_CRYPTO_SCA_ENCAPS 0
	#endif

	#if MP_CRYPTO_FRODO_LEVEL == 640
		#define MP_CRYPTO_FRODO_N 640
		#define MP_CRYPTO_FRODO_LOGQ 15
		#define MP_CRYPTO_FRODO_B 2
		#define MP_CRYPTO_FRODO_SS 16
	#elif MP_CRYPTO_FRODO_LEVEL == 976
		#define MP_CRYPTO_FRODO_N 976
		#define MP_CRYPTO_FRODO_LOGQ 16
		#define MP_CRYPTO_FRODO_B 3
		#define MP_CRYPTO_FRODO_SS 24
	#elif MP_CRYPTO_FRODO_LEVEL == 1344
		#define MP_CRYPTO_FRODO_N 1344
		#define MP_CRYPTO_FRODO_LOGQ 16
		#define MP_CRYPTO_FRODO_B 4
		#define MP_CRYPTO_FRODO_SS 32
	#else
		#error MP_CRYPTO_FRODO_LEVEL must be 640, 976 or 1344
	#endif

	/** Workspaces: operations on different cores at once. A caller waits. */
	#ifndef MP_CRYPTO_FRODO_SLOTS
		#define MP_CRYPTO_FRODO_SLOTS 1
	#endif
	#if (MP_CRYPTO_FRODO_SLOTS < 1) || (MP_CRYPTO_FRODO_SLOTS > 4)
		#error MP_CRYPTO_FRODO_SLOTS must be from 1 to 4
	#endif

	#define MP_CRYPTO_FRODO_NBAR 8
	/** seedA, and the z input that SHAKE expands into seedA */
	#define MP_CRYPTO_FRODO_SEED_A 16
	/** message mu, B * nbar * nbar bits */
	#define MP_CRYPTO_FRODO_MU ((MP_CRYPTO_FRODO_B * MP_CRYPTO_FRODO_NBAR * MP_CRYPTO_FRODO_NBAR) / 8)
	#if _MP_FRODO_VAR == 1
		/** salted FrodoKEM: seedSE and the salt are twice the shared secret */
		#define MP_CRYPTO_FRODO_SALT (2 * MP_CRYPTO_FRODO_SS)
		#define MP_CRYPTO_FRODO_SEED_SE (2 * MP_CRYPTO_FRODO_SS)
	#else
		#define MP_CRYPTO_FRODO_SALT 0
		#define MP_CRYPTO_FRODO_SEED_SE MP_CRYPTO_FRODO_SS
	#endif
	/** s || seedSE || z */
	#define MP_CRYPTO_FRODO_SEED (MP_CRYPTO_FRODO_SS + MP_CRYPTO_FRODO_SEED_SE + MP_CRYPTO_FRODO_SEED_A)
	/** mu, then the salt when the variant is FRODO */
	#define MP_CRYPTO_FRODO_COINS (MP_CRYPTO_FRODO_MU + MP_CRYPTO_FRODO_SALT)
	/*
	 * Unsigned and divided by 8 before the product by nbar: with a 16-bit
	 * int, LOGQ * N * NBAR is 76800 at level 640 and every size above it
	 * would overflow. No step exceeds 43088.
	 */
	#define MP_CRYPTO_FRODO_C1 ((MP_CRYPTO_FRODO_LOGQ * MP_CRYPTO_FRODO_N / 8u) * MP_CRYPTO_FRODO_NBAR)
	#define MP_CRYPTO_FRODO_C2 ((MP_CRYPTO_FRODO_LOGQ * MP_CRYPTO_FRODO_NBAR / 8u) * MP_CRYPTO_FRODO_NBAR)
	/** seedA || packed B */
	#define MP_CRYPTO_FRODO_PUB (MP_CRYPTO_FRODO_SEED_A + MP_CRYPTO_FRODO_C1)
	/**
	 * Standard secret key: s || pk || S || SHAKE(pk). S is nbar * n
	 * little-endian samples. With MP_CRYPTO_SCA the stored key is longer:
	 * s0 || pk || S0 || SHAKE(pk) || s1 || S1. s is Boolean shares, S is
	 * arithmetic shares modulo 2^D. MP_CRYPTO_FRODO_PRIV is the stored size.
	 */
	#define MP_CRYPTO_FRODO_PRIV_STD (MP_CRYPTO_FRODO_SS + MP_CRYPTO_FRODO_PUB + (2u * MP_CRYPTO_FRODO_N * MP_CRYPTO_FRODO_NBAR) + MP_CRYPTO_FRODO_SS)
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_FRODO_PRIV (MP_CRYPTO_FRODO_PRIV_STD + MP_CRYPTO_FRODO_SS + (2u * MP_CRYPTO_FRODO_N * MP_CRYPTO_FRODO_NBAR))
	#else
		#define MP_CRYPTO_FRODO_PRIV MP_CRYPTO_FRODO_PRIV_STD
	#endif
	/** packed B' || packed C, and the salt on the FRODO variant */
	#define MP_CRYPTO_FRODO_CT (MP_CRYPTO_FRODO_C1 + MP_CRYPTO_FRODO_C2 + MP_CRYPTO_FRODO_SALT)
	/**
	 * Static scratch, bytes. Without MP_CRYPTO_SCA: S and E (or Sp and Ep),
	 * four rows of A, and one nbar-by-nbar matrix, 25728 / 39168 / 53888 at
	 * levels 640 / 976 / 1344. With MP_CRYPTO_SCA the second share of S', E'
	 * and of that matrix is kept too, plus the refresh masks of S:
	 * 56576 / 86144 / 118528. The sum does not fit a 16-bit int, so the
	 * masked figure is an unsigned long; each buffer on its own still fits.
	 * MP_CRYPTO_SCA_SHUFFLE keeps its permutations in the four-row buffer
	 * (one row of A, the row order, the column order) or on the stack for
	 * a 64-coefficient pass, so this figure does not grow. The figure is
	 * one workspace. The module keeps MP_CRYPTO_FRODO_SLOTS of them.
	 */
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_FRODO_SCRATCH ((32ul * MP_CRYPTO_FRODO_N) + (32ul * MP_CRYPTO_FRODO_N) + (8ul * MP_CRYPTO_FRODO_N) + (2ul * MP_CRYPTO_FRODO_N * MP_CRYPTO_FRODO_NBAR) + 256ul)
	#else
		#define MP_CRYPTO_FRODO_SCRATCH ((40u * MP_CRYPTO_FRODO_N) + 128u)
	#endif

	/** @} */

	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_FRODO_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 */
	/**
	 * Key pair from seed, which is s || seedSE || z (MP_CRYPTO_FRODO_SEED bytes).
	 * FALSE when the seed length is wrong. With MP_CRYPTO_SCA, FALSE also when
	 * the mask generator has no entropy (priv is not written). A successful
	 * masked priv holds s and S as shares: seedSE is expanded with masked
	 * SHAKE, S and E are sampled on shares, and B is opened into the public key.
	 * S is never reassembled.
	 */
	mp_ret_t mp_crypto_frodo_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * Encapsulation. coins is mu, and the salt on the FRODO variant.
	 * Writes the shared secret and the ciphertext. Returns the ciphertext length, or 0 when coins has the wrong length.
	 * With MP_CRYPTO_SCA and MP_CRYPTO_SCA_ENCAPS, mu, the noise and both
	 * matrix products stay on shares; the ciphertext and the shared secret
	 * are opened at the end. That option is off by default. 0 also when
	 * that path has no entropy, and then nothing is written. The coins
	 * themselves arrive in the clear: mu is split here.
	 */
	unsigned int mp_crypto_frodo_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * Encapsulation that draws the coins. Same lengths, same workspace, same
	 * results as mp_crypto_frodo_encaps. Returns the ciphertext length, or
	 * 0 when a length is wrong or the draw fails; ss and ct are not written
	 * then. With MP_CRYPTO_SCA and MP_CRYPTO_SCA_ENCAPS, mu is two shares
	 * from independent draws (mp_crypto_rng_bytes, then the mask generator)
	 * and those shares are never combined. The salt is drawn in the clear:
	 * the ciphertext carries it. Otherwise the coins are drawn, passed to
	 * encapsulation and wiped. Without the RNG module the draw fails.
	 */
	unsigned int mp_crypto_frodo_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * Decapsulation. priv is [in,out]. With MP_CRYPTO_SCA the refreshed shares
	 * of S and s are written in one pass after the operation succeeds: every
	 * share 0, then every share 1. That pass is not power-loss safe. A caller
	 * that persists the key uses mp_crypto_frodo_decaps_to and two slots.
	 * NO, with ss not written, when ctlen is not the ciphertext length, the
	 * stored SHAKE(pk) does not match the public key in priv, or
	 * (MP_CRYPTO_SCA) the mask generator has no entropy. A missing entropy
	 * source leaves priv untouched. YES otherwise: a rejected ciphertext
	 * yields the implicit-rejection secret.
	 */
	mp_bool_t mp_crypto_frodo_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/**
	 * Decapsulation into a second slot. priv is not modified. With
	 * MP_CRYPTO_SCA the refreshed shares are written in one pass, share 0
	 * then share 1, into priv_out. Two persistent slots: decapsulate into
	 * the spare one, then publish it. The live slot stays valid if power
	 * is lost during the write. Without MP_CRYPTO_SCA, priv_out receives a
	 * copy of priv. The same buffer for both is the in-place decapsulation.
	 * NO, with neither ss nor priv_out written, in the same cases as
	 * mp_crypto_frodo_decaps, and when priv_out is missing or privoutsize
	 * is short.
	 */
	mp_bool_t mp_crypto_frodo_decaps_to(void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Standard secret key to masked shares. std is exactly
		 * MP_CRYPTO_FRODO_PRIV_STD bytes; priv holds at least
		 * MP_CRYPTO_FRODO_PRIV. FALSE, and priv is not written, when a length
		 * is wrong or the mask generator has no entropy.
		 */
		mp_ret_t mp_crypto_frodo_priv_import(const void *std, unsigned int stdlen, void *priv, unsigned int privsize);
		/**
		 * Masked secret key back to the standard layout, for a test or a
		 * backup. priv is exactly MP_CRYPTO_FRODO_PRIV bytes; std holds at
		 * least MP_CRYPTO_FRODO_PRIV_STD. FALSE, and std is not written, when
		 * a length is wrong.
		 */
		mp_ret_t mp_crypto_frodo_priv_export(const void *priv, unsigned int privlen, void *std, unsigned int stdsize);
	#endif
	/**
	 * Fuse path. A series accelerator provides mp_arch_frodo_decaps_fuse().
	 * Prints once and returns NO when this series has none.
	 */
	mp_bool_t mp_crypto_frodo_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_ARCH_FRODO
		mp_bool_t mp_arch_frodo_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss);
	#endif

#endif
#endif
