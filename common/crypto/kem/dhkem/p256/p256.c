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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_P256

#include <crypto/ct.h>
#include <crypto/mask.h>
#include <crypto/weierstrass.h>
#include <crypto/hkdf.h>
#include <crypto/kem.h>

/**
@defgroup mpCommonP256 P-256 KEM
@ingroup mpCommon
@brief DHKEM(P-256, HKDF-SHA256). Point arithmetic is mp_crypto_weierstrass.
@{
*/

static const uint8_t _suite[5] = { 'K', 'E', 'M', 0x00, 0x10 };

#define _IKM_MAX 64u
#define _LABELED_EXTRACT_MAX (7u + 5u + 7u + _IKM_MAX)
#define _LABELED_EXPAND_MAX (2u + 7u + 5u + 9u + 1u)

/** 1 when the two buffers overlap. Length 0 does not overlap. */
static int _overlap(const void *a, unsigned int alen, const void *b, unsigned int blen) {
	const uint8_t *x = a;
	const uint8_t *y = b;

	if(!a || !b || !alen || !blen)
		return(0);
	return(x < y + blen && y < x + alen);
}

/** OR of every byte. Zero means the Diffie-Hellman output is the all-zero string. */
static uint32_t _or_bytes(const uint8_t *p, unsigned int n) {
	uint32_t acc = 0;
	unsigned int i;

	for(i = 0; i < n; i++)
		acc |= p[i];
	return(acc);
}

#ifdef MP_CRYPTO_SCA
/** Fail closed before any write when mask entropy is missing. */
static mp_bool_t _sca_ready(void) {
	mp_crypto_mask_rng_t rng;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	mp_crypto_mask_stop(&rng);
	return(YES);
}
#endif

/**
 * RFC 9180 LabeledExtract("", label, ikm) with the DHKEM suite.
 * salt is empty, so HKDF supplies HashLen zero bytes.
 */
static unsigned int _labeled_extract(const char *label, unsigned int labellen, const uint8_t *ikm, unsigned int ikmlen, uint8_t *prk) {
	uint8_t labeled[_LABELED_EXTRACT_MAX];
	unsigned int n, prkLen;

	if(!label || !ikm || !prk || !ikmlen || ikmlen > _IKM_MAX || labellen > 7u)
		return(0);
	n = 0;
	memcpy(labeled + n, "HPKE-v1", 7);
	n += 7;
	memcpy(labeled + n, _suite, 5);
	n += 5;
	memcpy(labeled + n, label, labellen);
	n += labellen;
	memcpy(labeled + n, ikm, ikmlen);
	n += ikmlen;
	prkLen = mp_crypto_hkdf_extract("SHA256", NULL, 0, labeled, n, prk);
	mp_crypto_wipe(labeled, sizeof(labeled));
	return(prkLen);
}

/**
 * RFC 9180 LabeledExpand(prk, label, info, L). info is at most one byte
 * (the DeriveKeyPair counter).
 */
static unsigned int _labeled_expand(const uint8_t *prk, unsigned int prkLen, const char *label, unsigned int labellen, const uint8_t *info, unsigned int infolen, uint8_t *out, unsigned int L) {
	uint8_t labeled[_LABELED_EXPAND_MAX];
	unsigned int n, wrote;

	if(!prk || !prkLen || !label || !out || !L || labellen > 9u || infolen > 1u || (infolen && !info))
		return(0);
	labeled[0] = (uint8_t)(L >> 8);
	labeled[1] = (uint8_t)L;
	n = 2;
	memcpy(labeled + n, "HPKE-v1", 7);
	n += 7;
	memcpy(labeled + n, _suite, 5);
	n += 5;
	memcpy(labeled + n, label, labellen);
	n += labellen;
	if(infolen)
		memcpy(labeled + n, info, infolen);
	n += infolen;
	wrote = mp_crypto_hkdf_expand("SHA256", prk, prkLen, labeled, n, out, L);
	mp_crypto_wipe(labeled, sizeof(labeled));
	return(wrote);
}

/**
 * RFC 9180 section 7.1.3 DeriveKeyPair for P-256.
 * bitmask is 0xFF. The loop always walks 256 counters and keeps the first
 * candidate in 1..n-1, so the accept count is not a secret-dependent trip.
 */
static mp_bool_t _derive_sk(const uint8_t *ikm, unsigned int ikmlen, uint8_t sk[32]) {
	const mp_crypto_weierstrass_curve_t *curve = mp_crypto_weierstrass_p256();
	uint8_t prk[32], cand[32], counter;
	unsigned int i;
	uint32_t found = 0;
	mp_bool_t ok = NO;

	if(!ikm || !sk || ikmlen < 32 || ikmlen > _IKM_MAX)
		return(NO);
	if(_labeled_extract("dkp_prk", 7, ikm, ikmlen, prk) != 32) {
		mp_crypto_wipe(prk, sizeof(prk));
		return(NO);
	}
	memset(sk, 0, 32);
	for(i = 0; i < 256u; i++) {
		uint32_t take;

		counter = (uint8_t)i;
		if(_labeled_expand(prk, 32, "candidate", 9, &counter, 1, cand, 32) != 32) {
			mp_crypto_wipe(prk, sizeof(prk));
			mp_crypto_wipe(cand, sizeof(cand));
			mp_crypto_wipe(sk, 32);
			return(NO);
		}
		cand[0] = (uint8_t)(cand[0] & 0xffu);
		take = (mp_crypto_weierstrass_scalar_ok(curve, cand) == YES) ? 1u : 0u;
		take &= (found ^ 1u);
		mp_ct_cmov(sk, cand, 32, take);
		found |= take;
	}
	mp_crypto_wipe(prk, sizeof(prk));
	mp_crypto_wipe(cand, sizeof(cand));
	ok = found ? YES : NO;
	if(mp_ct_public(ok != YES))
		mp_crypto_wipe(sk, 32);
	return(ok);
}

/** Uncompressed SEC1 of sk * G. Writes 65 bytes at pub. */
static mp_bool_t _pk_from_sk(const uint8_t sk[32], uint8_t pub[65]) {
	const mp_crypto_weierstrass_curve_t *curve = mp_crypto_weierstrass_p256();
	uint8_t gx[32], gy[32], x[32], y[32];
	mp_bool_t ok;

	mp_crypto_weierstrass_base(curve, gx, gy);
	ok = mp_crypto_weierstrass_mul_secret(curve, sk, 32, gx, gy, x, y);
	mp_crypto_wipe(gx, sizeof(gx));
	mp_crypto_wipe(gy, sizeof(gy));
	/* The public key is published, so a failed multiply is a public reject. */
	if(mp_ct_public(ok != YES)) {
		mp_crypto_wipe(x, sizeof(x));
		mp_crypto_wipe(y, sizeof(y));
		return(NO);
	}
	pub[0] = 0x04;
	memcpy(pub + 1, x, 32);
	memcpy(pub + 33, y, 32);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	return(YES);
}

/**
 * DH = x-coordinate of sk * pk. pk is uncompressed SEC1, already checked
 * or checked here. FALSE and dh untouched on a bad point or infinity.
 */
static mp_bool_t _dh(const uint8_t sk[32], const uint8_t pk[65], uint8_t dh[32]) {
	const mp_crypto_weierstrass_curve_t *curve = mp_crypto_weierstrass_p256();
	uint8_t x[32], y[32], ox[32], oy[32];
	mp_bool_t ok;

	if(mp_crypto_weierstrass_sec1_ok(curve, pk, 65, MP_CRYPTO_WEIERSTRASS_PUB, x, y) != YES)
		return(NO);
	ok = mp_crypto_weierstrass_mul_secret(curve, sk, 32, x, y, ox, oy);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(oy, sizeof(oy));
	/* RFC 9180 publishes ValidationError when DH is invalid or the identity. */
	if(mp_ct_public((ok != YES) | mp_ct_is_zero(_or_bytes(ox, 32)))) {
		mp_crypto_wipe(ox, sizeof(ox));
		return(NO);
	}
	memcpy(dh, ox, 32);
	mp_crypto_wipe(ox, sizeof(ox));
	return(YES);
}

/**
 * @brief Build a P-256 key pair
 * @param[in] seed DeriveKeyPair ikm, at least 32 bytes
 * @param[in] seedlen Length of seed
 * @param[out] priv 32-byte scalar
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_P256_PRIV
 * @param[out] pub Uncompressed SEC1 public key, 65 bytes
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_P256_PUB
 * @return FALSE when the seed is short, a buffer is short, or derivation fails
 */
mp_ret_t mp_crypto_p256_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	uint8_t sk[32], pk[65];

	if(privsize < MP_CRYPTO_P256_PRIV || pubsize < MP_CRYPTO_P256_PUB)
		return(FALSE);
	if(!seed || !priv || !pub || seedlen < 32 || seedlen > _IKM_MAX)
		return(FALSE);
	if(_overlap(priv, MP_CRYPTO_P256_PRIV, pub, MP_CRYPTO_P256_PUB) || _overlap(priv, MP_CRYPTO_P256_PRIV, seed, seedlen) || _overlap(pub, MP_CRYPTO_P256_PUB, seed, seedlen))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(_sca_ready() != YES)
		return(FALSE);
#endif
	if(_derive_sk(seed, seedlen, sk) != YES)
		return(FALSE);
	if(_pk_from_sk(sk, pk) != YES) {
		mp_crypto_wipe(sk, sizeof(sk));
		mp_crypto_wipe(pk, sizeof(pk));
		return(FALSE);
	}
	memcpy(priv, sk, 32);
	memcpy(pub, pk, 65);
	mp_crypto_wipe(sk, sizeof(sk));
	mp_crypto_wipe(pk, sizeof(pk));
	return(TRUE);
}

/**
 * @brief Encapsulate with DHKEM(P-256, HKDF-SHA256)
 * @param[in] pub Recipient public key, 65 bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_P256_PUB
 * @param[in] coins Ephemeral IKM, 32 bytes
 * @param[in] coinslen Length of coins
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_P256_SS
 * @param[out] ct Ephemeral public key, 65 bytes
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_P256_CT
 * @return 65, or 0
 */
unsigned int mp_crypto_p256_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	const mp_crypto_weierstrass_curve_t *curve = mp_crypto_weierstrass_p256();
	uint8_t sk[32], eph[65], dh[32], ctx[130];
	unsigned int n;

	if(publen != MP_CRYPTO_P256_PUB || sssize < MP_CRYPTO_P256_SS || ctsize < MP_CRYPTO_P256_CT)
		return(0);
	if(!pub || !coins || !ss || !ct || coinslen < 32 || coinslen > _IKM_MAX)
		return(0);
	if(_overlap(ss, MP_CRYPTO_P256_SS, ct, MP_CRYPTO_P256_CT) || _overlap(ss, MP_CRYPTO_P256_SS, pub, publen) || _overlap(ct, MP_CRYPTO_P256_CT, pub, publen) || _overlap(ss, MP_CRYPTO_P256_SS, coins, coinslen) || _overlap(ct, MP_CRYPTO_P256_CT, coins, coinslen))
		return(0);
	if(mp_crypto_weierstrass_sec1_ok(curve, pub, 65, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != YES)
		return(0);
#ifdef MP_CRYPTO_SCA
	if(_sca_ready() != YES)
		return(0);
#endif
	if(_derive_sk(coins, coinslen, sk) != YES)
		return(0);
	if(_pk_from_sk(sk, eph) != YES || _dh(sk, pub, dh) != YES) {
		mp_crypto_wipe(sk, sizeof(sk));
		mp_crypto_wipe(eph, sizeof(eph));
		mp_crypto_wipe(dh, sizeof(dh));
		return(0);
	}
	memcpy(ctx, eph, 65);
	memcpy(ctx + 65, pub, 65);
	n = mp_crypto_dhkem(ss, 32, "SHA256", _suite, dh, 32, ctx, 130);
	if(n == 32)
		memcpy(ct, eph, 65);
	mp_crypto_wipe(sk, sizeof(sk));
	mp_crypto_wipe(eph, sizeof(eph));
	mp_crypto_wipe(dh, sizeof(dh));
	mp_crypto_wipe(ctx, sizeof(ctx));
	return(n == 32 ? 65 : 0);
}

/**
 * @brief Decapsulate with DHKEM(P-256, HKDF-SHA256)
 * @param[in] priv Recipient private key, 32 bytes
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_P256_PRIV
 * @param[in] ct Ephemeral public key
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_P256_SS
 * @return YES when the lengths, the scalar, the point and the DH output are valid
 */
mp_bool_t mp_crypto_p256_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	const mp_crypto_weierstrass_curve_t *curve = mp_crypto_weierstrass_p256();
	uint8_t dh[32], pk[65], ctx[130];
	unsigned int n;

	if(privlen != MP_CRYPTO_P256_PRIV || sssize < MP_CRYPTO_P256_SS)
		return(NO);
	if(!priv || !ct || !ss || ctlen != 65)
		return(NO);
	if(_overlap(ss, MP_CRYPTO_P256_SS, priv, privlen) || _overlap(ss, MP_CRYPTO_P256_SS, ct, ctlen))
		return(NO);
	if(mp_crypto_weierstrass_scalar_ok(curve, priv) != YES)
		return(NO);
	if(mp_crypto_weierstrass_sec1_ok(curve, ct, 65, MP_CRYPTO_WEIERSTRASS_PUB, NULL, NULL) != YES)
		return(NO);
#ifdef MP_CRYPTO_SCA
	if(_sca_ready() != YES)
		return(NO);
#endif
	if(_pk_from_sk(priv, pk) != YES || _dh(priv, ct, dh) != YES) {
		mp_crypto_wipe(pk, sizeof(pk));
		mp_crypto_wipe(dh, sizeof(dh));
		return(NO);
	}
	memcpy(ctx, ct, 65);
	memcpy(ctx + 65, pk, 65);
	n = mp_crypto_dhkem(ss, 32, "SHA256", _suite, dh, 32, ctx, 130);
	mp_crypto_wipe(dh, sizeof(dh));
	mp_crypto_wipe(pk, sizeof(pk));
	mp_crypto_wipe(ctx, sizeof(ctx));
	return(n == 32 ? YES : NO);
}

/**
 * @brief Decapsulate with a fuse slot
 * @param[in] fuse Unused
 * @param[in] wrapped Unused
 * @param[in] wrappedlen Unused
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_P256_SS
 * @return NO: this build has no P-256 fuse
 */
mp_bool_t mp_crypto_p256_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	static mp_bool_t said;

	if(sssize < MP_CRYPTO_P256_SS)
		return(NO);
	if(!ss || (ctlen && !ct))
		return(NO);
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("P256: this build has no fuse");
	}
	return(NO);
}

/**@}*/

#endif
