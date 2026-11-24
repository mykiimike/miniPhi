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

#ifdef SUPPORT_COMMON_CRYPTO_MODE_CHACHA20_POLY1305

#include "chacha20_poly1305.h"
#include <crypto/ct.h>
#include <string.h>

/**
@defgroup mpCommonChacha20Poly1305 ChaCha20-Poly1305

@ingroup mpCommon

@brief ChaCha20-Poly1305 AEAD (RFC 8439)

A one-shot AEAD: the one-time Poly1305 key is the first 32 bytes of the
ChaCha20 block 0 keystream, the message is encrypted from block 1, and
the tag is Poly1305 over aad || pad || ct || pad || le64(aad) || le64(ct).

A (key, nonce) pair must never be repeated. The nonce is not generated
here; the caller may fill it with mp_crypto_rng_bytes(). Plaintext longer
than (2^32-1)*64 bytes is refused before the buffer is read: the next
block would reuse counter 0, which is the Poly1305 key. The length words
are 64-bit little-endian byte counts.

Decrypt computes the tag over the ciphertext and compares it with
mp_ct_memneq before any plaintext is written. A mismatch wipes the output.

With MP_CRYPTO_SCA every ChaCha20 call is the masked cipher, so the
long-term key stays in shares. The one-time Poly1305 key is the first 32
bytes of block 0 xored with zeros: it is recombined because that block is
used once, and Poly1305 then runs unmasked. The tag is the public output.
No entropy fails the AEAD before it writes a tag or a plaintext.

@{
*/

static void _le64_put(uint8_t *p, uint64_t v) {
	int i;

	for(i = 0; i < 8; i++)
		p[i] = (uint8_t)(v >> (8 * i));
}

/* 16-byte length block: le64(aad bytes) || le64(ciphertext bytes) */
static void _mp_crypto_cp_lenblock(uint8_t out[16], uint64_t aadlen, uint64_t ctlen) {
	_le64_put(out + 0, aadlen);
	_le64_put(out + 8, ctlen);
}

static unsigned int _cp_piece(uint64_t left) {
	return(left > 4096u ? 4096u : (unsigned int)left);
}

static void _cp_wipe_len(void *p, uint64_t n) {
	uint8_t *b = (uint8_t *)p;

	if(!p)
		return;
	while(n) {
		unsigned int k = _cp_piece(n);
		mp_crypto_wipe(b, k);
		b += k;
		n -= k;
	}
}

static void _cp_poly_feed(mp_crypto_poly1305_t *poly, const uint8_t *data, uint64_t len) {
	uint64_t off = 0;

	while(off < len) {
		unsigned int n = _cp_piece(len - off);
		mp_crypto_poly1305_update(poly, data + off, n);
		off += n;
	}
}

/* feed a buffer to poly1305 then zero-pad to a 16-byte boundary */
static void _cp_poly_feed_pad(mp_crypto_poly1305_t *poly, const void *data, uint64_t len) {
	if(!len)
		return;
	_cp_poly_feed(poly, (const uint8_t *)data, len);
	if((len & 15u) != 0) {
		uint8_t zero[16];
		unsigned int pad = (unsigned int)(16u - (len & 15u));

		mp_crypto_wipe(zero, sizeof(zero));
		mp_crypto_poly1305_update(poly, zero, pad);
	}
}

/* compute the AEAD tag over aad and ciphertext */
static void _cp_poly_tag(mp_crypto_poly1305_t *poly, const uint8_t *otk,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen, uint8_t *tag) {
	uint8_t lens[16];

	mp_crypto_poly1305_init(poly, otk, MP_CRYPTO_POLY1305_KEY);
	_cp_poly_feed_pad(poly, aad, aadlen);
	_cp_poly_feed_pad(poly, ct, ctlen);
	_mp_crypto_cp_lenblock(lens, aadlen, ctlen);
	mp_crypto_poly1305_update(poly, lens, 16);
	mp_crypto_poly1305_final(poly, tag);
	mp_crypto_wipe(lens, sizeof(lens));
}

static int _cp_xor(mp_crypto_chacha20_t *cc, const uint8_t *in, uint64_t len, uint8_t *out) {
	uint64_t off = 0;

	while(off < len) {
		unsigned int n = _cp_piece(len - off);
		if(mp_crypto_chacha20_update_block(cc, in + off, n, out + off) != n)
			return(0);
		off += n;
	}
	return(1);
}

/**
 * @brief Encrypt and authenticate
 */
mp_ret_t mp_crypto_chacha20_poly1305_encrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag) {
	mp_crypto_chacha20_t cc;
	mp_crypto_poly1305_t poly;
	uint8_t otk[32];
	uint8_t zero[32];

	if(!key || keylen != MP_CRYPTO_CHACHA20_POLY1305_KEY || !nonce || noncelen != MP_CRYPTO_CHACHA20_POLY1305_NONCE || !tag)
		return(FALSE);
	if(ptlen > MP_CRYPTO_CHACHA20_POLY1305_MAX)
		return(FALSE);
	if((ptlen && (!ct || !pt)) || (aadlen && !aad))
		return(FALSE);

	mp_crypto_wipe(zero, sizeof(zero));
	if(mp_crypto_chacha20_init(&cc, key, keylen) != TRUE)
		return(FALSE);
	mp_crypto_chacha20_set_nonce(&cc, nonce, noncelen);
	mp_crypto_chacha20_set_counter(&cc, 0);
	/* one-time Poly1305 key = first 32 bytes of block 0, recombined
	 * because this block is used once */
	if(mp_crypto_chacha20_update_block(&cc, zero, 32, otk) != 32) {
		mp_crypto_chacha20_free(&cc);
		mp_crypto_wipe(otk, sizeof(otk));
		mp_crypto_wipe(zero, sizeof(zero));
		return(FALSE);
	}

	mp_crypto_chacha20_set_counter(&cc, 1);
	if(ptlen && !_cp_xor(&cc, (const uint8_t *)pt, ptlen, ct)) {
		_cp_wipe_len(ct, ptlen);
		mp_crypto_chacha20_free(&cc);
		mp_crypto_wipe(otk, sizeof(otk));
		mp_crypto_wipe(zero, sizeof(zero));
		return(FALSE);
	}

	_cp_poly_tag(&poly, otk, aad, aadlen, ct, ptlen, tag);

	mp_crypto_chacha20_free(&cc);
	mp_crypto_wipe(otk, sizeof(otk));
	mp_crypto_wipe(zero, sizeof(zero));
	return(TRUE);
}

/**
 * @brief Verify and decrypt
 *
 * The tag is computed over the ciphertext and compared before the
 * plaintext is written.
 */
mp_ret_t mp_crypto_chacha20_poly1305_decrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag,
		uint8_t *pt) {
	mp_crypto_chacha20_t cc;
	mp_crypto_poly1305_t poly;
	uint8_t otk[32];
	uint8_t zero[32];
	uint8_t want[MP_CRYPTO_CHACHA20_POLY1305_TAG];

	if(!key || keylen != MP_CRYPTO_CHACHA20_POLY1305_KEY || !nonce || noncelen != MP_CRYPTO_CHACHA20_POLY1305_NONCE || !tag)
		return(FALSE);
	if(ctlen > MP_CRYPTO_CHACHA20_POLY1305_MAX)
		return(FALSE);
	if((ctlen && (!ct || !pt)) || (aadlen && !aad))
		return(FALSE);

	mp_crypto_wipe(zero, sizeof(zero));
	if(mp_crypto_chacha20_init(&cc, key, keylen) != TRUE) {
		if(pt && ctlen)
			_cp_wipe_len(pt, ctlen);
		return(FALSE);
	}
	mp_crypto_chacha20_set_nonce(&cc, nonce, noncelen);
	mp_crypto_chacha20_set_counter(&cc, 0);
	if(mp_crypto_chacha20_update_block(&cc, zero, 32, otk) != 32) {
		mp_crypto_chacha20_free(&cc);
		mp_crypto_wipe(otk, sizeof(otk));
		mp_crypto_wipe(zero, sizeof(zero));
		if(pt && ctlen)
			_cp_wipe_len(pt, ctlen);
		return(FALSE);
	}

	_cp_poly_tag(&poly, otk, aad, aadlen, ct, ctlen, want);
	if(mp_ct_public(mp_ct_memneq(want, tag, MP_CRYPTO_CHACHA20_POLY1305_TAG))) {
		mp_crypto_chacha20_free(&cc);
		mp_crypto_wipe(otk, sizeof(otk));
		mp_crypto_wipe(zero, sizeof(zero));
		mp_crypto_wipe(want, sizeof(want));
		if(pt && ctlen)
			_cp_wipe_len(pt, ctlen);
		return(FALSE);
	}

	mp_crypto_chacha20_set_counter(&cc, 1);
	if(ctlen && !_cp_xor(&cc, (const uint8_t *)ct, ctlen, pt)) {
		_cp_wipe_len(pt, ctlen);
		mp_crypto_chacha20_free(&cc);
		mp_crypto_wipe(otk, sizeof(otk));
		mp_crypto_wipe(zero, sizeof(zero));
		mp_crypto_wipe(want, sizeof(want));
		return(FALSE);
	}

	mp_crypto_chacha20_free(&cc);
	mp_crypto_wipe(otk, sizeof(otk));
	mp_crypto_wipe(zero, sizeof(zero));
	mp_crypto_wipe(want, sizeof(want));
	return(TRUE);
}

/**@}*/

#endif
