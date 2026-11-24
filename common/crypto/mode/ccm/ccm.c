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

#ifdef SUPPORT_COMMON_CRYPTO_MODE_CCM

#include "ccm.h"
#include <crypto/ct.h>
#include <string.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonCcm CCM

@ingroup mpCommon

@brief AES-CCM AEAD (RFC 3610 / NIST SP 800-38C)

CCM = CBC-MAC over (B0 || aad-format || plaintext) for the tag, then CTR
over the plaintext for the ciphertext, the tag finally XORed with
AES(CTR_0). Only the AES forward cipher is used.

A (key, nonce) pair must never be repeated. The nonce is the caller's;
this module does not draw one (mp_crypto_rng_bytes() is the RNG when the
build has it). The payload must fit in L = 15-nlen octets. AAD uses the
two-octet length (below 0xFF00). Both limits are refused before the
buffers are read.

The MAC input is the plaintext. open() CTR-decrypts into a 16-byte
scratch for that MAC and writes the caller buffer only after the tag
matches (mp_ct_memneq). A mismatch zeros the output, and so does a
failure during that computation or during the second pass. Rejected
arguments leave the output untouched. The scratch pass does not store
into the caller buffer, so in-place (pt == ct) leaves the ciphertext
intact until the tag matches.

@{
*/

#define _CCM_BLOCK 16

static void _ccm_put_be(uint8_t *p, uint64_t v, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)(v >> (8 * (n - 1 - i)));
}

/* L octets hold 0 .. 2^(8*L)-1. L is 2..8. A shift of 64 is not used. */
static int _ccm_payload_fits(unsigned int L, uint64_t ptlen) {
	if(L >= 8)
		return(1);
	return((ptlen >> (8 * L)) == 0);
}

static void _ccm_wipe_len(void *p, uint64_t n) {
	uint8_t *b = (uint8_t *)p;

	if(!p)
		return;
	while(n) {
		unsigned int k = n > 4096u ? 4096u : (unsigned int)n;
		mp_crypto_wipe(b, k);
		b += k;
		n -= k;
	}
}

/* format a CTR block: flags | nonce | counter (L bytes big-endian) */
static void _ccm_ctr_block(uint8_t *b, const uint8_t *nonce, unsigned int nlen, unsigned int L, uint64_t counter) {
	b[0] = (uint8_t)(L - 1);
	memcpy(b + 1, nonce, nlen);
	_ccm_put_be(b + 1 + nlen, counter, L);
}

/* One CTR block into scratch. scratch is 16 bytes, zero past want.
 * The caller buffer is not written: open's first pass must not touch
 * pt, which may alias the ciphertext. */
static int _ccm_ctr_scratch(mp_crypto_cipher_t *aes,
		const uint8_t *nonce, unsigned int nlen, unsigned int L,
		const uint8_t *in, unsigned int want, uint64_t counter, uint8_t *scratch) {
	uint8_t A[_CCM_BLOCK], S[_CCM_BLOCK];
	unsigned int i;

	_ccm_ctr_block(A, nonce, nlen, L, counter);
	if(mp_crypto_cipher_update_block(aes, A, _CCM_BLOCK, S) != _CCM_BLOCK) {
		mp_crypto_wipe(A, sizeof(A));
		mp_crypto_wipe(S, sizeof(S));
		mp_crypto_wipe(scratch, _CCM_BLOCK);
		return(0);
	}
	mp_crypto_wipe(scratch, _CCM_BLOCK);
	for(i = 0; i < want; i++)
		scratch[i] = (uint8_t)(in[i] ^ S[i]);
	mp_crypto_wipe(A, sizeof(A));
	mp_crypto_wipe(S, sizeof(S));
	return(1);
}

#ifndef MP_CRYPTO_SCA
/* CBC-MAC: process one 16-byte block (X = AES(X ^ block)) */
static void _ccm_mac_block(mp_crypto_cipher_t *aes, uint8_t *X, const uint8_t *block) {
	uint8_t t[_CCM_BLOCK];
	int i;

	for(i = 0; i < _CCM_BLOCK; i++)
		t[i] = (uint8_t)(X[i] ^ block[i]);
	mp_crypto_cipher_update_block(aes, t, _CCM_BLOCK, X);
	mp_crypto_wipe(t, sizeof(t));
}

/* CBC-MAC over (B0 || aad-fmt || plaintext), write S.
 * src_ct: pt is ciphertext. Each block is CTR-decrypted (counter from 1)
 * into blk and that scratch is the MAC input. 0 when a CTR block cannot run. */
static int _ccm_mac(mp_crypto_cipher_t *aes,
		const uint8_t *nonce, unsigned int nlen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		unsigned int L, unsigned int T, uint8_t *S, int src_ct) {
	uint8_t X[_CCM_BLOCK];
	uint8_t blk[_CCM_BLOCK];
	const uint8_t *a = (const uint8_t *)aad;
	const uint8_t *p = (const uint8_t *)pt;
	uint64_t aoff = 0, poff = 0, counter = 1;

	/* B0: flags | nonce | ptlen */
	mp_crypto_wipe(blk, _CCM_BLOCK);
	blk[0] = (uint8_t)(((aadlen ? 0x40 : 0) | (((T - 2) >> 1) << 3) | (L - 1)));
	memcpy(blk + 1, nonce, nlen);
	_ccm_put_be(blk + 1 + nlen, ptlen, L);
	mp_crypto_cipher_update_block(aes, blk, _CCM_BLOCK, X);

	/* aad: 2-octet length then aad, padded to 16. aadlen < 0xFF00. */
	if(aadlen) {
		unsigned int take = aadlen < 14 ? (unsigned int)aadlen : 14;

		mp_crypto_wipe(blk, _CCM_BLOCK);
		blk[0] = (uint8_t)(aadlen >> 8);
		blk[1] = (uint8_t)aadlen;
		memcpy(blk + 2, a, take);
		_ccm_mac_block(aes, X, blk);
		aoff = take;
		while(aoff < aadlen) {
			unsigned int want = (aadlen - aoff) < _CCM_BLOCK ? (unsigned int)(aadlen - aoff) : _CCM_BLOCK;

			mp_crypto_wipe(blk, _CCM_BLOCK);
			memcpy(blk, a + aoff, want);
			_ccm_mac_block(aes, X, blk);
			aoff += want;
		}
	}

	while(poff < ptlen) {
		unsigned int want = (ptlen - poff) < _CCM_BLOCK ? (unsigned int)(ptlen - poff) : _CCM_BLOCK;

		if(src_ct) {
			if(!_ccm_ctr_scratch(aes, nonce, nlen, L, p + poff, want, counter++, blk)) {
				mp_crypto_wipe(X, sizeof(X));
				mp_crypto_wipe(blk, sizeof(blk));
				return(0);
			}
		}
		else {
			mp_crypto_wipe(blk, _CCM_BLOCK);
			memcpy(blk, p + poff, want);
		}
		_ccm_mac_block(aes, X, blk);
		if(src_ct)
			mp_crypto_wipe(blk, _CCM_BLOCK);
		poff += want;
	}

	memcpy(S, X, T);
	mp_crypto_wipe(X, sizeof(X));
	mp_crypto_wipe(blk, sizeof(blk));
	return(1);
}
#endif /* !MP_CRYPTO_SCA */

/* CTR: XOR in[start..] with AES(CTR_start+i), write out. 0 when a block cannot run. */
static int _ccm_ctr(mp_crypto_cipher_t *aes,
		const uint8_t *nonce, unsigned int nlen, unsigned int L,
		const void *in, uint64_t inlen, uint8_t *out, uint64_t start) {
	const uint8_t *p = (const uint8_t *)in;
	uint8_t *o = out;
	uint8_t A[_CCM_BLOCK], S[_CCM_BLOCK];
	uint64_t off = 0, counter = start;

	while(off < inlen) {
		unsigned int want = (inlen - off) < _CCM_BLOCK ? (unsigned int)(inlen - off) : _CCM_BLOCK;
		unsigned int i;

		_ccm_ctr_block(A, nonce, nlen, L, counter++);
		if(mp_crypto_cipher_update_block(aes, A, _CCM_BLOCK, S) != _CCM_BLOCK) {
			mp_crypto_wipe(A, sizeof(A));
			mp_crypto_wipe(S, sizeof(S));
			return(0);
		}
		for(i = 0; i < want; i++)
			o[off + i] = (uint8_t)(p[off + i] ^ S[i]);
		off += want;
	}
	mp_crypto_wipe(A, sizeof(A));
	mp_crypto_wipe(S, sizeof(S));
	return(1);
}

static mp_ret_t _ccm_args(const void *nonce, unsigned int nlen, uint64_t aadlen, uint64_t dlen, unsigned int T, unsigned int *Lout) {
	unsigned int L;

	if(!nonce)
		return(FALSE);
	if(nlen < 7 || nlen > 13)
		return(FALSE);
	if(T != 4 && T != 6 && T != 8 && T != 10 && T != 12 && T != 14 && T != 16)
		return(FALSE);
	L = 15 - nlen;
	/* length limits before any read of the caller's buffers */
	if(aadlen >= MP_CRYPTO_CCM_AAD_MAX)
		return(FALSE);
	if(!_ccm_payload_fits(L, dlen))
		return(FALSE);
	*Lout = L;
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
static mp_crypto_aes_t *_ccm_aes(mp_crypto_cipher_t *c) {
	const char *n;

	if(!c || !c->algo || !c->algo->name)
		return(NULL);
	n = c->algo->name;
	if(n[0] != 'A' || n[1] != 'E' || n[2] != 'S' || n[3] != 0)
		return(NULL);
	return(&c->ctx.aes);
}

/* X = E(X ^ block). block is public, so it is XORed into share 0. */
static int _ccm_mac_step(mp_crypto_aes_t *aes, mp_crypto_mask_rng_t *rng, uint8_t *X0, uint8_t *X1, const uint8_t *block) {
	uint8_t t0[_CCM_BLOCK], t1[_CCM_BLOCK], o0[_CCM_BLOCK], o1[_CCM_BLOCK];
	unsigned int i;

	for(i = 0; i < _CCM_BLOCK; i++) {
		t0[i] = (uint8_t)(X0[i] ^ block[i]);
		t1[i] = X1[i];
	}
	if(mp_crypto_aes_block_shares(aes, rng, t0, t1, o0, o1) != _CCM_BLOCK) {
		mp_crypto_wipe(t0, sizeof(t0));
		mp_crypto_wipe(t1, sizeof(t1));
		return(0);
	}
	memcpy(X0, o0, _CCM_BLOCK);
	memcpy(X1, o1, _CCM_BLOCK);
	MP_CRYPTO_MASK_PROBE((uint32_t)X0[0] | ((uint32_t)X0[1] << 8) | ((uint32_t)X0[2] << 16) | ((uint32_t)X0[3] << 24));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	return(1);
}

/* src_ct: pt is ciphertext, CTR-decrypted into blk before each MAC step.
 * cipher is the unmasked CTR (same block the seal path uses). 0 on failure. */
static int _ccm_mac_sca(mp_crypto_aes_t *aes, mp_crypto_cipher_t *cipher, mp_crypto_mask_rng_t *rng,
		const uint8_t *nonce, unsigned int nlen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		unsigned int L, unsigned int T, uint8_t *X0, uint8_t *X1, int src_ct) {
	uint8_t blk[_CCM_BLOCK];
	const uint8_t *a = (const uint8_t *)aad;
	const uint8_t *p = (const uint8_t *)pt;
	uint64_t aoff = 0, poff = 0, counter = 1;

	mp_crypto_wipe(blk, _CCM_BLOCK);
	blk[0] = (uint8_t)(((aadlen ? 0x40 : 0) | (((T - 2) >> 1) << 3) | (L - 1)));
	memcpy(blk + 1, nonce, nlen);
	_ccm_put_be(blk + 1 + nlen, ptlen, L);
	if(mp_crypto_aes_block_shares(aes, rng, blk, NULL, X0, X1) != _CCM_BLOCK) {
		mp_crypto_wipe(blk, sizeof(blk));
		return(0);
	}
	if(aadlen) {
		unsigned int take = aadlen < 14 ? (unsigned int)aadlen : 14;

		mp_crypto_wipe(blk, _CCM_BLOCK);
		blk[0] = (uint8_t)(aadlen >> 8);
		blk[1] = (uint8_t)aadlen;
		memcpy(blk + 2, a, take);
		if(!_ccm_mac_step(aes, rng, X0, X1, blk)) {
			mp_crypto_wipe(blk, sizeof(blk));
			return(0);
		}
		aoff = take;
		while(aoff < aadlen) {
			unsigned int want = (aadlen - aoff) < _CCM_BLOCK ? (unsigned int)(aadlen - aoff) : _CCM_BLOCK;

			mp_crypto_wipe(blk, _CCM_BLOCK);
			memcpy(blk, a + aoff, want);
			if(!_ccm_mac_step(aes, rng, X0, X1, blk)) {
				mp_crypto_wipe(blk, sizeof(blk));
				return(0);
			}
			aoff += want;
		}
	}
	while(poff < ptlen) {
		unsigned int want = (ptlen - poff) < _CCM_BLOCK ? (unsigned int)(ptlen - poff) : _CCM_BLOCK;

		if(src_ct) {
			if(!_ccm_ctr_scratch(cipher, nonce, nlen, L, p + poff, want, counter++, blk)) {
				mp_crypto_wipe(blk, sizeof(blk));
				return(0);
			}
		}
		else {
			mp_crypto_wipe(blk, _CCM_BLOCK);
			memcpy(blk, p + poff, want);
		}
		if(!_ccm_mac_step(aes, rng, X0, X1, blk)) {
			mp_crypto_wipe(blk, sizeof(blk));
			return(0);
		}
		if(src_ct)
			mp_crypto_wipe(blk, _CCM_BLOCK);
		poff += want;
	}
	mp_crypto_wipe(blk, sizeof(blk));
	return(1);
}
#endif

/**
 * @brief Encrypt and authenticate
 */
mp_ret_t mp_crypto_ccm_seal(mp_crypto_cipher_t *aes,
		const void *nonce, unsigned int nlen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag, unsigned int T) {
	unsigned int L;
	uint8_t S[_CCM_BLOCK];
	uint8_t A0[_CCM_BLOCK], U[_CCM_BLOCK];
	unsigned int i;

	if(!aes || !tag)
		return(FALSE);
	if(_ccm_args(nonce, nlen, aadlen, ptlen, T, &L) != TRUE)
		return(FALSE);
	if((ptlen && (!ct || !pt)) || (aadlen && !aad))
		return(FALSE);

#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		mp_crypto_aes_t *aesc;
		uint8_t S0[_CCM_BLOCK], S1[_CCM_BLOCK], U0[_CCM_BLOCK], U1[_CCM_BLOCK];

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(FALSE);
		(void)S;
		(void)U;
		aesc = _ccm_aes(aes);
		if(!aesc || !_ccm_mac_sca(aesc, aes, &rng, nonce, nlen, aad, aadlen, pt, ptlen, L, T, S0, S1, 0)) {
			mp_crypto_mask_stop(&rng);
			return(FALSE);
		}
		if(ptlen && !_ccm_ctr(aes, nonce, nlen, L, pt, ptlen, ct, 1)) {
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(S0, sizeof(S0));
			mp_crypto_wipe(S1, sizeof(S1));
			_ccm_wipe_len(ct, ptlen);
			return(FALSE);
		}
		_ccm_ctr_block(A0, nonce, nlen, L, 0);
		if(mp_crypto_aes_block_shares(aesc, &rng, A0, NULL, U0, U1) != _CCM_BLOCK) {
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(S0, sizeof(S0));
			mp_crypto_wipe(S1, sizeof(S1));
			mp_crypto_wipe(A0, sizeof(A0));
			if(ptlen)
				_ccm_wipe_len(ct, ptlen);
			return(FALSE);
		}
		for(i = 0; i < T; i++) {
			uint8_t s0 = (uint8_t)(S0[i] ^ U0[i]);
			uint8_t s1 = (uint8_t)(S1[i] ^ U1[i]);

			MP_CRYPTO_MASK_PROBE(s0);
			tag[i] = (uint8_t)(s0 ^ s1);
		}
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(S0, sizeof(S0));
		mp_crypto_wipe(S1, sizeof(S1));
		mp_crypto_wipe(U0, sizeof(U0));
		mp_crypto_wipe(U1, sizeof(U1));
		mp_crypto_wipe(A0, sizeof(A0));
		return(TRUE);
	}
#else
	if(!_ccm_mac(aes, nonce, nlen, aad, aadlen, pt, ptlen, L, T, S, 0))
		return(FALSE);
	if(ptlen && !_ccm_ctr(aes, nonce, nlen, L, pt, ptlen, ct, 1))
		return(FALSE);

	/* tag = S XOR AES(CTR_0) */
	_ccm_ctr_block(A0, nonce, nlen, L, 0);
	mp_crypto_cipher_update_block(aes, A0, _CCM_BLOCK, U);
	for(i = 0; i < T; i++)
		tag[i] = (uint8_t)(S[i] ^ U[i]);

	mp_crypto_wipe(S, sizeof(S));
	mp_crypto_wipe(A0, sizeof(A0));
	mp_crypto_wipe(U, sizeof(U));
	return(TRUE);
#endif
}

/**
 * @brief Verify and decrypt
 *
 * Pass 1 CTR-decrypts into a 16-byte scratch and feeds the CBC-MAC.
 * pt is not written. The tag is compared with mp_ct_memneq. Pass 2
 * writes pt only when the tag matches. A mismatch zeros pt, and so
 * does a failure during the tag computation or the second pass.
 */
mp_ret_t mp_crypto_ccm_open(mp_crypto_cipher_t *aes,
		const void *nonce, unsigned int nlen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag, unsigned int T,
		uint8_t *pt) {
	unsigned int L;
	uint8_t S[_CCM_BLOCK];
	uint8_t A0[_CCM_BLOCK], U[_CCM_BLOCK];
	uint8_t want[MP_CRYPTO_CCM_TAG_MAX];
	unsigned int i;

	if(!aes || !tag)
		return(FALSE);
	if(_ccm_args(nonce, nlen, aadlen, ctlen, T, &L) != TRUE)
		return(FALSE);
	if((ctlen && (!ct || !pt)) || (aadlen && !aad))
		return(FALSE);

#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		mp_crypto_aes_t *aesc;
		uint8_t S0[_CCM_BLOCK], S1[_CCM_BLOCK], U0[_CCM_BLOCK], U1[_CCM_BLOCK];

		if(mp_crypto_mask_start(&rng) != TRUE) {
			if(pt && ctlen)
				_ccm_wipe_len(pt, ctlen);
			return(FALSE);
		}
		(void)S;
		(void)U;
		aesc = _ccm_aes(aes);
		if(!aesc || !_ccm_mac_sca(aesc, aes, &rng, nonce, nlen, aad, aadlen, ct, ctlen, L, T, S0, S1, 1)) {
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(S0, sizeof(S0));
			mp_crypto_wipe(S1, sizeof(S1));
			if(pt && ctlen)
				_ccm_wipe_len(pt, ctlen);
			return(FALSE);
		}
		_ccm_ctr_block(A0, nonce, nlen, L, 0);
		if(mp_crypto_aes_block_shares(aesc, &rng, A0, NULL, U0, U1) != _CCM_BLOCK) {
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(S0, sizeof(S0));
			mp_crypto_wipe(S1, sizeof(S1));
			mp_crypto_wipe(A0, sizeof(A0));
			if(pt && ctlen)
				_ccm_wipe_len(pt, ctlen);
			return(FALSE);
		}
		for(i = 0; i < T; i++) {
			uint8_t s0 = (uint8_t)(S0[i] ^ U0[i]);
			uint8_t s1 = (uint8_t)(S1[i] ^ U1[i]);

			MP_CRYPTO_MASK_PROBE(s0);
			want[i] = (uint8_t)(s0 ^ s1);
		}
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(S0, sizeof(S0));
		mp_crypto_wipe(S1, sizeof(S1));
		mp_crypto_wipe(U0, sizeof(U0));
		mp_crypto_wipe(U1, sizeof(U1));
		mp_crypto_wipe(A0, sizeof(A0));
	}
#else
	if(!_ccm_mac(aes, nonce, nlen, aad, aadlen, ct, ctlen, L, T, S, 1)) {
		if(pt && ctlen)
			_ccm_wipe_len(pt, ctlen);
		return(FALSE);
	}
	_ccm_ctr_block(A0, nonce, nlen, L, 0);
	mp_crypto_cipher_update_block(aes, A0, _CCM_BLOCK, U);
	for(i = 0; i < T; i++)
		want[i] = (uint8_t)(S[i] ^ U[i]);
#endif

	/* The mismatch bit is the value open() returns. */
	if(mp_ct_public(mp_ct_memneq(want, tag, T))) {
		mp_crypto_wipe(S, sizeof(S));
		mp_crypto_wipe(A0, sizeof(A0));
		mp_crypto_wipe(U, sizeof(U));
		mp_crypto_wipe(want, sizeof(want));
		if(pt && ctlen)
			_ccm_wipe_len(pt, ctlen);
		return(FALSE);
	}

	mp_crypto_wipe(S, sizeof(S));
	mp_crypto_wipe(A0, sizeof(A0));
	mp_crypto_wipe(U, sizeof(U));
	mp_crypto_wipe(want, sizeof(want));
	/* pass 2: the tag matched, so the caller buffer may be written */
	if(ctlen && !_ccm_ctr(aes, nonce, nlen, L, ct, ctlen, pt, 1)) {
		if(pt && ctlen)
			_ccm_wipe_len(pt, ctlen);
		return(FALSE);
	}
	return(TRUE);
}

/**@}*/

#endif
