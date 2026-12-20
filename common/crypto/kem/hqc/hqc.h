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
#ifdef SUPPORT_COMMON_CRYPTO_KEM_HQC

#ifndef _HAVE_MP_COMMON_HQC_H
	#define _HAVE_MP_COMMON_HQC_H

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
	 * @defgroup mpCommonHqc HQC
	 * @{
	 */

	#ifndef MP_CRYPTO_HQC_LEVEL
		#define MP_CRYPTO_HQC_LEVEL 1
	#endif
	/**
	 * Workspaces. Operations on different cores at once; a caller never
	 * fails for lack of one, it waits.
	 */
	#ifndef MP_CRYPTO_HQC_SLOTS
		#define MP_CRYPTO_HQC_SLOTS 1
	#endif
	#if MP_CRYPTO_HQC_SLOTS < 1 || MP_CRYPTO_HQC_SLOTS > 4
		#error MP_CRYPTO_HQC_SLOTS is 1 to 4
	#endif

	#if MP_CRYPTO_HQC_LEVEL == 1
		#define MP_CRYPTO_HQC_LABEL "HQC-1"
		#define MP_CRYPTO_HQC_N 17669u
		#define MP_CRYPTO_HQC_N1 46u
		#define MP_CRYPTO_HQC_N1N2 17664u
		#define MP_CRYPTO_HQC_OMEGA 67u
		#define MP_CRYPTO_HQC_OMEGA_E 76u
		#define MP_CRYPTO_HQC_OMEGA_R 76u
		#define MP_CRYPTO_HQC_T 15u
		#define MP_CRYPTO_HQC_K 16u
		#define MP_CRYPTO_HQC_MU 243079u
		#define MP_CRYPTO_HQC_THRESHOLD 16767881u
	#elif MP_CRYPTO_HQC_LEVEL == 3
		#define MP_CRYPTO_HQC_LABEL "HQC-3"
		#define MP_CRYPTO_HQC_N 35851u
		#define MP_CRYPTO_HQC_N1 56u
		#define MP_CRYPTO_HQC_N1N2 35840u
		#define MP_CRYPTO_HQC_OMEGA 101u
		#define MP_CRYPTO_HQC_OMEGA_E 114u
		#define MP_CRYPTO_HQC_OMEGA_R 114u
		#define MP_CRYPTO_HQC_T 16u
		#define MP_CRYPTO_HQC_K 24u
		#define MP_CRYPTO_HQC_MU 119800u
		#define MP_CRYPTO_HQC_THRESHOLD 16742417u
	#elif MP_CRYPTO_HQC_LEVEL == 5
		#define MP_CRYPTO_HQC_LABEL "HQC-5"
		#define MP_CRYPTO_HQC_N 57637u
		#define MP_CRYPTO_HQC_N1 90u
		#define MP_CRYPTO_HQC_N1N2 57600u
		#define MP_CRYPTO_HQC_OMEGA 132u
		#define MP_CRYPTO_HQC_OMEGA_E 150u
		#define MP_CRYPTO_HQC_OMEGA_R 150u
		#define MP_CRYPTO_HQC_T 29u
		#define MP_CRYPTO_HQC_K 32u
		#define MP_CRYPTO_HQC_MU 74517u
		#define MP_CRYPTO_HQC_THRESHOLD 16772367u
	#else
		#error MP_CRYPTO_HQC_LEVEL must be 1, 3 or 5
	#endif

	#define MP_CRYPTO_HQC_SALT 16u
	/** Reed-Solomon message, PARAM_K bytes */
	#define MP_CRYPTO_HQC_MSG MP_CRYPTO_HQC_K
	#define MP_CRYPTO_HQC_VEC_N ((MP_CRYPTO_HQC_N + 7u) / 8u)
	#define MP_CRYPTO_HQC_VEC_N1N2 (MP_CRYPTO_HQC_N1N2 / 8u)
	/** seed_ek || s */
	#define MP_CRYPTO_HQC_PUB (32u + MP_CRYPTO_HQC_VEC_N)
	/** standard decapsulation key: seed_kem */
	#define MP_CRYPTO_HQC_PRIV_PLAIN 32u
	/**
	 * With MP_CRYPTO_SCA the stored key is two 32-byte Boolean shares of
	 * seed_kem, then the public encapsulation key. That cache is not
	 * exported. Decapsulation recomputes it from the shares and uses the
	 * recomputed bytes. Unmasked, the key is seed_kem. Masked sizes are
	 * 2305, 4578 and 7301 bytes. The plain encoding stays 32 bytes.
	 *
	 * The in-place refresh of the shares can tear. Persistent storage
	 * keeps two slots and a sequence counter and calls
	 * mp_crypto_hqc_decaps_to, publishing the new slot only after YES.
	 * A torn ek cache is harmless: the next decapsulation recomputes ek.
	 * A torn share pair is a different seed, which the caller detects by
	 * not switching to a slot that did not return YES. A per-share
	 * checksum is not stored. It would grow the masked key, and a failed
	 * check cannot build the implicit-rejection secret.
	 */
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_HQC_PRIV (64u + MP_CRYPTO_HQC_PUB)
	#else
		#define MP_CRYPTO_HQC_PRIV MP_CRYPTO_HQC_PRIV_PLAIN
	#endif
	/** u || v || salt */
	#define MP_CRYPTO_HQC_CT (MP_CRYPTO_HQC_VEC_N + MP_CRYPTO_HQC_VEC_N1N2 + MP_CRYPTO_HQC_SALT)
	#define MP_CRYPTO_HQC_SS 32u
	/** seed_kem, the bytes key generation draws from the RNG */
	#define MP_CRYPTO_HQC_SEED 32u
	/** message m, then the salt. Encapsulation draws them in that order. */
	#define MP_CRYPTO_HQC_COINS (MP_CRYPTO_HQC_MSG + MP_CRYPTO_HQC_SALT)
	/**
	 * One workspace, bytes. MP_CRYPTO_HQC_SLOTS copies of it. Unmasked:
	 * four vectors, the cyclic extension, two supports, two ciphertext
	 * buffers, the SHAKE context and the rejection buffer (4*omega
	 * candidates for y and the same again for x). 22938, 44508 or 70026
	 * at HQC-1, HQC-3 and HQC-5. The exponent table is a constant. With
	 * MP_CRYPTO_SCA, two more product vectors, the Hadamard workspace,
	 * both shares of that rejection buffer, and the shuffle table:
	 * 39196, 72622 or 111870.
	 */
	#define MP_CRYPTO_HQC_NW ((MP_CRYPTO_HQC_N + 63u) / 64u)
	#define MP_CRYPTO_HQC_SCRATCH_PLAIN ((4u * MP_CRYPTO_HQC_NW * 8u) + ((MP_CRYPTO_HQC_NW + 1u) * 8u) + (2u * MP_CRYPTO_HQC_OMEGA_R * 4u) + (2u * MP_CRYPTO_HQC_CT) + 768u + (2u * 4u * MP_CRYPTO_HQC_OMEGA * 3u))
	#define MP_CRYPTO_HQC_SCRATCH_MASK ((4u * MP_CRYPTO_HQC_NW * 8u) + 3072u + (4u * 4u * MP_CRYPTO_HQC_OMEGA * 3u) + (2u * ((MP_CRYPTO_HQC_VEC_N + 3u) / 4u)))
	#ifdef MP_CRYPTO_SCA
		#define MP_CRYPTO_HQC_SCRATCH (MP_CRYPTO_HQC_SCRATCH_PLAIN + MP_CRYPTO_HQC_SCRATCH_MASK)
	#else
		#define MP_CRYPTO_HQC_SCRATCH MP_CRYPTO_HQC_SCRATCH_PLAIN
	#endif
	/**
	 * Masked encapsulation. 0 leaves mp_crypto_hqc_encaps on the unmasked
	 * path. It has an effect only together with MP_CRYPTO_SCA.
	 */
	#ifndef MP_CRYPTO_SCA_ENCAPS
		#define MP_CRYPTO_SCA_ENCAPS 0
	#endif

	/** @} */

	/*
	 * Every buffer has a size. An input (pub, priv, ct) must be exactly
	 * MP_CRYPTO_HQC_PUB, _PRIV or _CT bytes, an output at least that many;
	 * otherwise nothing is written and the call returns FALSE, 0 or NO.
	 * A buffer the call writes must be disjoint from every buffer it
	 * reads. Two read-only inputs may overlap. Overlap returns the
	 * failure value and writes nothing.
	 */
	/**
	 * Key pair from seed_kem, MP_CRYPTO_HQC_SEED bytes. The public key is
	 * seed_ek || s. The private key is seed_kem. Invalid arguments,
	 * exhaustion of the fixed sampling budget or unavailable masks return
	 * FALSE without writing either key. seed, priv and pub must be
	 * pairwise disjoint: the unmasked path writes pub before it copies
	 * the seed into priv. With MP_CRYPTO_SCA the stored private key is
	 * two 32-byte shares of seed_kem followed by the public key. Export
	 * returns the 32-byte seed_kem.
	 */
	mp_ret_t mp_crypto_hqc_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize);
	/**
	 * Encapsulation. coins is the message (MP_CRYPTO_HQC_MSG bytes) then
	 * the 16-byte salt. Returns the ciphertext length, or 0. The shared
	 * secret is the first 32 bytes of G. pub and coins are read-only and
	 * may overlap. Each must be disjoint from ss and from ct, and ss must
	 * be disjoint from ct. coins is copied into the salt field of ct.
	 */
	unsigned int mp_crypto_hqc_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * Encapsulation that draws its own coins: the message, then the salt,
	 * one draw of MP_CRYPTO_HQC_COINS bytes, wiped after the call. Returns
	 * the ciphertext length, or 0 when a draw fails or a length is wrong.
	 * pub, ss and ct must be pairwise disjoint.
	 */
	unsigned int mp_crypto_hqc_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize);
	/**
	 * YES when ctlen is the ciphertext length. A rejected ciphertext still
	 * writes a shared secret, the output of J. Exhaustion while regenerating
	 * a support also selects J, without changing the return status.
	 * With MP_CRYPTO_SCA, priv is in the masked layout and is written:
	 * the shares are refreshed, and the ek cache is replaced when it
	 * differs from the public key recomputed from those shares. H and the
	 * re-encryption use the recomputed key, so a corrupted cache does not
	 * change the shared secret of an honest ciphertext. priv, ct and ss
	 * must be pairwise disjoint. NO, and ss is left untouched, on invalid
	 * arguments, overlap, or when the mask generator fails.
	 */
	mp_bool_t mp_crypto_hqc_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	/**
	 * As mp_crypto_hqc_decaps(), but priv is only read and the key is
	 * written to priv_out (an unchanged copy without MP_CRYPTO_SCA).
	 * With MP_CRYPTO_SCA, priv_out receives refreshed shares and the
	 * recomputed ek. The used ranges of priv, priv_out and ss must be
	 * pairwise disjoint. Overlap returns NO and neither output is written.
	 * This is the call persistent storage uses: two slots, switch only
	 * after YES.
	 */
	mp_bool_t mp_crypto_hqc_decaps_to(void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
#ifdef MP_CRYPTO_SCA
	/**
	 * Standard private key (MP_CRYPTO_HQC_PRIV_PLAIN bytes) into the masked
	 * layout. FALSE, and priv untouched, when an argument is invalid, the
	 * fixed sampling budget is exhausted or the mask generator has no entropy.
	 * plain and priv may be the same pointer. The 32-byte seed is copied
	 * aside before priv is written. Any other overlap returns FALSE.
	 */
	mp_ret_t mp_crypto_hqc_priv_import(void *priv, unsigned int privsize, const void *plain, unsigned int plainlen);
	/**
	 * Masked private key back to the standard encoding. FALSE when a length
	 * is wrong or priv overlaps plain. Both shares are read while this
	 * caller holds a workspace.
	 */
	mp_ret_t mp_crypto_hqc_priv_export(const void *priv, unsigned int privlen, void *plain, unsigned int plainsize);
#endif
	/** Prints once and returns NO when this series has no HQC accelerator.
	 * ct must be non-NULL and ctlen must be MP_CRYPTO_HQC_CT. */
	mp_bool_t mp_crypto_hqc_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize);
	#ifdef MP_ARCH_HQC
		mp_bool_t mp_arch_hqc_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss);
	#endif

#endif
#endif
