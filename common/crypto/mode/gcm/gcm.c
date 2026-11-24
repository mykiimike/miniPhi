/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */
#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_MODE_GCM

#include <crypto/ct.h>
#include <string.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonModeGcm GCM

@ingroup mpCommon

@brief Galois/Counter Mode, an AEAD over a 128-bit block cipher

The IV is 12 bytes: J0 = IV || 0x00000001. The hash subkey H is the
encryption of the zero block. The ciphertext is CTR (inc32 on the counter)
and the tag is GHASH over the AAD and the ciphertext, encrypted with J0.

A (key, nonce) pair must never be repeated: the ciphertext is a stream and
the tag is forgeable under reuse. This module does not mint nonces. The
caller fills the 12-byte IV and keeps it unique for the key; mp_crypto_rng_bytes()
is the RNG when the build carries one.

Streaming (mp_crypto_cipher_mode_init/update/final) encrypts only. init()
with encrypt FALSE returns FALSE: a streaming decrypt would hand the caller
plaintext before the tag exists. Decryption is mp_crypto_gcm_open(), which
GHASHes the ciphertext, compares the tag, and only then decrypts. A mismatch
wipes the output and returns FALSE.

Lengths are byte counts in uint64_t. SP 800-38D allows at most 2^39-256 bits
of plaintext, which is 2^36-32 bytes, and that is also 2^32-2 blocks: the
next inc32 would wrap the 32-bit counter. AAD bit length must fit the 64-bit
GHASH field (at most 2^61-1 bytes). A longer buffer is refused before it is
read. The length block is the 64-bit big-endian bit lengths.

GHASH multiplies in GF(2^128) with BearSSL's ctmul32: 32-bit carryless
products of nibble-masked words (low 32 bits, through mp_ct_mul), a
bit-reversal, and the NIST reduction. No table is indexed by H or by the
data. There is no hardware GHASH path in this module.

@{
*/

static uint32_t _mp_crypto_gcm_be32(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void _mp_crypto_gcm_be32_put(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

/* bit reverse of a 32-bit word; every step is a fixed shift and a mask */
static uint32_t _mp_crypto_gcm_rev32(uint32_t x) {
	x = ((x & 0x55555555u) << 1) | ((x >> 1) & 0x55555555u);
	x = ((x & 0x33333333u) << 2) | ((x >> 2) & 0x33333333u);
	x = ((x & 0x0F0F0F0Fu) << 4) | ((x >> 4) & 0x0F0F0F0Fu);
	x = ((x & 0x00FF00FFu) << 8) | ((x >> 8) & 0x00FF00FFu);
	return((x << 16) | (x >> 16));
}

/* carryless 32x32 -> low 32 bits, by splitting each word into 4 bit lanes */
static uint32_t _mp_crypto_gcm_bmul32(uint32_t x, uint32_t y) {
	uint32_t x0, x1, x2, x3;
	uint32_t y0, y1, y2, y3;
	uint32_t z0, z1, z2, z3;

	x0 = x & 0x11111111u;
	x1 = x & 0x22222222u;
	x2 = x & 0x44444444u;
	x3 = x & 0x88888888u;
	y0 = y & 0x11111111u;
	y1 = y & 0x22222222u;
	y2 = y & 0x44444444u;
	y3 = y & 0x88888888u;
	z0 = (uint32_t)mp_ct_mul(x0, y0) ^ (uint32_t)mp_ct_mul(x1, y3) ^ (uint32_t)mp_ct_mul(x2, y2) ^ (uint32_t)mp_ct_mul(x3, y1);
	z1 = (uint32_t)mp_ct_mul(x0, y1) ^ (uint32_t)mp_ct_mul(x1, y0) ^ (uint32_t)mp_ct_mul(x2, y3) ^ (uint32_t)mp_ct_mul(x3, y2);
	z2 = (uint32_t)mp_ct_mul(x0, y2) ^ (uint32_t)mp_ct_mul(x1, y1) ^ (uint32_t)mp_ct_mul(x2, y0) ^ (uint32_t)mp_ct_mul(x3, y3);
	z3 = (uint32_t)mp_ct_mul(x0, y3) ^ (uint32_t)mp_ct_mul(x1, y2) ^ (uint32_t)mp_ct_mul(x2, y1) ^ (uint32_t)mp_ct_mul(x3, y0);
	z0 &= 0x11111111u;
	z1 &= 0x22222222u;
	z2 &= 0x44444444u;
	z3 &= 0x88888888u;
	return(z0 | z1 | z2 | z3);
}

/* X * Y in GF(2^128), NIST bit order. out may alias X or Y. */
static void _mp_crypto_gmul(const uint8_t *X, const uint8_t *Y, uint8_t *out) {
	uint32_t yw[4], hw[4], hwr[4];
	uint32_t a[18], b[18], c[18];
	uint32_t d0, d1, d2, d3, d4, d5, d6, d7;
	uint32_t zw[8];
	uint8_t raw[16];
	int i;

	yw[3] = _mp_crypto_gcm_be32(X);
	yw[2] = _mp_crypto_gcm_be32(X + 4);
	yw[1] = _mp_crypto_gcm_be32(X + 8);
	yw[0] = _mp_crypto_gcm_be32(X + 12);
	hw[3] = _mp_crypto_gcm_be32(Y);
	hw[2] = _mp_crypto_gcm_be32(Y + 4);
	hw[1] = _mp_crypto_gcm_be32(Y + 8);
	hw[0] = _mp_crypto_gcm_be32(Y + 12);
	hwr[3] = _mp_crypto_gcm_rev32(hw[3]);
	hwr[2] = _mp_crypto_gcm_rev32(hw[2]);
	hwr[1] = _mp_crypto_gcm_rev32(hw[1]);
	hwr[0] = _mp_crypto_gcm_rev32(hw[0]);

	/* Karatsuba 128x128 as three 64x64, each three 32x32, twice (plain and bit-reversed) */
	a[0] = yw[0];
	a[1] = yw[1];
	a[2] = yw[2];
	a[3] = yw[3];
	a[4] = a[0] ^ a[1];
	a[5] = a[2] ^ a[3];
	a[6] = a[0] ^ a[2];
	a[7] = a[1] ^ a[3];
	a[8] = a[6] ^ a[7];
	a[9] = _mp_crypto_gcm_rev32(yw[0]);
	a[10] = _mp_crypto_gcm_rev32(yw[1]);
	a[11] = _mp_crypto_gcm_rev32(yw[2]);
	a[12] = _mp_crypto_gcm_rev32(yw[3]);
	a[13] = a[9] ^ a[10];
	a[14] = a[11] ^ a[12];
	a[15] = a[9] ^ a[11];
	a[16] = a[10] ^ a[12];
	a[17] = a[15] ^ a[16];

	b[0] = hw[0];
	b[1] = hw[1];
	b[2] = hw[2];
	b[3] = hw[3];
	b[4] = b[0] ^ b[1];
	b[5] = b[2] ^ b[3];
	b[6] = b[0] ^ b[2];
	b[7] = b[1] ^ b[3];
	b[8] = b[6] ^ b[7];
	b[9] = hwr[0];
	b[10] = hwr[1];
	b[11] = hwr[2];
	b[12] = hwr[3];
	b[13] = b[9] ^ b[10];
	b[14] = b[11] ^ b[12];
	b[15] = b[9] ^ b[11];
	b[16] = b[10] ^ b[12];
	b[17] = b[15] ^ b[16];

	for(i = 0; i < 18; i++)
		c[i] = _mp_crypto_gcm_bmul32(a[i], b[i]);

	c[4] ^= c[0] ^ c[1];
	c[5] ^= c[2] ^ c[3];
	c[8] ^= c[6] ^ c[7];
	c[13] ^= c[9] ^ c[10];
	c[14] ^= c[11] ^ c[12];
	c[17] ^= c[15] ^ c[16];

	d0 = c[0];
	d1 = c[4] ^ (_mp_crypto_gcm_rev32(c[9]) >> 1);
	d2 = c[1] ^ c[0] ^ c[2] ^ c[6] ^ (_mp_crypto_gcm_rev32(c[13]) >> 1);
	d3 = c[4] ^ c[5] ^ c[8] ^ (_mp_crypto_gcm_rev32(c[10] ^ c[9] ^ c[11] ^ c[15]) >> 1);
	d4 = c[2] ^ c[1] ^ c[3] ^ c[7] ^ (_mp_crypto_gcm_rev32(c[13] ^ c[14] ^ c[17]) >> 1);
	d5 = c[5] ^ (_mp_crypto_gcm_rev32(c[11] ^ c[10] ^ c[12] ^ c[16]) >> 1);
	d6 = c[3] ^ (_mp_crypto_gcm_rev32(c[14]) >> 1);
	d7 = _mp_crypto_gcm_rev32(c[12]) >> 1;

	zw[0] = d0 << 1;
	zw[1] = (d1 << 1) | (d0 >> 31);
	zw[2] = (d2 << 1) | (d1 >> 31);
	zw[3] = (d3 << 1) | (d2 >> 31);
	zw[4] = (d4 << 1) | (d3 >> 31);
	zw[5] = (d5 << 1) | (d4 >> 31);
	zw[6] = (d6 << 1) | (d5 >> 31);
	zw[7] = (d7 << 1) | (d6 >> 31);
	for(i = 0; i < 4; i++) {
		uint32_t lw = zw[i];
		zw[i + 4] ^= lw ^ (lw >> 1) ^ (lw >> 2) ^ (lw >> 7);
		zw[i + 3] ^= (lw << 31) ^ (lw << 30) ^ (lw << 25);
	}

	_mp_crypto_gcm_be32_put(raw, zw[7]);
	_mp_crypto_gcm_be32_put(raw + 4, zw[6]);
	_mp_crypto_gcm_be32_put(raw + 8, zw[5]);
	_mp_crypto_gcm_be32_put(raw + 12, zw[4]);
	memcpy(out, raw, 16);

	mp_crypto_wipe(yw, sizeof(yw));
	mp_crypto_wipe(hw, sizeof(hw));
	mp_crypto_wipe(hwr, sizeof(hwr));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(zw, sizeof(zw));
	mp_crypto_wipe(raw, sizeof(raw));
}

#ifndef MP_CRYPTO_SCA
/* S = (S XOR B) * H, H lives in m->tag */
static void _mp_crypto_ghash_block(mp_crypto_cipher_mode_t *m, const uint8_t *B) {
	uint8_t x[MP_CRYPTO_MODE_BLOCK_MAX];
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++)
		x[i] = (uint8_t)(m->auth[i] ^ B[i]);
	_mp_crypto_gmul(x, m->tag, m->auth);
	mp_crypto_wipe(x, sizeof(x));
}
#endif

/* [aadBits]_64 || [ctBits]_64, both big-endian. Byte counts, not bits. */
static void _mp_crypto_gcm_lenblock(uint8_t lb[MP_CRYPTO_MODE_BLOCK_MAX], uint64_t aadBytes, uint64_t ctBytes) {
	uint64_t ab = aadBytes << 3;
	uint64_t cb = ctBytes << 3;
	int i;

	for(i = 7; i >= 0; i--)
		lb[7 - i] = (uint8_t)(ab >> (i * 8));
	for(i = 7; i >= 0; i--)
		lb[15 - i] = (uint8_t)(cb >> (i * 8));
}

static int _mp_crypto_gcm_lens_ok(uint64_t aadBytes, uint64_t dataBytes) {
	if(dataBytes > MP_CRYPTO_GCM_MAX)
		return(0);
	if(aadBytes > MP_CRYPTO_GCM_AAD_MAX)
		return(0);
	return(1);
}

/* increment the rightmost 32 bits of the counter (big-endian) */
static void _mp_crypto_gcm_inc32(uint8_t *c) {
	int i;

	for(i = 15; i >= 12; i--) {
		if(++c[i])
			break;
	}
}

static int _mp_crypto_gcm_counter_live(const uint8_t *c) {
	return((c[12] | c[13] | c[14] | c[15]) != 0);
}

static unsigned int _mp_crypto_gcm_piece(uint64_t left) {
	return(left > 4096u ? 4096u : (unsigned int)left);
}

static void _mp_crypto_gcm_wipe_len(void *p, uint64_t n) {
	uint8_t *b = (uint8_t *)p;

	if(!p)
		return;
	while(n) {
		unsigned int k = _mp_crypto_gcm_piece(n);
		mp_crypto_wipe(b, k);
		b += k;
		n -= k;
	}
}

#ifndef MP_CRYPTO_SCA
static void _mp_crypto_gcm_absorb(mp_crypto_cipher_mode_t *m, const uint8_t *p, unsigned int n) {
	while(n--) {
		m->buf[m->leftover++] = *p++;
		if(m->leftover == MP_CRYPTO_MODE_BLOCK_MAX) {
			_mp_crypto_ghash_block(m, m->buf);
			m->leftover = 0;
		}
	}
}
#endif

#ifdef MP_CRYPTO_SCA
static int _ghash_block_sca(mp_crypto_cipher_mode_t *m, mp_crypto_mask_rng_t *rng, const uint8_t *B);
static int _gcm_absorb_sca(mp_crypto_cipher_mode_t *m, const uint8_t *p, unsigned int n);
static mp_ret_t _gcm_prime(mp_crypto_cipher_mode_t *m, mp_crypto_cipher_t *cipher, const uint8_t *iv);
static mp_ret_t _gcm_finish(mp_crypto_cipher_mode_t *m, uint8_t *tag);
#endif

static void _mp_crypto_gcm_close_aad(mp_crypto_cipher_mode_t *m) {
	if(m->phase != 0)
		return;
	if(m->leftover) {
		while(m->leftover < MP_CRYPTO_MODE_BLOCK_MAX)
			m->buf[m->leftover++] = 0;
#ifdef MP_CRYPTO_SCA
		{
			mp_crypto_mask_rng_t rng;

			if(mp_crypto_mask_start(&rng) != TRUE) {
				m->phase = 3;
				return;
			}
			if(!_ghash_block_sca(m, &rng, m->buf)) {
				mp_crypto_mask_stop(&rng);
				m->phase = 3;
				return;
			}
			mp_crypto_mask_stop(&rng);
		}
#else
		_mp_crypto_ghash_block(m, m->buf);
#endif
		m->leftover = 0;
	}
	m->phase = 1;
}

/* CTR xor. Does not touch the GHASH counters. Refuses a wrapped inc32. */
static unsigned int _mp_crypto_gcm_xor(mp_crypto_cipher_mode_t *m, const uint8_t *in, unsigned int inlen, uint8_t *out) {
	unsigned int written = 0;
	unsigned int k = MP_CRYPTO_MODE_BLOCK_MAX - m->ksLeft;

	while(inlen--) {
		if(m->ksLeft == 0) {
			if(!_mp_crypto_gcm_counter_live(m->iv))
				return(written);
#ifdef MP_CRYPTO_SCA
			if(mp_crypto_cipher_update_block(m->cipher, m->iv, MP_CRYPTO_MODE_BLOCK_MAX, m->ks) != MP_CRYPTO_MODE_BLOCK_MAX)
				return(written);
#else
			mp_crypto_cipher_update_block(m->cipher, m->iv, MP_CRYPTO_MODE_BLOCK_MAX, m->ks);
#endif
			_mp_crypto_gcm_inc32(m->iv);
			m->ksLeft = MP_CRYPTO_MODE_BLOCK_MAX;
			k = 0;
		}
		*out++ = (uint8_t)(*in++ ^ m->ks[k++]);
		m->ksLeft--;
		written++;
	}
	return(written);
}

#ifdef MP_CRYPTO_SCA
#include "gcm_sca.c"
#endif

static mp_ret_t _mp_crypto_gcm_begin(mp_crypto_cipher_mode_t *m, mp_crypto_cipher_t *cipher, const void *iv) {
	uint8_t j0[MP_CRYPTO_MODE_BLOCK_MAX];

	mp_crypto_wipe(m, sizeof(*m));
	m->cipher = cipher;
	m->encrypt = TRUE;
	m->phase = 0;
#ifdef MP_CRYPTO_SCA
	(void)j0;
	if(_gcm_prime(m, cipher, (const uint8_t *)iv) != TRUE)
		return(FALSE);
	return(TRUE);
#else
	/* H = E(0); the wipe left the block zero */
	mp_crypto_cipher_update_block(cipher, m->tag, MP_CRYPTO_MODE_BLOCK_MAX, m->tag);
	memcpy(j0, iv, 12);
	j0[12] = 0;
	j0[13] = 0;
	j0[14] = 0;
	j0[15] = 1;
	/* EK0 = E(J0), the tag mask */
	mp_crypto_cipher_update_block(cipher, j0, MP_CRYPTO_MODE_BLOCK_MAX, m->j0);
	memcpy(m->iv, j0, MP_CRYPTO_MODE_BLOCK_MAX);
	_mp_crypto_gcm_inc32(m->iv);
	mp_crypto_wipe(j0, sizeof(j0));
	return(TRUE);
#endif
}

static mp_ret_t _mp_crypto_gcm_init(mp_crypto_cipher_mode_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen, mp_bool_t encrypt) {
	if(!m || !cipher || !iv || !cipher->algo)
		return(FALSE);
	/* streaming decrypt would emit plaintext before the tag is known */
	if(ivlen != 12 || !encrypt)
		return(FALSE);
	return(_mp_crypto_gcm_begin(m, cipher, iv));
}

static unsigned int _mp_crypto_gcm_update_aad(mp_crypto_cipher_mode_t *m, const void *aad, unsigned int len) {
	if(!m || m->phase != 0 || (len && !aad))
		return(0);
	if(m->aadLen > MP_CRYPTO_GCM_AAD_MAX || (uint64_t)len > MP_CRYPTO_GCM_AAD_MAX - m->aadLen)
		return(0);
	if(len) {
#ifdef MP_CRYPTO_SCA
		if(!_gcm_absorb_sca(m, (const uint8_t *)aad, len))
			return(0);
#else
		_mp_crypto_gcm_absorb(m, (const uint8_t *)aad, len);
#endif
	}
	m->aadLen += len;
	return(len);
}

static unsigned int _mp_crypto_gcm_update(mp_crypto_cipher_mode_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	if(!m || !m->cipher || !m->cipher->algo || (inlen && (!in || !out)))
		return(0);
	if(m->phase == 2)
		return(0);
	if(m->ctrLen > MP_CRYPTO_GCM_MAX || (uint64_t)inlen > MP_CRYPTO_GCM_MAX - m->ctrLen)
		return(0);
	_mp_crypto_gcm_close_aad(m);
#ifdef MP_CRYPTO_SCA
	if(m->phase == 3)
		return(0);
#endif
	if(inlen) {
		if(_mp_crypto_gcm_xor(m, (const uint8_t *)in, inlen, out) != inlen)
			return(0);
#ifdef MP_CRYPTO_SCA
		if(!_gcm_absorb_sca(m, out, inlen))
			return(0);
#else
		_mp_crypto_gcm_absorb(m, out, inlen);
#endif
		m->ctrLen += inlen;
	}
	return(inlen);
}

static unsigned int _mp_crypto_gcm_final(mp_crypto_cipher_mode_t *m, uint8_t *out, uint8_t *tag) {
	if(!m)
		return(0);
	(void)out;
	_mp_crypto_gcm_close_aad(m);
#ifdef MP_CRYPTO_SCA
	if(m->phase == 3 || _gcm_finish(m, tag) != TRUE) {
		m->phase = 3;
		return(0);
	}
	m->phase = 2;
	return(0);
#else
	uint8_t lb[MP_CRYPTO_MODE_BLOCK_MAX];
	unsigned int i;

	if(m->leftover) {
		while(m->leftover < MP_CRYPTO_MODE_BLOCK_MAX)
			m->buf[m->leftover++] = 0;
		_mp_crypto_ghash_block(m, m->buf);
		m->leftover = 0;
	}
	_mp_crypto_gcm_lenblock(lb, m->aadLen, m->ctrLen);
	_mp_crypto_ghash_block(m, lb);
	mp_crypto_wipe(lb, sizeof(lb));
	if(tag) {
		for(i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++)
			tag[i] = (uint8_t)(m->j0[i] ^ m->auth[i]);
	}
	m->phase = 2;
	return(0);
#endif
}

static void _mp_crypto_gcm_free(mp_crypto_cipher_mode_t *m) {
	if(!m)
		return;
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_aes_t *aes = _gcm_aes(m->cipher);

		if(aes)
			mp_crypto_wipe(aes->blockShare, sizeof(aes->blockShare));
	}
#endif
	mp_crypto_wipe(m, sizeof(*m));
}

static int _mp_crypto_gcm_feed_aad(mp_crypto_cipher_mode_t *m, const uint8_t *aad, uint64_t aadlen) {
	uint64_t off = 0;

	while(off < aadlen) {
		unsigned int n = _mp_crypto_gcm_piece(aadlen - off);
		if(_mp_crypto_gcm_update_aad(m, aad + off, n) != n)
			return(0);
		off += n;
	}
	return(1);
}

static int _mp_crypto_gcm_feed_pt(mp_crypto_cipher_mode_t *m, const uint8_t *pt, uint64_t ptlen, uint8_t *ct) {
	uint64_t off = 0;

	while(off < ptlen) {
		unsigned int n = _mp_crypto_gcm_piece(ptlen - off);
		if(_mp_crypto_gcm_update(m, pt + off, n, ct + off) != n)
			return(0);
		off += n;
	}
	return(1);
}

/**
 * @brief Encrypt and authenticate
 *
 * @param[in] cipher AES context already started with the key
 * @param[in] iv 12-byte nonce. A (key, iv) pair must never be repeated.
 *            This function does not draw one; use mp_crypto_rng_bytes() for that.
 * @param[in] ivlen Must be 12
 * @param[in] aad Additional data, or NULL when aadlen is 0
 * @param[in] aadlen AAD bytes, at most MP_CRYPTO_GCM_AAD_MAX
 * @param[in] pt Plaintext, or NULL when ptlen is 0
 * @param[in] ptlen Plaintext bytes, at most MP_CRYPTO_GCM_MAX
 * @param[out] ct At least ptlen bytes, or NULL when ptlen is 0
 * @param[out] tag 16 bytes
 * @return TRUE on success, FALSE when the IV is not 12 bytes or a length is over the limit
 */
mp_ret_t mp_crypto_gcm_seal(mp_crypto_cipher_t *cipher,
		const void *iv, unsigned int ivlen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag) {
	mp_crypto_cipher_mode_t m;

	if(!cipher || !cipher->algo || !iv || !tag)
		return(FALSE);
	if(ivlen != 12)
		return(FALSE);
	if(!_mp_crypto_gcm_lens_ok(aadlen, ptlen))
		return(FALSE);
	if((ptlen && (!pt || !ct)) || (aadlen && !aad))
		return(FALSE);
	if(_mp_crypto_gcm_begin(&m, cipher, iv) != TRUE)
		return(FALSE);
	if(!_mp_crypto_gcm_feed_aad(&m, (const uint8_t *)aad, aadlen) || !_mp_crypto_gcm_feed_pt(&m, (const uint8_t *)pt, ptlen, ct)) {
		if(ptlen && ct)
			_mp_crypto_gcm_wipe_len(ct, ptlen);
		_mp_crypto_gcm_free(&m);
		return(FALSE);
	}
	_mp_crypto_gcm_final(&m, NULL, tag);
#ifdef MP_CRYPTO_SCA
	if(m.phase != 2) {
		if(ptlen && ct)
			_mp_crypto_gcm_wipe_len(ct, ptlen);
		_mp_crypto_gcm_free(&m);
		return(FALSE);
	}
#endif
	_mp_crypto_gcm_free(&m);
	return(TRUE);
}

/**
 * @brief Verify the tag, and only then decrypt
 *
 * GHASH runs over the ciphertext. The tag is compared with mp_ct_memneq.
 * The plaintext is written only when the tag matches. On a mismatch the
 * output is wiped and the function returns FALSE. A length over the
 * SP 800-38D limit returns FALSE before either buffer is read.
 *
 * @param[in] cipher AES context already started with the key
 * @param[in] iv 12-byte nonce, unique for this key. Not generated here.
 * @param[in] ivlen Must be 12
 * @param[in] aad Additional data, or NULL when aadlen is 0
 * @param[in] aadlen AAD bytes
 * @param[in] ct Ciphertext, or NULL when ctlen is 0
 * @param[in] ctlen Ciphertext bytes
 * @param[in] tag 16 bytes
 * @param[out] pt At least ctlen bytes (wiped when the tag does not match)
 * @return TRUE when the tag matches, FALSE otherwise
 */
mp_ret_t mp_crypto_gcm_open(mp_crypto_cipher_t *cipher,
		const void *iv, unsigned int ivlen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag,
		uint8_t *pt) {
	mp_crypto_cipher_mode_t m;
	uint8_t want[MP_CRYPTO_MODE_BLOCK_MAX];
	uint64_t off;
	const uint8_t *c;

	if(!cipher || !cipher->algo || !iv || !tag)
		return(FALSE);
	if(ivlen != 12)
		return(FALSE);
	if(!_mp_crypto_gcm_lens_ok(aadlen, ctlen))
		return(FALSE);
	if((ctlen && (!ct || !pt)) || (aadlen && !aad))
		return(FALSE);
	if(_mp_crypto_gcm_begin(&m, cipher, iv) != TRUE)
		return(FALSE);
	if(!_mp_crypto_gcm_feed_aad(&m, (const uint8_t *)aad, aadlen)) {
		_mp_crypto_gcm_free(&m);
		return(FALSE);
	}
	_mp_crypto_gcm_close_aad(&m);
#ifdef MP_CRYPTO_SCA
	if(m.phase == 3) {
		_mp_crypto_gcm_free(&m);
		return(FALSE);
	}
#endif
	c = (const uint8_t *)ct;
	off = 0;
	while(off < ctlen) {
		unsigned int n = _mp_crypto_gcm_piece(ctlen - off);
#ifdef MP_CRYPTO_SCA
		if(!_gcm_absorb_sca(&m, c + off, n)) {
			_mp_crypto_gcm_free(&m);
			return(FALSE);
		}
#else
		_mp_crypto_gcm_absorb(&m, c + off, n);
#endif
		off += n;
	}
	m.ctrLen = ctlen;
	_mp_crypto_gcm_final(&m, NULL, want);
#ifdef MP_CRYPTO_SCA
	if(m.phase != 2) {
		mp_crypto_wipe(want, sizeof(want));
		_mp_crypto_gcm_free(&m);
		return(FALSE);
	}
#endif
	if(mp_ct_public(mp_ct_memneq(want, tag, MP_CRYPTO_MODE_BLOCK_MAX))) {
		if(ctlen && pt)
			_mp_crypto_gcm_wipe_len(pt, ctlen);
		mp_crypto_wipe(want, sizeof(want));
		_mp_crypto_gcm_free(&m);
		return(FALSE);
	}
	/* counter is still inc32(J0): GHASH did not touch it */
	off = 0;
	while(off < ctlen) {
		unsigned int n = _mp_crypto_gcm_piece(ctlen - off);
		if(_mp_crypto_gcm_xor(&m, c + off, n, pt + off) != n) {
			_mp_crypto_gcm_wipe_len(pt, ctlen);
			mp_crypto_wipe(want, sizeof(want));
			_mp_crypto_gcm_free(&m);
			return(FALSE);
		}
		off += n;
	}
	mp_crypto_wipe(want, sizeof(want));
	_mp_crypto_gcm_free(&m);
	return(TRUE);
}

const mp_crypto_cipher_mode_algo_t mp_crypto_cipher_mode_gcm_algo = {
	"GCM", "GCM",
	12, MP_CRYPTO_MODE_BLOCK_MAX,
	_mp_crypto_gcm_init,
	_mp_crypto_gcm_update,
	_mp_crypto_gcm_update_aad,
	_mp_crypto_gcm_final,
	_mp_crypto_gcm_free,
};

/**@}*/

#endif
