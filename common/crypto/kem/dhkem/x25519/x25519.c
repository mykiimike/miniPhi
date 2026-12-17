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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_X25519

#include <crypto/ct.h>
#include <crypto/mask.h>
#include <crypto/curve25519.h>

/**
@defgroup mpCommonX25519 X25519 KEM
@ingroup mpCommon
@brief DHKEM(X25519, HKDF-SHA256). The ladder is mp_crypto_curve25519.
@{
*/

static const uint8_t _suite[5] = { 'K', 'E', 'M', 0x00, 0x20 };

/**
 * @brief Build an X25519 key pair
 * @param[in] seed 32-byte private key
 * @param[in] seedlen Length of seed
 * @param[out] priv The same 32 bytes
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_X25519_PRIV
 * @param[out] pub The u-coordinate of the base point
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_X25519_PUB
 * @return FALSE when the seed is shorter than 32 bytes
 */
mp_ret_t mp_crypto_x25519_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	if(privsize < MP_CRYPTO_X25519_PRIV || pubsize < MP_CRYPTO_X25519_PUB)
		return(FALSE);
	if(!seed || !priv || !pub || seedlen < 32)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		uint8_t pk[32];

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(FALSE);
		mp_crypto_curve25519(pk, seed, mp_crypto_curve25519_base, &rng);
		mp_crypto_mask_stop(&rng);
		memcpy(priv, seed, 32);
		memcpy(pub, pk, 32);
		mp_crypto_wipe(pk, sizeof(pk));
		return(TRUE);
	}
#else
	memcpy(priv, seed, 32);
	mp_crypto_x25519(pub, priv, mp_crypto_curve25519_base);
	return(TRUE);
#endif
}

/**
 * @brief Encapsulate with DHKEM(X25519, HKDF-SHA256)
 * @param[in] pub Recipient public key, 32 bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_X25519_PUB
 * @param[in] coins Ephemeral secret, 32 bytes
 * @param[in] coinslen Length of coins
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_X25519_SS
 * @param[out] ct Ephemeral public key, 32 bytes
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_X25519_CT
 * @return 32, or 0
 */
unsigned int mp_crypto_x25519_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	uint8_t dh[32], ctx[64];
	unsigned int n;

	if(publen != MP_CRYPTO_X25519_PUB || sssize < MP_CRYPTO_X25519_SS || ctsize < MP_CRYPTO_X25519_CT)
		return(0);
	if(!pub || !coins || !ss || !ct || coinslen < 32)
		return(0);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		uint8_t eph[32];

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(0);
		mp_crypto_curve25519(eph, coins, mp_crypto_curve25519_base, &rng);
		mp_crypto_curve25519(dh, coins, pub, &rng);
		mp_crypto_mask_stop(&rng);
		memcpy(ct, eph, 32);
		mp_crypto_wipe(eph, sizeof(eph));
	}
#else
	mp_crypto_x25519(ct, coins, mp_crypto_curve25519_base);
	mp_crypto_x25519(dh, coins, pub);
#endif
	memcpy(ctx, ct, 32);
	memcpy(ctx + 32, pub, 32);
	n = mp_crypto_dhkem(ss, 32, "SHA256", _suite, dh, 32, ctx, 64);
	mp_crypto_wipe(dh, sizeof(dh));
	mp_crypto_wipe(ctx, sizeof(ctx));
	return(n);
}

/**
 * @brief Decapsulate with DHKEM(X25519, HKDF-SHA256)
 * @param[in] priv Recipient private key, 32 bytes
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_X25519_PRIV
 * @param[in] ct Ephemeral public key
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_X25519_SS
 * @return YES when ctlen is 32
 */
mp_bool_t mp_crypto_x25519_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	uint8_t dh[32], pk[32], ctx[64];
	unsigned int n;

	if(privlen != MP_CRYPTO_X25519_PRIV || sssize < MP_CRYPTO_X25519_SS)
		return(NO);
	if(!priv || !ct || !ss || ctlen != 32)
		return(NO);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(NO);
		mp_crypto_curve25519(pk, priv, mp_crypto_curve25519_base, &rng);
		mp_crypto_curve25519(dh, priv, ct, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	mp_crypto_x25519(pk, priv, mp_crypto_curve25519_base);
	mp_crypto_x25519(dh, priv, ct);
#endif
	memcpy(ctx, ct, 32);
	memcpy(ctx + 32, pk, 32);
	n = mp_crypto_dhkem(ss, 32, "SHA256", _suite, dh, 32, ctx, 64);
	mp_crypto_wipe(dh, sizeof(dh));
	mp_crypto_wipe(pk, sizeof(pk));
	mp_crypto_wipe(ctx, sizeof(ctx));
	return(n == 32 ? YES : NO);
}

/**
 * @brief Decapsulate with a fuse slot
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_X25519
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_X25519_SS
 * @return NO when this series has no X25519 accelerator
 */
mp_bool_t mp_crypto_x25519_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	static mp_bool_t said;

	if(sssize < MP_CRYPTO_X25519_SS)
		return(NO);
	if(!ss || (ctlen && !ct))
		return(NO);
#ifdef MP_ARCH_X25519
	mp_bool_t ok;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_X25519) != YES)
		return(NO);
#endif
	ok = mp_arch_x25519_decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	if(ok != YES && __atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("X25519: the accelerator refused the fuse");
	}
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("X25519: this build has no fuse");
	}
	return(NO);
#endif
}

/**@}*/

#endif
