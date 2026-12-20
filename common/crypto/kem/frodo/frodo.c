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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_FRODO

#include <crypto/shake.h>
#include <crypto/frodo.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	#include <crypto/rng.h>
#endif

#if _MP_FRODO_PRG == _MP_FRODO_PRG_AES
	#ifndef SUPPORT_COMMON_CRYPTO_CIPHER_AES
		#error FrodoKEM AES matrix needs the AES module
	#endif
	#include <crypto/aes.h>
#endif

/**
@defgroup mpCommonFrodo FrodoKEM

@ingroup mpCommon

@brief FrodoKEM-640, FrodoKEM-976 and FrodoKEM-1344

MP_CRYPTO_FRODO_LEVEL picks the parameter set. MP_CRYPTO_FRODO_PRG is AES
or SHAKE, the generator of the public matrix A. MP_CRYPTO_FRODO_VARIANT is
FRODO (salted) or EFRODO (ephemeral, no salt). A seed is s || seedSE || z.
Encapsulation coins are mu, then the salt on the salted variant.

A is never stored. Four rows are generated and folded into the product.
The noise sampler walks the whole CDF table. Without MP_CRYPTO_SCA the
Fujisaki-Okamoto check xors every packed coefficient of B'' and C'' and
selects k or s with mp_ct_cmov, so a mismatch is not a branch and not a
memcmp. Decapsulation
returns NO, and does not write the shared secret, when the stored
SHAKE(pk) is not the hash of the public key embedded in the secret key.
Secret buffers are cleared with mp_crypto_wipe. Constant time is a
property of the compiled code of each target. Level 640 hashes with
SHAKE128. Levels 976 and 1344 hash with SHAKE256. Matrix A from SHAKE is
always SHAKE128. The buffers below are one workspace, and the module
keeps MP_CRYPTO_FRODO_SLOTS of them. A caller waits when the others
are held.

With MP_CRYPTO_SCA the stored secret is s0 || pk || S0 || SHAKE(pk) || s1
|| S1. Key generation expands seedSE with masked SHAKE, samples S and E
on shares and computes B share by share. S is stored as those shares and
is never reassembled; s is written split. Decapsulation refreshes the
shares in scratch and writes them back in one pass at the end, into priv
or, for mp_crypto_frodo_decaps_to, into a second buffer. It stays on
shares through the Fujisaki-Okamoto selection. The caller receives the
shared secret. MP_CRYPTO_SCA_ENCAPS runs encapsulation on shares too and
opens the ciphertext and the shared secret at the end. Without that
option encapsulation stays unmasked: it holds no long-term secret.
mp_crypto_frodo_encaps still receives mu in the clear and splits it.
mp_crypto_frodo_encaps_rng draws the coins: under both of those settings
mu is two shares that are never combined, and the salt is drawn in the
clear because the ciphertext carries it. MP_CRYPTO_SCA_SHUFFLE (the MASK
default) runs the masked CDF walk, the masked decode, the ciphertext
comparison and the matrix products in an order taken from
mp_crypto_mask_shuffle. A row of A depends only on its index and seedA,
so the product generates that row when the permutation reaches it; the
other slots of the four-row buffer hold the permutations. The sum is mod
2^16, so a shuffled column order is the same value. No entropy means
the protected call fails and does not fall back.

@{
*/

#define _N MP_CRYPTO_FRODO_N
#define _NBAR 8
#define _LOGQ MP_CRYPTO_FRODO_LOGQ
#define _B MP_CRYPTO_FRODO_B
/** 1u << 16 is undefined with a 16-bit int */
#define _QMASK ((uint16_t)(0xFFFFu >> (16 - _LOGQ)))
#define _SS MP_CRYPTO_FRODO_SS
#define _MU MP_CRYPTO_FRODO_MU
#define _SALT MP_CRYPTO_FRODO_SALT
#define _SEEDSE MP_CRYPTO_FRODO_SEED_SE
#define _C1 MP_CRYPTO_FRODO_C1
#define _C2 MP_CRYPTO_FRODO_C2
/** keygen noise, then the seedSE byte */
#define _DOM_SE 0x5Fu
/** encapsulation noise */
#define _DOM_ENC 0x96u
/** eight coefficients pack to this many bytes */
#define _PACK8 _LOGQ

#if MP_CRYPTO_FRODO_LEVEL == 640
static const uint16_t _cdf[] = {
	4643, 13363, 20579, 25843, 29227, 31145, 32103, 32525, 32689, 32745, 32762, 32766, 32767,
};
#elif MP_CRYPTO_FRODO_LEVEL == 976
static const uint16_t _cdf[] = {
	5638, 15915, 23689, 28571, 31116, 32217, 32613, 32731, 32760, 32766, 32767,
};
#else
static const uint16_t _cdf[] = {
	9142, 23462, 30338, 32361, 32725, 32765, 32767,
};
#endif

#define _CDF_LEN ((unsigned)(sizeof(_cdf) / sizeof(_cdf[0])))

#if !defined(MP_CRYPTO_SCA) && defined(MP_CRYPTO_FRODO_RAM) && (MP_CRYPTO_FRODO_RAM < (MP_CRYPTO_FRODO_SCRATCH * MP_CRYPTO_FRODO_SLOTS))
	#error MP_CRYPTO_FRODO_RAM is below the scratch of this level times MP_CRYPTO_FRODO_SLOTS
#endif
#if defined(MP_CRYPTO_SCA) && defined(MP_CRYPTO_FRODO_RAM) && (MP_CRYPTO_FRODO_RAM < (MP_CRYPTO_FRODO_SCRATCH * MP_CRYPTO_FRODO_SLOTS))
	#error MP_CRYPTO_FRODO_RAM is below the masked scratch of this level times MP_CRYPTO_FRODO_SLOTS
#endif

/**
 * One operation. The matrices stay here, not on the stack. MP_CRYPTO_SCA
 * adds the second shares and the refresh masks of S. MP_CRYPTO_FRODO_SLOTS
 * of these: a caller takes one and waits when every workspace is held.
 */
struct _frodo_ws {
	/** Sp then Ep, or S then E. nbar by n, twice. */
	uint16_t se[2 * _NBAR * _N];
#ifdef MP_CRYPTO_SCA
	/** second arithmetic share of Sp and Ep */
	uint16_t se1[2 * _NBAR * _N];
	/**
	 * Masks added to S at the start of decapsulation. Re-encryption reuses
	 * se, so the new shares are rebuilt from these and the original key
	 * in the final pass.
	 */
	uint16_t sr[_NBAR * _N];
#endif
	/** four rows of A */
	uint16_t arow[4 * _N];
	/** nbar by nbar: E'', V, C or W */
	uint16_t m[64];
#ifdef MP_CRYPTO_SCA
	uint16_t m1[64];
#endif
};

static struct _frodo_ws _frodo_ws[MP_CRYPTO_FRODO_SLOTS];
MP_CRYPTO_POOL(_frodo_pool, MP_CRYPTO_FRODO_SLOTS);

static void _wipe(struct _frodo_ws *ws) {
	mp_crypto_wipe(ws->se, sizeof(ws->se));
	mp_crypto_wipe(ws->arow, sizeof(ws->arow));
	mp_crypto_wipe(ws->m, sizeof(ws->m));
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(ws->se1, sizeof(ws->se1));
	mp_crypto_wipe(ws->m1, sizeof(ws->m1));
	mp_crypto_wipe(ws->sr, sizeof(ws->sr));
#endif
}

static void _xof_init(mp_crypto_keccak_t *c) {
#if MP_CRYPTO_FRODO_LEVEL == 640
	mp_crypto_shake128_init(c);
#else
	mp_crypto_shake256_init(c);
#endif
}

static void _xof_absorb(mp_crypto_keccak_t *c, const void *in, unsigned len) {
#if MP_CRYPTO_FRODO_LEVEL == 640
	mp_crypto_shake128_absorb(c, in, len);
#else
	mp_crypto_shake256_absorb(c, in, len);
#endif
}

static void _xof_finish(mp_crypto_keccak_t *c) {
#if MP_CRYPTO_FRODO_LEVEL == 640
	mp_crypto_shake128_finalize(c);
#else
	mp_crypto_shake256_finalize(c);
#endif
}

static void _xof_squeeze(mp_crypto_keccak_t *c, uint8_t *out, unsigned len) {
#if MP_CRYPTO_FRODO_LEVEL == 640
	mp_crypto_shake128_squeeze(c, out, len);
#else
	mp_crypto_shake256_squeeze(c, out, len);
#endif
}

static void _xof(uint8_t *out, unsigned outlen, const void *in, unsigned inlen) {
	mp_crypto_keccak_t c;

	_xof_init(&c);
	_xof_absorb(&c, in, inlen);
	_xof_finish(&c);
	_xof_squeeze(&c, out, outlen);
	mp_crypto_wipe(&c, sizeof(c));
}

/** Little-endian uint16 already sitting in the byte image of s. */
static void _le(uint16_t *s, unsigned n) {
	unsigned i;
	uint8_t *p = (uint8_t *)s;

	for(i = 0; i < n; i++)
		s[i] = (uint16_t)p[2 * i] | ((uint16_t)p[2 * i + 1] << 8);
}

/**
 * CDF inversion. prnd is 15 bits. Every table entry is visited; the last
 * value is 32767, so it never increments the sample and the count stays
 * the one the specification samples.
 */
static void _sample(uint16_t *s, unsigned n) {
	unsigned i, j;

	for(i = 0; i < n; i++) {
		uint16_t prnd = (uint16_t)(s[i] >> 1);
		uint16_t sign = (uint16_t)(s[i] & 1u);
		uint16_t sample = 0;

		for(j = 0; j < _CDF_LEN; j++)
			sample = (uint16_t)(sample + ((uint16_t)(_cdf[j] - prnd) >> 15));
		s[i] = (uint16_t)(((-sign) ^ sample) + sign);
	}
}

static void _noise(uint16_t *s, unsigned n, const uint8_t *seed, unsigned seedlen, uint8_t dom) {
	mp_crypto_keccak_t c;
	uint8_t in[1 + MP_CRYPTO_FRODO_SEED_SE];

	memset(in, 0, sizeof(in));
	in[0] = dom;
	memcpy(in + 1, seed, seedlen);
	_xof_init(&c);
	_xof_absorb(&c, in, 1 + seedlen);
	_xof_finish(&c);
	_xof_squeeze(&c, (uint8_t *)s, n * 2);
	mp_crypto_wipe(&c, sizeof(c));
	mp_crypto_wipe(in, sizeof(in));
	_le(s, n);
	_sample(s, n);
}

/** Low LOGQ bits of each sample, most significant bit first in the byte. */
static void _pack(uint8_t *out, const uint16_t *in, unsigned n) {
	unsigned outlen = n * _LOGQ / 8;
	unsigned i = 0, j = 0, b, nbits;
	uint16_t w = 0;
	unsigned bits = 0;

	memset(out, 0, outlen);
	while(i < outlen && (j < n || bits > 0)) {
		b = 0;
		while(b < 8) {
			nbits = 8 - b;
			if(nbits > bits)
				nbits = bits;
			if(nbits) {
				unsigned mask = (1u << nbits) - 1u;
				unsigned t = (w >> (bits - nbits)) & mask;

				out[i] = (uint8_t)(out[i] + (t << (8 - b - nbits)));
				b += nbits;
				bits -= nbits;
				w = (uint16_t)(w & (uint16_t)~(mask << bits));
			}
			if(bits == 0) {
				if(j < n) {
					w = (uint16_t)(in[j] & _QMASK);
					bits = _LOGQ;
					j++;
				}
				else
					break;
			}
		}
		if(b == 8)
			i++;
	}
}

static void _unpack(uint16_t *out, const uint8_t *in, unsigned n) {
	unsigned inlen = n * _LOGQ / 8;
	unsigned i = 0, j = 0, b, nbits;
	unsigned char w = 0;
	unsigned bits = 0;

	memset(out, 0, n * sizeof(uint16_t));
	while(i < n && (j < inlen || bits > 0)) {
		b = 0;
		while(b < _LOGQ) {
			nbits = _LOGQ - b;
			if(nbits > bits)
				nbits = bits;
			if(nbits) {
				unsigned mask = (1u << nbits) - 1u;
				unsigned t = (w >> (bits - nbits)) & mask;

				out[i] = (uint16_t)(out[i] + (t << (_LOGQ - b - nbits)));
				b += nbits;
				bits -= nbits;
				w = (unsigned char)(w & (unsigned char)~(mask << bits));
			}
			if(bits == 0) {
				if(j < inlen) {
					w = in[j];
					bits = 8;
					j++;
				}
				else
					break;
			}
		}
		if(b == _LOGQ)
			i++;
	}
}

static void _pack_all(uint8_t *out, const uint16_t *in, unsigned n) {
	unsigned i;

	for(i = 0; i < n; i += 8)
		_pack(out + (i / 8) * _PACK8, in + i, 8);
}

/** 0 when the packed coefficients match ct, 1 otherwise. Every byte is read. */
static uint32_t _diff(const uint16_t *in, const uint8_t *ct, unsigned n) {
	unsigned i, b;
	uint32_t d = 0;
	uint8_t tmp[16];

	for(i = 0; i < n; i += 8) {
		_pack(tmp, in + i, 8);
		for(b = 0; b < _PACK8; b++)
			d |= (uint32_t)(tmp[b] ^ ct[(i / 8) * _PACK8 + b]);
	}
	mp_crypto_wipe(tmp, sizeof(tmp));
	return(mp_ct_neq(d, 0));
}

static void _encode(uint16_t *out, const uint8_t *mu) {
	unsigned i, j;
	uint64_t mask = (1ull << _B) - 1ull;
	uint16_t *pos = out;

	for(i = 0; i < 8; i++) {
		uint64_t temp = 0;

		for(j = 0; j < _B; j++)
			temp |= (uint64_t)mu[i * _B + j] << (8 * j);
		for(j = 0; j < 8; j++) {
			*pos++ = (uint16_t)((temp & mask) << (_LOGQ - _B));
			temp >>= _B;
		}
	}
}

static void _decode(uint8_t *mu, const uint16_t *in) {
	unsigned i, j, index = 0;
	unsigned shift = _LOGQ - _B;
	uint16_t maskex = (uint16_t)((1u << _B) - 1u);

	for(i = 0; i < 8; i++) {
		uint64_t templong = 0;

		for(j = 0; j < 8; j++) {
			uint32_t temp = (((uint32_t)(in[index] & _QMASK) + (1u << (shift - 1))) >> shift);

			templong |= (uint64_t)(temp & maskex) << (_B * j);
			index++;
		}
		for(j = 0; j < _B; j++)
			mu[i * _B + j] = (uint8_t)((templong >> (8 * j)) & 0xffu);
	}
}

/** Only the low 16 bits are kept, so the product stays a native single-word multiply. */
static uint16_t _mac(uint16_t sum, uint16_t a, uint16_t s) {
	return((uint16_t)(sum + (unsigned int)a * s));
}

/** Four rows of A starting at row, from the public seedA. */
static void _rows(struct _frodo_ws *ws, unsigned row, const uint8_t *seed) {
	unsigned r;

#if _MP_FRODO_PRG == _MP_FRODO_PRG_AES
	mp_crypto_aes_public_t aes;
	uint8_t block[16], outb[16];
	unsigned j, t;

	mp_crypto_aes_public_init(&aes, seed, 16);
	for(r = 0; r < 4; r++) {
		for(j = 0; j < _N; j += 8) {
			memset(block, 0, 16);
			block[0] = (uint8_t)(row + r);
			block[1] = (uint8_t)((row + r) >> 8);
			block[2] = (uint8_t)j;
			block[3] = (uint8_t)(j >> 8);
			mp_crypto_aes_public_update_block(&aes, block, 16, outb);
			for(t = 0; t < 8; t++)
				ws->arow[r * _N + j + t] = (uint16_t)outb[2 * t] | ((uint16_t)outb[2 * t + 1] << 8);
		}
	}
	mp_crypto_wipe(block, sizeof(block));
	mp_crypto_wipe(outb, sizeof(outb));
	mp_crypto_aes_public_free(&aes);
#else
	uint8_t in[18];

	for(r = 0; r < 4; r++) {
		in[0] = (uint8_t)(row + r);
		in[1] = (uint8_t)((row + r) >> 8);
		memcpy(in + 2, seed, 16);
		mp_crypto_shake128((uint8_t *)(ws->arow + r * _N), (unsigned)(2 * _N), in, 18);
		_le(ws->arow + r * _N, _N);
	}
	mp_crypto_wipe(in, sizeof(in));
#endif
}

/** B = A*S + E, packed straight into pk. S is nbar by n, E is n by nbar. */
static void _mul_as(struct _frodo_ws *ws, uint8_t *pkb, const uint8_t *seedA) {
	unsigned i, r, k, j;

	for(i = 0; i < _N; i += 4) {
		uint16_t row[8];

		_rows(ws, i, seedA);
		for(r = 0; r < 4; r++) {
			for(k = 0; k < _NBAR; k++) {
				uint16_t sum = ws->se[_NBAR * _N + (i + r) * _NBAR + k];

				for(j = 0; j < _N; j++)
					sum = _mac(sum, ws->arow[r * _N + j], ws->se[k * _N + j]);
				row[k] = sum;
			}
			_pack(pkb + (i + r) * _PACK8, row, 8);
		}
		mp_crypto_wipe(row, sizeof(row));
	}
}

/** Ep becomes Sp*A + Ep, in place. Sp and Ep are nbar by n. */
static void _mul_sa(struct _frodo_ws *ws, const uint8_t *seedA) {
	unsigned i, r, k, q;

	for(i = 0; i < _N; i += 4) {
		_rows(ws, i, seedA);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp[4];

			for(r = 0; r < 4; r++)
				sp[r] = ws->se[k * _N + i + r];
			for(q = 0; q < _N; q++) {
				uint16_t sum = ws->se[_NBAR * _N + k * _N + q];

				for(r = 0; r < 4; r++)
					sum = _mac(sum, sp[r], ws->arow[r * _N + q]);
				ws->se[_NBAR * _N + k * _N + q] = sum;
			}
			mp_crypto_wipe(sp, sizeof(sp));
		}
	}
}

/** ws->m holds E'' and becomes Sp*B + E''. B is packed in pkb. */
static void _mul_sb(struct _frodo_ws *ws, const uint8_t *pkb) {
	unsigned j, k, i;

	for(j = 0; j < _N; j++) {
		uint16_t brow[8];

		_unpack(brow, pkb + j * _PACK8, 8);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se[k * _N + j];

			for(i = 0; i < _NBAR; i++)
				ws->m[k * _NBAR + i] = _mac(ws->m[k * _NBAR + i], sp, brow[i]);
		}
		mp_crypto_wipe(brow, sizeof(brow));
	}
	for(i = 0; i < 64; i++)
		ws->m[i] = (uint16_t)(ws->m[i] & _QMASK);
}

static void _add_mu(struct _frodo_ws *ws, const uint8_t *mu) {
	uint16_t enc[64];
	unsigned i;

	_encode(enc, mu);
	for(i = 0; i < 64; i++)
		ws->m[i] = (uint16_t)((ws->m[i] + enc[i]) & _QMASK);
	mp_crypto_wipe(enc, sizeof(enc));
}

static void _ss_of(uint8_t *ss, const uint8_t *ct, const uint8_t *k) {
	mp_crypto_keccak_t c;

	_xof_init(&c);
	_xof_absorb(&c, ct, MP_CRYPTO_FRODO_CT);
	_xof_absorb(&c, k, _SS);
	_xof_finish(&c);
	_xof_squeeze(&c, ss, _SS);
	mp_crypto_wipe(&c, sizeof(c));
}

static void _load_s(struct _frodo_ws *ws, const uint8_t *p) {
	unsigned i;

	for(i = 0; i < _NBAR * _N; i++)
		ws->se[i] = (uint16_t)p[2 * i] | ((uint16_t)p[2 * i + 1] << 8);
}

static void _store_s(struct _frodo_ws *ws, uint8_t *p) {
	unsigned i;

	for(i = 0; i < _NBAR * _N; i++) {
		p[2 * i] = (uint8_t)ws->se[i];
		p[2 * i + 1] = (uint8_t)(ws->se[i] >> 8);
	}
}

/** W = C - B'*S, then mu. S is already in the first half of ws->se. */
static void _open(struct _frodo_ws *ws, uint8_t *mu, const uint8_t *ct) {
	unsigned i, j, k;
	unsigned rowb = _N * _LOGQ / 8;

	_unpack(ws->m, ct + _C1, 64);
	for(i = 0; i < _NBAR; i++) {
		_unpack(ws->arow, ct + i * rowb, _N);
		for(j = 0; j < _NBAR; j++) {
			uint16_t w = 0;

			for(k = 0; k < _N; k++)
				w = _mac(w, ws->arow[k], ws->se[j * _N + k]);
			ws->m[i * _NBAR + j] = (uint16_t)((ws->m[i * _NBAR + j] - w) & _QMASK);
		}
	}
	_decode(mu, ws->m);
}

static void _noise_both(struct _frodo_ws *ws, const uint8_t *seed, unsigned seedlen, uint8_t dom) {
	mp_crypto_keccak_t c;
	uint8_t in[1 + MP_CRYPTO_FRODO_SEED_SE];

	memset(in, 0, sizeof(in));
	in[0] = dom;
	memcpy(in + 1, seed, seedlen);
	_xof_init(&c);
	_xof_absorb(&c, in, 1 + seedlen);
	_xof_finish(&c);
	_xof_squeeze(&c, (uint8_t *)ws->se, sizeof(ws->se));
	_xof_squeeze(&c, (uint8_t *)ws->m, sizeof(ws->m));
	mp_crypto_wipe(&c, sizeof(c));
	mp_crypto_wipe(in, sizeof(in));
	_le(ws->se, 2 * _NBAR * _N);
	_le(ws->m, 64);
	_sample(ws->se, _NBAR * _N);
	_sample(ws->se + _NBAR * _N, _NBAR * _N);
	_sample(ws->m, 64);
}

#ifdef MP_CRYPTO_SCA

#if MP_CRYPTO_FRODO_LEVEL == 640
	#define _XRATE 168u
#else
	#define _XRATE 136u
#endif

/** s0 || pk || S0 || pkh, then s1, then S1 */
#define _SOFF (_SS + MP_CRYPTO_FRODO_PUB)
#define _PKHOFF (_SOFF + (2u * _N * _NBAR))

static uint16_t _qadd(uint16_t a, uint16_t b) {
	return((uint16_t)(((uint32_t)a + b) & _QMASK));
}

static uint16_t _qsub(uint16_t a, uint16_t b) {
	return((uint16_t)(((uint32_t)a + (uint32_t)_QMASK + 1u - b) & _QMASK));
}

static uint16_t _u16(const uint8_t *p) {
	return((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void _p16(uint8_t *p, uint16_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

/** Low D bits, sign-extended to the int16 the standard key stores. */
static uint16_t _center(uint16_t v) {
	uint32_t neg = mp_ct_barrier(0u - ((v >> (_LOGQ - 1)) & 1u));

	return((uint16_t)(v | (neg & (uint16_t)~_QMASK)));
}

static uint32_t _ld32(const uint8_t *p) {
	return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void _st32(uint8_t *p, uint32_t w) {
	p[0] = (uint8_t)w;
	p[1] = (uint8_t)(w >> 8);
	p[2] = (uint8_t)(w >> 16);
	p[3] = (uint8_t)(w >> 24);
}

/** Boolean refresh. n is a multiple of 4 and at most _SS. Share 0, then share 1.
 * Each share-0 word is probed before share 1, with a scrub between the halves. */
static void _sca_refresh_bool(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, unsigned n) {
	uint32_t rs[_SS / 4];
	unsigned i, t;

	for(i = 0, t = 0; i < n; i += 4, t++) {
		uint32_t r = mp_crypto_mask_word(rng);
		uint32_t w = _ld32(a + i);

		rs[t] = r;
		w = mp_ct_barrier(w ^ r);
		_st32(a + i, w);
		MP_CRYPTO_MASK_PROBE(w);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0, t = 0; i < n; i += 4, t++) {
		uint32_t w = _ld32(b + i);

		_st32(b + i, mp_ct_barrier(w ^ rs[t]));
	}
	mp_crypto_wipe(rs, sizeof(rs));
}

/** Arithmetic refresh of S in ws->se/ws->se1. Masks land in ws->sr. Share 0, then share 1. */
static void _sca_refresh_arith(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng) {
	unsigned i;

	for(i = 0; i < _NBAR * _N; i++) {
		uint32_t r = mp_crypto_mask_word(rng) & _QMASK;
		uint32_t x = ws->se[i];

		ws->sr[i] = (uint16_t)r;
		x = mp_ct_barrier((x + r) & _QMASK);
		ws->se[i] = (uint16_t)x;
		MP_CRYPTO_MASK_PROBE(x);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < _NBAR * _N; i++) {
		uint32_t y = ws->se1[i];

		y = mp_ct_barrier((y + (uint32_t)_QMASK + 1u - ws->sr[i]) & _QMASK);
		ws->se1[i] = (uint16_t)y;
	}
}

/**
 * Standard layout at src (s || pk || S || pkh) becomes masked shares in dst.
 * src and dst may be the same buffer: pk and pkh already sit at the masked offsets.
 */
static void _sca_split(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *src, uint8_t *dst) {
	unsigned i;
	uint8_t *s1 = dst + MP_CRYPTO_FRODO_PRIV_STD;
	uint8_t *S1 = s1 + _SS;

	if(dst != src) {
		memcpy(dst + _SS, src + _SS, MP_CRYPTO_FRODO_PUB);
		memcpy(dst + _PKHOFF, src + _PKHOFF, _SS);
	}
	{
		uint32_t rs[_SS / 4];
		unsigned t;

		for(i = 0, t = 0; i < _SS; i += 4, t++) {
			uint32_t r = mp_crypto_mask_word(rng);
			uint32_t s = _ld32(src + i);

			rs[t] = r;
			_st32(dst + i, s ^ r);
			MP_CRYPTO_MASK_PROBE(s ^ r);
		}
		mp_crypto_mask_scrub(rng);
		for(i = 0, t = 0; i < _SS; i += 4, t++)
			_st32(s1 + i, rs[t]);
		mp_crypto_wipe(rs, sizeof(rs));
	}
	for(i = 0; i < _NBAR * _N; i++) {
		uint32_t v = _u16(src + _SOFF + 2 * i) & _QMASK;
		uint32_t r = mp_crypto_mask_word(rng) & _QMASK;

		ws->sr[i] = (uint16_t)mp_ct_barrier((v + (uint32_t)_QMASK + 1u - r) & _QMASK);
		_p16(dst + _SOFF + 2 * i, (uint16_t)r);
		MP_CRYPTO_MASK_PROBE(r);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < _NBAR * _N; i++)
		_p16(S1 + 2 * i, ws->sr[i]);
	mp_crypto_wipe(ws->sr, sizeof(ws->sr));
}

static void _sca_join(const uint8_t *src, uint8_t *dst) {
	const uint8_t *s1 = src + MP_CRYPTO_FRODO_PRIV_STD;
	const uint8_t *S1 = s1 + _SS;
	unsigned i;

	if(dst != src) {
		memcpy(dst + _SS, src + _SS, MP_CRYPTO_FRODO_PUB);
		memcpy(dst + _PKHOFF, src + _PKHOFF, _SS);
	}
	for(i = 0; i < _SS; i++)
		dst[i] = (uint8_t)(src[i] ^ s1[i]);
	for(i = 0; i < _NBAR * _N; i++) {
		uint32_t v = ((uint32_t)_u16(src + _SOFF + 2 * i) + _u16(S1 + 2 * i)) & _QMASK;

		_p16(dst + _SOFF + 2 * i, _center((uint16_t)v));
	}
}

/** One CDF sample. v0 ^ v1 is the 16-bit SHAKE word; results are arithmetic shares mod 2^D. */
static void _sca_coeff(mp_crypto_mask_rng_t *rng, uint32_t v0, uint32_t v1, uint16_t *o0, uint16_t *o1) {
	uint32_t prnd[2], sign[2], sample[2], bit[2], cdf[2], d[2], neg[2], zero[2];
	unsigned j;

	prnd[0] = v0 >> 1;
	sign[0] = v0 & 1u;
	mp_crypto_mask_scrub(rng);
	prnd[1] = v1 >> 1;
	sign[1] = v1 & 1u;
	sample[0] = 0;
	mp_crypto_mask_scrub(rng);
	sample[1] = 0;
	for(j = 0; j < _CDF_LEN; j++) {
		cdf[0] = _cdf[j];
		cdf[1] = 0;
		mp_crypto_mask_refresh(rng, cdf);
		mp_crypto_mask_sub(rng, d, cdf, prnd);
		bit[0] = d[0] >> 31;
		mp_crypto_mask_scrub(rng);
		bit[1] = d[1] >> 31;
		mp_crypto_mask_add(rng, sample, sample, bit);
	}
	zero[0] = 0;
	zero[1] = 0;
	mp_crypto_mask_sub(rng, neg, zero, sign);
	sample[0] ^= neg[0];
	mp_crypto_mask_scrub(rng);
	sample[1] ^= neg[1];
	mp_crypto_mask_add(rng, sample, sample, sign);
	mp_crypto_mask_b2a(rng, sample, _LOGQ);
	*o0 = (uint16_t)sample[0];
	MP_CRYPTO_MASK_PROBE(sample[0]);
	mp_crypto_mask_scrub(rng);
	*o1 = (uint16_t)sample[1];
	mp_crypto_wipe(prnd, sizeof(prnd));
	mp_crypto_wipe(sign, sizeof(sign));
	mp_crypto_wipe(sample, sizeof(sample));
	mp_crypto_wipe(bit, sizeof(bit));
	mp_crypto_wipe(cdf, sizeof(cdf));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(neg, sizeof(neg));
	mp_crypto_wipe(zero, sizeof(zero));
}

#if MP_CRYPTO_SCA_SHUFFLE
/* Share 0 is read, then a scrub, then share 1. The caller must not load both. */
static void _sca_fill_at(mp_crypto_mask_rng_t *rng, uint16_t *o0, uint16_t *o1) {
	uint32_t w0 = mp_ct_barrier(*o0);
	uint32_t w1;

	mp_crypto_mask_scrub(rng);
	w1 = mp_ct_barrier(*o1);
	_sca_coeff(rng, w0, w1, o0, o1);
}
#endif

static void _sca_fill(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, mp_crypto_mask_keccak_t *kc, uint16_t *o0, uint16_t *o1, unsigned n) {
	unsigned off = 0;

	/*
	 * The sponge emits the noise words in order. A permutation of every
	 * sample is 2*nbar*n entries for S and E together, and that does not
	 * fit in the four-row buffer. Each chunk is at most that buffer, and
	 * the CDF walk runs in the shuffled order of the chunk.
	 */
	while(off < n) {
		unsigned c = n - off;
#if MP_CRYPTO_SCA_SHUFFLE
		unsigned t;

		if(c > 4u * _N)
			c = 4u * _N;
#else
		uint8_t b0[64], b1[64];
		unsigned i;

		(void)ws;
		if(c > 32)
			c = 32;
#endif
#if MP_CRYPTO_SCA_SHUFFLE
		mp_crypto_mask_keccak_squeeze(kc, rng, (uint8_t *)(o0 + off), (uint8_t *)(o1 + off), (size_t)c * 2u);
		_le(o0 + off, c);
		mp_crypto_mask_scrub(rng);
		_le(o1 + off, c);
		mp_crypto_mask_shuffle(rng, ws->arow, c);
		for(t = 0; t < c; t++)
			_sca_fill_at(rng, o0 + off + ws->arow[t], o1 + off + ws->arow[t]);
#else
		mp_crypto_mask_keccak_squeeze(kc, rng, b0, b1, (size_t)c * 2u);
		for(i = 0; i < c; i++) {
			uint32_t w0 = (uint32_t)b0[2 * i] | ((uint32_t)b0[2 * i + 1] << 8);
			uint32_t w1;

			w0 = mp_ct_barrier(w0);
			mp_crypto_mask_scrub(rng);
			w1 = (uint32_t)b1[2 * i] | ((uint32_t)b1[2 * i + 1] << 8);
			w1 = mp_ct_barrier(w1);
			_sca_coeff(rng, w0, w1, o0 + off + i, o1 + off + i);
		}
		mp_crypto_wipe(b0, sizeof(b0));
		mp_crypto_wipe(b1, sizeof(b1));
#endif
		off += c;
	}
}

static void _sca_noise(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *seed0, const uint8_t *seed1, unsigned seedlen, uint8_t dom) {
	mp_crypto_mask_keccak_t kc;

	mp_crypto_mask_keccak_init(&kc, _XRATE, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&kc, rng, &dom, NULL, 1);
	mp_crypto_mask_keccak_absorb(&kc, rng, seed0, seed1, seedlen);
	_sca_fill(ws, rng, &kc, ws->se, ws->se1, 2 * _NBAR * _N);
	_sca_fill(ws, rng, &kc, ws->m, ws->m1, 64);
	mp_crypto_mask_keccak_wipe(&kc);
}

static void _sca_decode_coeff(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, unsigned i, unsigned shift, unsigned maskb, uint16_t *b0, uint16_t *b1) {
	uint32_t x[2], rc[2];

	x[0] = ws->m[i];
	mp_crypto_mask_scrub(rng);
	x[1] = ws->m1[i];
	mp_crypto_mask_a2b(rng, x, _LOGQ);
	rc[0] = 1u << (shift - 1);
	rc[1] = 0;
	mp_crypto_mask_add(rng, x, x, rc);
	b0[i] = (uint16_t)((x[0] >> shift) & maskb);
	mp_crypto_mask_scrub(rng);
	b1[i] = (uint16_t)((x[1] >> shift) & maskb);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(rc, sizeof(rc));
}

/** Round each coefficient to B bits. mu0 ^ mu1 is the message. */
static void _sca_decode(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *mu0, uint8_t *mu1) {
	unsigned shift = _LOGQ - _B;
	unsigned maskb = (1u << _B) - 1u;
	unsigned i, j;
	uint16_t b0[64], b1[64];

	memset(mu0, 0, _MU);
	memset(mu1, 0, _MU);
#if MP_CRYPTO_SCA_SHUFFLE
	{
		uint16_t perm[64];
		unsigned t;

		mp_crypto_mask_shuffle(rng, perm, 64);
		for(t = 0; t < 64; t++)
			_sca_decode_coeff(ws, rng, perm[t], shift, maskb, b0, b1);
	}
#else
	for(i = 0; i < 64; i++)
		_sca_decode_coeff(ws, rng, i, shift, maskb, b0, b1);
#endif
	for(i = 0; i < 8; i++) {
		uint32_t row = 0;

		for(j = 0; j < 8; j++)
			row |= (uint32_t)b0[i * 8u + j] << (_B * j);
		for(j = 0; j < _B; j++)
			mu0[i * _B + j] = (uint8_t)(row >> (8 * j));
		MP_CRYPTO_MASK_PROBE(row);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 8; i++) {
		uint32_t row = 0;

		for(j = 0; j < 8; j++)
			row |= (uint32_t)b1[i * 8u + j] << (_B * j);
		for(j = 0; j < _B; j++)
			mu1[i * _B + j] = (uint8_t)(row >> (8 * j));
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
}

static void _sca_load_s(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *sk) {
	const uint8_t *p0 = sk + _SOFF;
	const uint8_t *p1 = sk + MP_CRYPTO_FRODO_PRIV_STD + _SS;
	unsigned i;

	for(i = 0; i < _NBAR * _N; i++)
		ws->se[i] = _u16(p0 + 2 * i);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < _NBAR * _N; i++)
		ws->se1[i] = _u16(p1 + 2 * i);
}

#if MP_CRYPTO_SCA_SHUFFLE
/* Sum mod 2^16. The barrier keeps the shuffled column order in the object code. */
static uint16_t _macb(uint16_t sum, uint16_t a, uint16_t s) {
	return((uint16_t)mp_ct_barrier(_mac(sum, a, s)));
}

static void _sca_open_shuf(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *mu0, uint8_t *mu1, const uint8_t *ct) {
	uint16_t cpack[64], rp[8];
	unsigned t, j, u;
	unsigned rowb = _N * _LOGQ / 8;

	_unpack(cpack, ct + _C1, 64);
	mp_crypto_mask_shuffle(rng, rp, _NBAR);
	mp_crypto_mask_shuffle(rng, ws->arow + _N, _N);
	for(t = 0; t < _NBAR; t++) {
		unsigned i = rp[t];
		uint16_t sum0[8];

		_unpack(ws->arow, ct + i * rowb, _N);
		for(j = 0; j < _NBAR; j++) {
			uint16_t w = 0;

			for(u = 0; u < _N; u++) {
				unsigned k = ws->arow[_N + u];

				w = _macb(w, ws->arow[k], ws->se[j * _N + k]);
			}
			sum0[j] = w;
		}
		for(j = 0; j < _NBAR; j++) {
			ws->m[i * _NBAR + j] = _qsub(cpack[i * _NBAR + j], sum0[j]);
			MP_CRYPTO_MASK_PROBE(ws->m[i * _NBAR + j]);
		}
		mp_crypto_wipe(sum0, sizeof(sum0));
		mp_crypto_mask_scrub(rng);
		for(j = 0; j < _NBAR; j++) {
			uint16_t w = 0;

			for(u = 0; u < _N; u++) {
				unsigned k = ws->arow[_N + u];

				w = _macb(w, ws->arow[k], ws->se1[j * _N + k]);
			}
			ws->m1[i * _NBAR + j] = _qsub(0, w);
		}
	}
	_sca_decode(ws, rng, mu0, mu1);
	mp_crypto_wipe(cpack, sizeof(cpack));
}
#endif

/** M = C - B'S, one share each, then mu'. B' and C are public. A row is built once. */
static void _sca_open(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *mu0, uint8_t *mu1, const uint8_t *ct) {
	uint16_t cpack[64];
	unsigned i, j, k;
	unsigned rowb = _N * _LOGQ / 8;

#if MP_CRYPTO_SCA_SHUFFLE
	_sca_open_shuf(ws, rng, mu0, mu1, ct);
	return;
#endif

	_unpack(cpack, ct + _C1, 64);
	for(i = 0; i < _NBAR; i++) {
		uint16_t sum0[8];

		_unpack(ws->arow, ct + i * rowb, _N);
		for(j = 0; j < _NBAR; j++) {
			uint16_t w = 0;

			for(k = 0; k < _N; k++)
				w = _mac(w, ws->arow[k], ws->se[j * _N + k]);
			sum0[j] = w;
		}
		for(j = 0; j < _NBAR; j++) {
			ws->m[i * _NBAR + j] = _qsub(cpack[i * _NBAR + j], sum0[j]);
			MP_CRYPTO_MASK_PROBE(ws->m[i * _NBAR + j]);
		}
		mp_crypto_wipe(sum0, sizeof(sum0));
		mp_crypto_mask_scrub(rng);
		for(j = 0; j < _NBAR; j++) {
			uint16_t w = 0;

			for(k = 0; k < _N; k++)
				w = _mac(w, ws->arow[k], ws->se1[j * _N + k]);
			ws->m1[i * _NBAR + j] = _qsub(0, w);
		}
	}
	_sca_decode(ws, rng, mu0, mu1);
	mp_crypto_wipe(cpack, sizeof(cpack));
}

#if MP_CRYPTO_SCA_SHUFFLE
/*
 * One row of A, from its index and seedA. The other three slots of ws->arow
 * stay free for the row permutation and the column permutation: generating
 * this row does not depend on the rows around it.
 */
static void _gen_row(unsigned row, uint16_t *dst, const uint8_t *seed) {
#if _MP_FRODO_PRG == _MP_FRODO_PRG_AES
	mp_crypto_aes_public_t aes;
	uint8_t block[16], outb[16];
	unsigned j, t;

	mp_crypto_aes_public_init(&aes, seed, 16);
	for(j = 0; j < _N; j += 8) {
		memset(block, 0, 16);
		block[0] = (uint8_t)row;
		block[1] = (uint8_t)(row >> 8);
		block[2] = (uint8_t)j;
		block[3] = (uint8_t)(j >> 8);
		mp_crypto_aes_public_update_block(&aes, block, 16, outb);
		for(t = 0; t < 8; t++)
			dst[j + t] = (uint16_t)outb[2 * t] | ((uint16_t)outb[2 * t + 1] << 8);
	}
	mp_crypto_wipe(block, sizeof(block));
	mp_crypto_wipe(outb, sizeof(outb));
	mp_crypto_aes_public_free(&aes);
#else
	uint8_t in[18];

	in[0] = (uint8_t)row;
	in[1] = (uint8_t)(row >> 8);
	memcpy(in + 2, seed, 16);
	mp_crypto_shake128((uint8_t *)dst, (unsigned)(2 * _N), in, 18);
	_le(dst, _N);
	mp_crypto_wipe(in, sizeof(in));
#endif
}

/* Slot 2 is the row order, slot 1 the column order, slot 0 the generated row. */
static void _perm_rows(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng) {
	mp_crypto_mask_shuffle(rng, ws->arow + 2u * _N, _N);
	mp_crypto_mask_shuffle(rng, ws->arow + _N, _N);
}

static void _mul_sa_shuf(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *seedA) {
	unsigned t, k, u;

	_perm_rows(ws, rng);
	for(t = 0; t < _N; t++) {
		unsigned row = ws->arow[2u * _N + t];

		_gen_row(row, ws->arow, seedA);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se[k * _N + row];
			uint16_t *ep = ws->se + _NBAR * _N + k * _N;

			for(u = 0; u < _N; u++) {
				unsigned q = ws->arow[_N + u];

				ep[q] = _macb(ep[q], sp, ws->arow[q]);
			}
		}
		mp_crypto_mask_scrub(rng);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se1[k * _N + row];
			uint16_t *ep = ws->se1 + _NBAR * _N + k * _N;

			for(u = 0; u < _N; u++) {
				unsigned q = ws->arow[_N + u];

				ep[q] = _macb(ep[q], sp, ws->arow[q]);
			}
		}
	}
}

static void _mul_sb_shuf(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *pkb) {
	unsigned t, k, u, i;
	uint16_t brow[8], ip[8];

	mp_crypto_mask_shuffle(rng, ws->arow, _N);
	for(t = 0; t < _N; t++) {
		unsigned j = ws->arow[t];

		_unpack(brow, pkb + j * _PACK8, 8);
		mp_crypto_mask_shuffle(rng, ip, _NBAR);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se[k * _N + j];

			for(u = 0; u < _NBAR; u++) {
				i = ip[u];
				ws->m[k * _NBAR + i] = _macb(ws->m[k * _NBAR + i], sp, brow[i]);
			}
		}
		mp_crypto_mask_scrub(rng);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se1[k * _N + j];

			for(u = 0; u < _NBAR; u++) {
				i = ip[u];
				ws->m1[k * _NBAR + i] = _macb(ws->m1[k * _NBAR + i], sp, brow[i]);
			}
		}
		mp_crypto_wipe(brow, sizeof(brow));
	}
	for(i = 0; i < 64; i++)
		ws->m[i] = (uint16_t)(ws->m[i] & _QMASK);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 64; i++)
		ws->m1[i] = (uint16_t)(ws->m1[i] & _QMASK);
}
#endif

static void _mul_sa_sca(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *seedA) {
	unsigned i, r, k, col;

#if MP_CRYPTO_SCA_SHUFFLE
	_mul_sa_shuf(ws, rng, seedA);
	return;
#endif

	for(i = 0; i < _N; i += 4) {
		_rows(ws, i, seedA);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp[4];

			for(r = 0; r < 4; r++)
				sp[r] = ws->se[k * _N + i + r];
			for(col = 0; col < _N; col++) {
				uint16_t sum = ws->se[_NBAR * _N + k * _N + col];

				for(r = 0; r < 4; r++)
					sum = _mac(sum, sp[r], ws->arow[r * _N + col]);
				ws->se[_NBAR * _N + k * _N + col] = sum;
			}
			mp_crypto_wipe(sp, sizeof(sp));
		}
		mp_crypto_mask_scrub(rng);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp[4];

			for(r = 0; r < 4; r++)
				sp[r] = ws->se1[k * _N + i + r];
			for(col = 0; col < _N; col++) {
				uint16_t sum = ws->se1[_NBAR * _N + k * _N + col];

				for(r = 0; r < 4; r++)
					sum = _mac(sum, sp[r], ws->arow[r * _N + col]);
				ws->se1[_NBAR * _N + k * _N + col] = sum;
			}
			mp_crypto_wipe(sp, sizeof(sp));
		}
	}
}

static void _mul_sb_sca(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *pkb) {
	unsigned j, k, i;

#if MP_CRYPTO_SCA_SHUFFLE
	_mul_sb_shuf(ws, rng, pkb);
	return;
#endif

	for(j = 0; j < _N; j++) {
		uint16_t brow[8];

		_unpack(brow, pkb + j * _PACK8, 8);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se[k * _N + j];

			for(i = 0; i < _NBAR; i++)
				ws->m[k * _NBAR + i] = _mac(ws->m[k * _NBAR + i], sp, brow[i]);
		}
		mp_crypto_mask_scrub(rng);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sp = ws->se1[k * _N + j];

			for(i = 0; i < _NBAR; i++)
				ws->m1[k * _NBAR + i] = _mac(ws->m1[k * _NBAR + i], sp, brow[i]);
		}
		mp_crypto_wipe(brow, sizeof(brow));
	}
	for(i = 0; i < 64; i++)
		ws->m[i] = (uint16_t)(ws->m[i] & _QMASK);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 64; i++)
		ws->m1[i] = (uint16_t)(ws->m1[i] & _QMASK);
}

static void _sca_add_mu(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *mu0, const uint8_t *mu1) {
	unsigned mask = (1u << _B) - 1u;
	unsigned i, j, p;
	uint32_t w0[8], w1[8];
	uint16_t e0[64], e1[64];

	for(i = 0; i < 8; i++) {
		w0[i] = 0;
		for(j = 0; j < _B; j++)
			w0[i] |= (uint32_t)mu0[i * _B + j] << (8 * j);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 8; i++) {
		w1[i] = 0;
		for(j = 0; j < _B; j++)
			w1[i] |= (uint32_t)mu1[i * _B + j] << (8 * j);
	}
#if MP_CRYPTO_SCA_SHUFFLE
	{
		uint16_t perm[64];
		unsigned t;

		mp_crypto_mask_shuffle(rng, perm, 64);
		for(t = 0; t < 64; t++) {
			unsigned pi = (unsigned)perm[t] >> 3;
			unsigned pj = (unsigned)perm[t] & 7u;
			uint32_t e[2];

			e[0] = ((w0[pi] >> (_B * pj)) & mask) << (_LOGQ - _B);
			mp_crypto_mask_scrub(rng);
			e[1] = ((w1[pi] >> (_B * pj)) & mask) << (_LOGQ - _B);
			mp_crypto_mask_b2a(rng, e, _LOGQ);
			e0[perm[t]] = (uint16_t)e[0];
			mp_crypto_mask_scrub(rng);
			e1[perm[t]] = (uint16_t)e[1];
			mp_crypto_wipe(e, sizeof(e));
		}
	}
#else
	{
	unsigned p = 0;

	for(i = 0; i < 8; i++) {
		for(j = 0; j < 8; j++) {
			uint32_t e[2];

			e[0] = ((w0[i] >> (_B * j)) & mask) << (_LOGQ - _B);
			mp_crypto_mask_scrub(rng);
			e[1] = ((w1[i] >> (_B * j)) & mask) << (_LOGQ - _B);
			mp_crypto_mask_b2a(rng, e, _LOGQ);
			e0[p] = (uint16_t)e[0];
			mp_crypto_mask_scrub(rng);
			e1[p] = (uint16_t)e[1];
			p++;
			mp_crypto_wipe(e, sizeof(e));
		}
	}
	}
#endif
	for(p = 0; p < 64; p++)
		ws->m[p] = _qadd(ws->m[p], e0[p]);
	mp_crypto_mask_scrub(rng);
	for(p = 0; p < 64; p++)
		ws->m1[p] = _qadd(ws->m1[p], e1[p]);
	mp_crypto_wipe(w0, sizeof(w0));
	mp_crypto_wipe(w1, sizeof(w1));
	mp_crypto_wipe(e0, sizeof(e0));
	mp_crypto_wipe(e1, sizeof(e1));
}

static void _sca_cmp_one(mp_crypto_mask_rng_t *rng, const uint16_t *a0, const uint16_t *a1, uint16_t got, uint32_t acc[2]) {
	uint32_t x[2], t[2];

	x[0] = _qsub(*a0, got);
	mp_crypto_mask_scrub(rng);
	x[1] = *a1 & _QMASK;
	mp_crypto_mask_a2b(rng, x, _LOGQ);
	mp_crypto_mask_and(rng, t, acc, x);
	acc[0] = mp_ct_barrier(acc[0] ^ x[0] ^ t[0]);
	mp_crypto_mask_scrub(rng);
	acc[1] = mp_ct_barrier(acc[1] ^ x[1] ^ t[1]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(t, sizeof(t));
}

/** acc |= (coeff - public) on Boolean shares. The accumulator stays masked. */
static void _sca_cmp(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint16_t *a0, const uint16_t *a1, const uint8_t *packed, unsigned n, uint32_t acc[2]) {
#if MP_CRYPTO_SCA_SHUFFLE
	{
		unsigned ng = n >> 3;
		unsigned t, u, k;
		uint16_t sub[8];

		/* groups of eight, then the eight coefficients. OR is commutative. */
		mp_crypto_mask_shuffle(rng, ws->arow, ng);
		for(t = 0; t < ng; t++) {
			unsigned g = ws->arow[t];
			uint16_t got[8];

			_unpack(got, packed + g * _PACK8, 8);
			mp_crypto_mask_shuffle(rng, sub, 8);
			for(u = 0; u < 8; u++) {
				k = sub[u];
				_sca_cmp_one(rng, a0 + (g << 3) + k, a1 + (g << 3) + k, got[k], acc);
			}
			mp_crypto_wipe(got, sizeof(got));
		}
	}
#else
	{
	unsigned i, k;

	(void)ws;
	for(i = 0; i < n; i += 8) {
		uint16_t got[8];

		_unpack(got, packed + (i / 8) * _PACK8, 8);
		for(k = 0; k < 8; k++)
			_sca_cmp_one(rng, a0 + i + k, a1 + i + k, got[k], acc);
		mp_crypto_wipe(got, sizeof(got));
	}
	}
#endif
	MP_CRYPTO_MASK_PROBE(acc[0]);
}

static void _sca_shake(mp_crypto_mask_rng_t *rng, uint8_t *o0, uint8_t *o1, unsigned olen, const uint8_t *pkh, const uint8_t *mu0, const uint8_t *mu1, const uint8_t *salt) {
	mp_crypto_mask_keccak_t kc;

	mp_crypto_mask_keccak_init(&kc, _XRATE, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&kc, rng, pkh, NULL, _SS);
	mp_crypto_mask_keccak_absorb(&kc, rng, mu0, mu1, _MU);
#if _SALT
	mp_crypto_mask_keccak_absorb(&kc, rng, salt, NULL, _SALT);
#else
	(void)salt;
#endif
	mp_crypto_mask_keccak_squeeze(&kc, rng, o0, o1, olen);
	mp_crypto_mask_keccak_wipe(&kc);
}

static void _sca_ss(mp_crypto_mask_rng_t *rng, uint8_t *ss, const uint8_t *ct, const uint8_t *k0, const uint8_t *k1) {
	mp_crypto_mask_keccak_t kc;
	uint8_t a[_SS], b[_SS], o0[_SS], o1[_SS];
	unsigned i;

	memcpy(a, k0, _SS);
	mp_crypto_mask_scrub(rng);
	memcpy(b, k1, _SS);
	_sca_refresh_bool(rng, a, b, _SS);
	MP_CRYPTO_MASK_PROBE(_ld32(a));
	mp_crypto_mask_keccak_init(&kc, _XRATE, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&kc, rng, ct, NULL, MP_CRYPTO_FRODO_CT);
	mp_crypto_mask_keccak_absorb(&kc, rng, a, b, _SS);
	mp_crypto_mask_keccak_squeeze(&kc, rng, o0, o1, _SS);
	mp_crypto_mask_keccak_wipe(&kc);
	for(i = 0; i < _SS; i++)
		ss[i] = (uint8_t)(o0[i] ^ o1[i]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
}

/**
 * All-ones when acc is nonzero, else zero, as Boolean shares.
 * AND-reduction of ~acc, as in mp_crypto_mask_is_zero, stopped before the unmask.
 * That low bit is 1 when acc is 0; its complement, subtracted from 0, is the mask.
 */
static void _sca_fail_mask(mp_crypto_mask_rng_t *rng, const uint32_t acc[2], uint32_t m[2]) {
	uint32_t y[2], t[2], bit[2], zero[2];
	unsigned sh;

	y[0] = ~acc[0];
	mp_crypto_mask_scrub(rng);
	y[1] = acc[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		mp_crypto_mask_scrub(rng);
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	bit[0] = (y[0] & 1u) ^ 1u;
	mp_crypto_mask_scrub(rng);
	bit[1] = y[1] & 1u;
	zero[0] = 0;
	zero[1] = 0;
	mp_crypto_mask_refresh(rng, zero);
	mp_crypto_mask_sub(rng, m, zero, bit);
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(bit, sizeof(bit));
	mp_crypto_wipe(zero, sizeof(zero));
}

/** k = k' ^ (m & (k' ^ s)). m is 0 or all ones. */
static void _sca_select(mp_crypto_mask_rng_t *rng, uint8_t *k0, uint8_t *k1, const uint8_t *s0, const uint8_t *s1, const uint32_t m[2]) {
	uint32_t a0[_SS / 4], a1[_SS / 4], d0[_SS / 4], d1[_SS / 4];
	unsigned i, n = _SS / 4u;

	for(i = 0; i < n; i++) {
		a0[i] = _ld32(k0 + 4u * i);
		d0[i] = a0[i] ^ _ld32(s0 + 4u * i);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < n; i++) {
		a1[i] = _ld32(k1 + 4u * i);
		d1[i] = a1[i] ^ _ld32(s1 + 4u * i);
	}
	for(i = 0; i < n; i++) {
		uint32_t d[2], t[2], t1;

		d[0] = d0[i];
		mp_crypto_mask_scrub(rng);
		d[1] = d1[i];
		mp_crypto_mask_and(rng, t, m, d);
		a0[i] = mp_ct_barrier(a0[i] ^ t[0]);
		t1 = t[1];
		mp_crypto_mask_scrub(rng);
		a1[i] = mp_ct_barrier(a1[i] ^ t1);
		mp_crypto_wipe(d, sizeof(d));
		mp_crypto_wipe(t, sizeof(t));
	}
	for(i = 0; i < n; i++)
		_st32(k0 + 4u * i, a0[i]);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < n; i++)
		_st32(k1 + 4u * i, a1[i]);
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
}

/** Copy s and refresh it off to the side. priv is not written. */
static void _sca_take_s(mp_crypto_mask_rng_t *rng, const uint8_t *sk, uint8_t *s0, uint8_t *s1) {
	unsigned i;

	for(i = 0; i < _SS; i++)
		s0[i] = sk[i];
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < _SS; i++)
		s1[i] = sk[MP_CRYPTO_FRODO_PRIV_STD + i];
	_sca_refresh_bool(rng, s0, s1, _SS);
}

/**
 * One pass: every share 0, then every share 1.
 * src still holds the pair from entry; ws->sr is the mask added to it.
 * dst may be src. A second buffer is the spare slot of an A/B key.
 */
static void _sca_commit(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *dst, const uint8_t *src, const uint8_t *s0, const uint8_t *s1) {
	unsigned i;

	if(dst != src) {
		memcpy(dst + _SS, src + _SS, MP_CRYPTO_FRODO_PUB);
		memcpy(dst + _PKHOFF, src + _PKHOFF, _SS);
	}
	memcpy(dst, s0, _SS);
	for(i = 0; i < _NBAR * _N; i++) {
		uint32_t x = _u16(src + _SOFF + 2u * i);

		x = mp_ct_barrier((x + ws->sr[i]) & _QMASK);
		_p16(dst + _SOFF + 2u * i, (uint16_t)x);
	}
	mp_crypto_mask_scrub(rng);
	memcpy(dst + MP_CRYPTO_FRODO_PRIV_STD, s1, _SS);
	for(i = 0; i < _NBAR * _N; i++) {
		uint32_t y = _u16(src + MP_CRYPTO_FRODO_PRIV_STD + _SS + 2u * i);

		y = mp_ct_barrier((y + (uint32_t)_QMASK + 1u - ws->sr[i]) & _QMASK);
		_p16(dst + MP_CRYPTO_FRODO_PRIV_STD + _SS + 2u * i, (uint16_t)y);
	}
}

/** Boolean split. n is a multiple of 4 and at most the secret seed. Share 0, then share 1. */
static void _sca_xor_split(mp_crypto_mask_rng_t *rng, const uint8_t *src, uint8_t *a, uint8_t *b, unsigned n) {
	uint32_t rs[MP_CRYPTO_FRODO_SEED_SE / 4];
	unsigned i, t;

	for(i = 0, t = 0; i < n; i += 4, t++) {
		uint32_t r = mp_crypto_mask_word(rng);
		uint32_t s = _ld32(src + i);

		rs[t] = r;
		_st32(a + i, s ^ r);
		MP_CRYPTO_MASK_PROBE(s ^ r);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0, t = 0; i < n; i += 4, t++)
		_st32(b + i, rs[t]);
	mp_crypto_wipe(rs, sizeof(rs));
}

/** S and E from seedSE. Encapsulation's _sca_noise keeps the sponge and samples E'' too. */
static void _sca_noise_se(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *seed0, const uint8_t *seed1, unsigned seedlen, uint8_t dom) {
	mp_crypto_mask_keccak_t kc;

	mp_crypto_mask_keccak_init(&kc, _XRATE, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&kc, rng, &dom, NULL, 1);
	mp_crypto_mask_keccak_absorb(&kc, rng, seed0, seed1, seedlen);
	_sca_fill(ws, rng, &kc, ws->se, ws->se1, 2 * _NBAR * _N);
	mp_crypto_mask_keccak_wipe(&kc);
}

/**
 * Eight public coefficients. Each share is a sum mod 2^16; q is 2^D,
 * so the low D bits of the sum are the value the unmasked product packs.
 */
static void _sca_open8(mp_crypto_mask_rng_t *rng, uint16_t *out, const uint16_t *a0, const uint16_t *a1) {
	uint16_t b[8];
	unsigned k;

	for(k = 0; k < 8; k++)
		out[k] = a0[k];
	mp_crypto_mask_scrub(rng);
	for(k = 0; k < 8; k++)
		b[k] = a1[k];
	for(k = 0; k < 8; k++)
		out[k] = (uint16_t)(((uint32_t)out[k] + b[k]) & _QMASK);
	mp_ct_public_mem(out, sizeof(b));
	mp_crypto_wipe(b, sizeof(b));
}

#if MP_CRYPTO_SCA_ENCAPS
static void _sca_pack_open(mp_crypto_mask_rng_t *rng, uint8_t *out, const uint16_t *a0, const uint16_t *a1, unsigned n) {
	unsigned i;
	uint16_t got[8];

	for(i = 0; i < n; i += 8) {
		_sca_open8(rng, got, a0 + i, a1 + i);
		_pack(out + (i / 8) * _PACK8, got, 8);
	}
	mp_crypto_wipe(got, sizeof(got));
}
#endif

#if MP_CRYPTO_SCA_SHUFFLE
static void _mul_as_shuf(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *pkb, const uint8_t *seedA) {
	unsigned t, k, u;

	_perm_rows(ws, rng);
	for(t = 0; t < _N; t++) {
		unsigned row = ws->arow[2u * _N + t];
		uint16_t row0[8], row1[8];

		_gen_row(row, ws->arow, seedA);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sum = ws->se[_NBAR * _N + row * _NBAR + k];

			for(u = 0; u < _N; u++) {
				unsigned j = ws->arow[_N + u];

				sum = _macb(sum, ws->arow[j], ws->se[k * _N + j]);
			}
			row0[k] = sum;
		}
		mp_crypto_mask_scrub(rng);
		for(k = 0; k < _NBAR; k++) {
			uint16_t sum = ws->se1[_NBAR * _N + row * _NBAR + k];

			for(u = 0; u < _N; u++) {
				unsigned j = ws->arow[_N + u];

				sum = _macb(sum, ws->arow[j], ws->se1[k * _N + j]);
			}
			row1[k] = sum;
		}
		_sca_open8(rng, row0, row0, row1);
		_pack(pkb + row * _PACK8, row0, 8);
		mp_crypto_wipe(row0, sizeof(row0));
		mp_crypto_wipe(row1, sizeof(row1));
	}
}
#endif

/** B = A*S + E, packed into pkb. S and E stay in shares; only the row of B is opened. */
static void _mul_as_sca(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *pkb, const uint8_t *seedA) {
	unsigned i, r, k, j;

#if MP_CRYPTO_SCA_SHUFFLE
	_mul_as_shuf(ws, rng, pkb, seedA);
	return;
#endif

	for(i = 0; i < _N; i += 4) {
		_rows(ws, i, seedA);
		for(r = 0; r < 4; r++) {
			uint16_t row0[8], row1[8];

			for(k = 0; k < _NBAR; k++) {
				uint16_t sum = ws->se[_NBAR * _N + (i + r) * _NBAR + k];

				for(j = 0; j < _N; j++)
					sum = _mac(sum, ws->arow[r * _N + j], ws->se[k * _N + j]);
				row0[k] = sum;
			}
			mp_crypto_mask_scrub(rng);
			for(k = 0; k < _NBAR; k++) {
				uint16_t sum = ws->se1[_NBAR * _N + (i + r) * _NBAR + k];

				for(j = 0; j < _N; j++)
					sum = _mac(sum, ws->arow[r * _N + j], ws->se1[k * _N + j]);
				row1[k] = sum;
			}
			_sca_open8(rng, row0, row0, row1);
			_pack(pkb + (i + r) * _PACK8, row0, 8);
			mp_crypto_wipe(row0, sizeof(row0));
			mp_crypto_wipe(row1, sizeof(row1));
		}
	}
}

#endif /* MP_CRYPTO_SCA */

#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static mp_ret_t _frodo_keypair_locked(struct _frodo_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	const uint8_t *sseed;
	const uint8_t *seedse;
	const uint8_t *z;
	uint8_t *pk = pub;
	uint8_t *sk = priv;
	uint8_t *pkh;

	if(!seed || !priv || !pub || seedlen != MP_CRYPTO_FRODO_SEED)
		return(FALSE);
	sseed = seed;
	seedse = sseed + _SS;
	z = seedse + _SEEDSE;
	_xof(pk, MP_CRYPTO_FRODO_SEED_A, z, MP_CRYPTO_FRODO_SEED_A);
	_noise(ws->se, 2 * _NBAR * _N, seedse, _SEEDSE, _DOM_SE);
	_mul_as(ws, pk + MP_CRYPTO_FRODO_SEED_A, pk);
	memcpy(sk, sseed, _SS);
	memcpy(sk + _SS, pk, MP_CRYPTO_FRODO_PUB);
	_store_s(ws, sk + _SS + MP_CRYPTO_FRODO_PUB);
	pkh = sk + _SS + MP_CRYPTO_FRODO_PUB + 2u * _N * _NBAR;
	_xof(pkh, _SS, pk, MP_CRYPTO_FRODO_PUB);
	_wipe(ws);
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
static mp_ret_t _frodo_keypair_sca(struct _frodo_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	const uint8_t *sseed;
	const uint8_t *seedse;
	const uint8_t *z;
	uint8_t *pk = pub;
	uint8_t *sk = priv;
	uint8_t se0[MP_CRYPTO_FRODO_SEED_SE], se1[MP_CRYPTO_FRODO_SEED_SE];
	mp_crypto_mask_rng_t rng;
	unsigned i;

	if(!seed || !priv || !pub || seedlen != MP_CRYPTO_FRODO_SEED)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	sseed = seed;
	seedse = sseed + _SS;
	z = seedse + _SEEDSE;
	_xof(pk, MP_CRYPTO_FRODO_SEED_A, z, MP_CRYPTO_FRODO_SEED_A);
	mp_ct_public_mem(pk, MP_CRYPTO_FRODO_SEED_A);
	_sca_xor_split(&rng, sseed, sk, sk + MP_CRYPTO_FRODO_PRIV_STD, _SS);
	_sca_xor_split(&rng, seedse, se0, se1, _SEEDSE);
	_sca_noise_se(ws, &rng, se0, se1, _SEEDSE, _DOM_SE);
	mp_crypto_wipe(se0, sizeof(se0));
	mp_crypto_wipe(se1, sizeof(se1));
	_mul_as_sca(ws, &rng, pk + MP_CRYPTO_FRODO_SEED_A, pk);
	memcpy(sk + _SS, pk, MP_CRYPTO_FRODO_PUB);
	for(i = 0; i < _NBAR * _N; i++) {
		_p16(sk + _SOFF + 2u * i, (uint16_t)(ws->se[i] & _QMASK));
		MP_CRYPTO_MASK_PROBE(ws->se[i]);
	}
	mp_crypto_mask_scrub(&rng);
	for(i = 0; i < _NBAR * _N; i++)
		_p16(sk + MP_CRYPTO_FRODO_PRIV_STD + _SS + 2u * i, (uint16_t)(ws->se1[i] & _QMASK));
	_xof(sk + _PKHOFF, _SS, pk, MP_CRYPTO_FRODO_PUB);
	mp_crypto_mask_stop(&rng);
	_wipe(ws);
	return(TRUE);
}
#endif



/**
 * @brief Build a FrodoKEM key pair
 * @param[in] seed s || seedSE || z, MP_CRYPTO_FRODO_SEED bytes
 * @param[in] seedlen Length of seed
 * @param[out] priv MP_CRYPTO_FRODO_PRIV bytes
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_FRODO_PRIV
 * @param[out] pub MP_CRYPTO_FRODO_PUB bytes
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_FRODO_PUB
 * @return FALSE when the seed length is wrong, a pointer is NULL, or (MP_CRYPTO_SCA) the mask generator has no entropy. A failed call does not write priv.
 */
mp_ret_t mp_crypto_frodo_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_ret_t ret;

	if(privsize < MP_CRYPTO_FRODO_PRIV || pubsize < MP_CRYPTO_FRODO_PUB)
		return(FALSE);
	key = mp_crypto_pool_take(&_frodo_pool, &slot);
#ifdef MP_CRYPTO_SCA
	ret = _frodo_keypair_sca(&_frodo_ws[slot], seed, seedlen, priv, pub);
#else
	ret = _frodo_keypair_locked(&_frodo_ws[slot], seed, seedlen, priv, pub);
#endif
	mp_crypto_pool_give(&_frodo_pool, slot, key);
	return(ret);
}

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
/* mu0 and mu1 stay shares. This does not combine them. salt may be NULL. */
static unsigned int _frodo_encaps_shares(struct _frodo_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *pk, uint8_t *mu0, uint8_t *mu1, const uint8_t *salt, uint8_t *ss, uint8_t *ct) {
	uint8_t pkh[_SS];
	uint8_t g0[_SEEDSE + _SS], g1[_SEEDSE + _SS];
	uint8_t k0[_SS], k1[_SS];

	_xof(pkh, _SS, pk, MP_CRYPTO_FRODO_PUB);
	mp_ct_public_mem(pkh, _SS);
#if _SALT
	if(salt)
		mp_ct_public_mem(salt, _SALT);
#endif
	_sca_shake(rng, g0, g1, _SEEDSE + _SS, pkh, mu0, mu1, salt);
	memcpy(k0, g0 + _SEEDSE, _SS);
	mp_crypto_mask_scrub(rng);
	memcpy(k1, g1 + _SEEDSE, _SS);
	_sca_noise(ws, rng, g0, g1, _SEEDSE, _DOM_ENC);
	_mul_sa_sca(ws, rng, pk);
	_sca_pack_open(rng, ct, ws->se + _NBAR * _N, ws->se1 + _NBAR * _N, _NBAR * _N);
	_mul_sb_sca(ws, rng, pk + MP_CRYPTO_FRODO_SEED_A);
	_sca_add_mu(ws, rng, mu0, mu1);
	_sca_pack_open(rng, ct + _C1, ws->m, ws->m1, 64);
#if _SALT
	if(salt)
		memcpy(ct + _C1 + _C2, salt, _SALT);
#endif
	_sca_ss(rng, ss, ct, k0, k1);
	mp_crypto_wipe(pkh, sizeof(pkh));
	mp_crypto_wipe(mu0, _MU);
	mp_crypto_wipe(mu1, _MU);
	mp_crypto_wipe(g0, sizeof(g0));
	mp_crypto_wipe(g1, sizeof(g1));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_mask_stop(rng);
	_wipe(ws);
	return(MP_CRYPTO_FRODO_CT);
}

static unsigned int _frodo_encaps_sca(struct _frodo_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	const uint8_t *pk = pub;
	const uint8_t *mu;
	const uint8_t *salt;
	uint8_t mu0[_MU], mu1[_MU];
	mp_crypto_mask_rng_t rng;

	if(!pub || !coins || !ss || !ct || coinslen != MP_CRYPTO_FRODO_COINS)
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	mu = coins;
	_sca_xor_split(&rng, mu, mu0, mu1, _MU);
#if _SALT
	salt = mu + _MU;
#else
	salt = NULL;
#endif
	return(_frodo_encaps_shares(ws, &rng, pk, mu0, mu1, salt, ss, ct));
}

__attribute__((unused))
#endif
static unsigned int _frodo_encaps_locked(struct _frodo_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	const uint8_t *pk = pub;
	const uint8_t *mu;
	uint8_t g2in[_SS + _MU + _SALT];
	uint8_t g2out[_SEEDSE + _SS];
	uint8_t seedse[_SEEDSE];
	uint8_t k[_SS];

	if(!pub || !coins || !ss || !ct || coinslen != MP_CRYPTO_FRODO_COINS)
		return(0);
	mu = coins;
	_xof(g2in, _SS, pk, MP_CRYPTO_FRODO_PUB);
	memcpy(g2in + _SS, mu, _MU);
#if _SALT
	memcpy(g2in + _SS + _MU, mu + _MU, _SALT);
#endif
	_xof(g2out, _SEEDSE + _SS, g2in, _SS + _MU + _SALT);
	memcpy(seedse, g2out, _SEEDSE);
	memcpy(k, g2out + _SEEDSE, _SS);
	_noise_both(ws, seedse, _SEEDSE, _DOM_ENC);
	_mul_sa(ws, pk);
	_pack_all(ct, ws->se + _NBAR * _N, _NBAR * _N);
	_mul_sb(ws, pk + MP_CRYPTO_FRODO_SEED_A);
	_add_mu(ws, mu);
	_pack_all(ct + _C1, ws->m, 64);
#if _SALT
	memcpy(ct + _C1 + _C2, mu + _MU, _SALT);
#endif
	_ss_of(ss, ct, k);
	mp_crypto_wipe(g2in, sizeof(g2in));
	mp_crypto_wipe(g2out, sizeof(g2out));
	mp_crypto_wipe(seedse, sizeof(seedse));
	mp_crypto_wipe(k, sizeof(k));
	_wipe(ws);
	return(MP_CRYPTO_FRODO_CT);
}



/**
 * @brief Encapsulate under a FrodoKEM public key
 * @param[in] pub MP_CRYPTO_FRODO_PUB bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_FRODO_PUB
 * @param[in] coins mu, then the salt when the variant is FRODO
 * @param[in] coinslen Length of coins
 * @param[out] ss Shared secret, MP_CRYPTO_FRODO_SS bytes
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_FRODO_SS
 * @param[out] ct Ciphertext
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_FRODO_CT
 * @return The ciphertext length, or 0. With MP_CRYPTO_SCA_ENCAPS (and MP_CRYPTO_SCA), also 0 when the mask generator has no entropy; nothing is written in that case.
 */
unsigned int mp_crypto_frodo_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	unsigned int ret;

	if(publen != MP_CRYPTO_FRODO_PUB || sssize < MP_CRYPTO_FRODO_SS || ctsize < MP_CRYPTO_FRODO_CT)
		return(0);
	key = mp_crypto_pool_take(&_frodo_pool, &slot);
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
	ret = _frodo_encaps_sca(&_frodo_ws[slot], pub, coins, coinslen, ss, ct);
#else
	ret = _frodo_encaps_locked(&_frodo_ws[slot], pub, coins, coinslen, ss, ct);
#endif
	mp_crypto_pool_give(&_frodo_pool, slot, key);
	return(ret);
}

static int _draw(uint8_t *dst, unsigned n) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	if(!n)
		return(1);
	return(mp_crypto_rng_bytes(dst, n) == TRUE);
#else
	(void)dst;
	(void)n;
	return(0);
#endif
}

static unsigned int _frodo_encaps_rng_locked(struct _frodo_ws *ws, const void *pub, uint8_t *ss, uint8_t *ct) {
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_ENCAPS
	uint8_t mu0[_MU], mu1[_MU];
#if _SALT
	uint8_t salt[_SALT];
	unsigned int n;
#endif
	mp_crypto_mask_rng_t rng;

	if(!pub || !ss || !ct)
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	/* Two shares, never combined. The mask generator is the second draw. */
	if(!_draw(mu0, _MU)) {
		mp_crypto_wipe(mu0, sizeof(mu0));
		mp_crypto_mask_stop(&rng);
		return(0);
	}
	mp_crypto_mask_fill(&rng, mu1, _MU);
#if _SALT
	if(!_draw(salt, _SALT)) {
		mp_crypto_wipe(mu0, sizeof(mu0));
		mp_crypto_wipe(mu1, sizeof(mu1));
		mp_crypto_wipe(salt, sizeof(salt));
		mp_crypto_mask_stop(&rng);
		return(0);
	}
	n = _frodo_encaps_shares(ws, &rng, pub, mu0, mu1, salt, ss, ct);
	mp_crypto_wipe(salt, sizeof(salt));
	return(n);
#else
	return(_frodo_encaps_shares(ws, &rng, pub, mu0, mu1, NULL, ss, ct));
#endif
#else
	uint8_t coins[MP_CRYPTO_FRODO_COINS];
	unsigned int n;

	if(!pub || !ss || !ct)
		return(0);
	if(!_draw(coins, (unsigned)sizeof(coins))) {
		mp_crypto_wipe(coins, sizeof(coins));
		return(0);
	}
	n = _frodo_encaps_locked(ws, pub, coins, (unsigned)sizeof(coins), ss, ct);
	mp_crypto_wipe(coins, sizeof(coins));
	return(n);
#endif
}

/**
 * @brief Encapsulate, drawing the coins
 * @param[in] pub MP_CRYPTO_FRODO_PUB bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_FRODO_PUB
 * @param[out] ss Shared secret, MP_CRYPTO_FRODO_SS bytes
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_FRODO_SS
 * @param[out] ct Ciphertext
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_FRODO_CT
 * @return The ciphertext length, or 0 when a length is wrong, a pointer is missing, or the draw fails. Nothing is written on 0.
 */
unsigned int mp_crypto_frodo_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	unsigned int ret;

	if(publen != MP_CRYPTO_FRODO_PUB || sssize < MP_CRYPTO_FRODO_SS || ctsize < MP_CRYPTO_FRODO_CT)
		return(0);
	key = mp_crypto_pool_take(&_frodo_pool, &slot);
	ret = _frodo_encaps_rng_locked(&_frodo_ws[slot], pub, ss, ct);
	mp_crypto_pool_give(&_frodo_pool, slot, key);
	return(ret);
}

/** The stored SHAKE(pk) against the public key in sk. Both are public, so a mismatch may return early. */
static mp_bool_t _pkh_ok(const uint8_t *sk) {
	uint8_t dig[_SS];
	mp_bool_t ok = YES;

	_xof(dig, _SS, sk + _SS, MP_CRYPTO_FRODO_PUB);
	if(mp_ct_memneq(dig, sk + _SS + MP_CRYPTO_FRODO_PUB + 2u * _N * _NBAR, _SS))
		ok = NO;
	mp_crypto_wipe(dig, sizeof(dig));
	return(ok);
}

#ifdef MP_CRYPTO_SCA
static mp_bool_t _frodo_decaps_sca(struct _frodo_ws *ws, void *priv, void *priv_out, const void *ctin, unsigned int ctlen, uint8_t *ss) {
	uint8_t *sk = priv;
	const uint8_t *ct = ctin;
	const uint8_t *pk;
	mp_crypto_mask_rng_t rng;
	uint8_t mu0[_MU], mu1[_MU];
	uint8_t g0[_SEEDSE + _SS], g1[_SEEDSE + _SS];
	uint8_t k0[_SS], k1[_SS];
	uint8_t s0[_SS], s1[_SS];
	uint32_t acc[2], msk[2];

	if(!priv || !priv_out || !ct || !ss || ctlen != MP_CRYPTO_FRODO_CT)
		return(NO);
	if(_pkh_ok(sk) != YES)
		return(NO);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	_sca_load_s(ws, &rng, sk);
	_sca_refresh_arith(ws, &rng);
	_sca_take_s(&rng, sk, s0, s1);
	pk = sk + _SS;
	_sca_open(ws, &rng, mu0, mu1, ct);
	_sca_shake(&rng, g0, g1, _SEEDSE + _SS, sk + _PKHOFF, mu0, mu1,
#if _SALT
		ct + _C1 + _C2
#else
		NULL
#endif
	);
	memcpy(k0, g0 + _SEEDSE, _SS);
	mp_crypto_mask_scrub(&rng);
	memcpy(k1, g1 + _SEEDSE, _SS);
	_sca_noise(ws, &rng, g0, g1, _SEEDSE, _DOM_ENC);
	_mul_sa_sca(ws, &rng, pk);
	_mul_sb_sca(ws, &rng, pk + MP_CRYPTO_FRODO_SEED_A);
	_sca_add_mu(ws, &rng, mu0, mu1);
	acc[0] = 0;
	acc[1] = 0;
	_sca_cmp(ws, &rng, ws->se + _NBAR * _N, ws->se1 + _NBAR * _N, ct, _NBAR * _N, acc);
	_sca_cmp(ws, &rng, ws->m, ws->m1, ct + _C1, 64, acc);
	_sca_fail_mask(&rng, acc, msk);
	_sca_select(&rng, k0, k1, s0, s1, msk);
	_sca_ss(&rng, ss, ct, k0, k1);
	_sca_commit(ws, &rng, priv_out, sk, s0, s1);
	mp_crypto_wipe(mu0, sizeof(mu0));
	mp_crypto_wipe(mu1, sizeof(mu1));
	mp_crypto_wipe(g0, sizeof(g0));
	mp_crypto_wipe(g1, sizeof(g1));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(msk, sizeof(msk));
	mp_crypto_mask_stop(&rng);
	_wipe(ws);
	return(YES);
}
#endif

#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static mp_bool_t _frodo_decaps_locked(struct _frodo_ws *ws, const void *priv, const void *ct, unsigned int ctlen, uint8_t *ss) {
	const uint8_t *sk = priv;
	const uint8_t *pk;
	const uint8_t *pkh;
	const uint8_t *salt;
	uint8_t mu[_MU];
	uint8_t g2in[_SS + _MU + _SALT];
	uint8_t g2out[_SEEDSE + _SS];
	uint8_t k[_SS];
	uint32_t bad;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_FRODO_CT)
		return(NO);
	if(_pkh_ok(sk) != YES)
		return(NO);
	pk = sk + _SS;
	pkh = sk + _SS + MP_CRYPTO_FRODO_PUB + 2u * _N * _NBAR;
	_load_s(ws, sk + _SS + MP_CRYPTO_FRODO_PUB);
	_open(ws, mu, ct);
	memcpy(g2in, pkh, _SS);
	memcpy(g2in + _SS, mu, _MU);
#if _SALT
	salt = (const uint8_t *)ct + _C1 + _C2;
	memcpy(g2in + _SS + _MU, salt, _SALT);
#else
	salt = NULL;
	(void)salt;
#endif
	_xof(g2out, _SEEDSE + _SS, g2in, _SS + _MU + _SALT);
	memcpy(k, g2out + _SEEDSE, _SS);
	_noise_both(ws, g2out, _SEEDSE, _DOM_ENC);
	_mul_sa(ws, pk);
	bad = _diff(ws->se + _NBAR * _N, ct, _NBAR * _N);
	_mul_sb(ws, pk + MP_CRYPTO_FRODO_SEED_A);
	_add_mu(ws, mu);
	bad |= _diff(ws->m, (const uint8_t *)ct + _C1, 64);
	mp_ct_cmov(k, sk, _SS, bad);
	_ss_of(ss, ct, k);
	mp_crypto_wipe(mu, sizeof(mu));
	mp_crypto_wipe(g2in, sizeof(g2in));
	mp_crypto_wipe(g2out, sizeof(g2out));
	mp_crypto_wipe(k, sizeof(k));
	_wipe(ws);
	return(YES);
}



static mp_bool_t _frodo_decaps_finish(struct _frodo_ws *ws, void *priv, void *priv_out, const void *ct, unsigned int ctlen, uint8_t *ss) {
#ifdef MP_CRYPTO_SCA
	return(_frodo_decaps_sca(ws, priv, priv_out, ct, ctlen, ss));
#else
	mp_bool_t ok = _frodo_decaps_locked(ws, priv, ct, ctlen, ss);

	if(ok == YES && priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_FRODO_PRIV);
	return(ok);
#endif
}

/**
 * @brief Decapsulate a FrodoKEM ciphertext
 * @param[in,out] priv MP_CRYPTO_FRODO_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are written in one pass at the end, share 0 then share 1. A caller that persists the key uses mp_crypto_frodo_decaps_to and two slots, not this live buffer.
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_FRODO_PRIV
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss Shared secret, MP_CRYPTO_FRODO_SS bytes
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_FRODO_SS
 * @return NO, with ss not written, when a pointer is missing, ctlen is wrong, the stored SHAKE(pk) does not match the public key in priv, or (MP_CRYPTO_SCA) the mask generator has no entropy. No entropy leaves priv untouched. YES otherwise: the shared secret, or the implicit-rejection secret.
 */
mp_bool_t mp_crypto_frodo_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_bool_t ret;

	if(privlen != MP_CRYPTO_FRODO_PRIV || sssize < MP_CRYPTO_FRODO_SS)
		return(NO);
	key = mp_crypto_pool_take(&_frodo_pool, &slot);
	ret = _frodo_decaps_finish(&_frodo_ws[slot], priv, priv, ct, ctlen, ss);
	mp_crypto_pool_give(&_frodo_pool, slot, key);
	return(ret);
}

/**
 * @brief Decapsulate into a second secret-key slot
 *
 * priv is not modified. With MP_CRYPTO_SCA the refreshed shares are written
 * in one pass, share 0 then share 1, into priv_out. Keep two persistent
 * slots: decapsulate into the spare one, then publish it. The live slot
 * stays a valid key if power is lost during that write. Without
 * MP_CRYPTO_SCA, priv_out receives a copy of priv. The same buffer for
 * priv and priv_out is the in-place decapsulation.
 *
 * @param[in] priv MP_CRYPTO_FRODO_PRIV bytes
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_FRODO_PRIV
 * @param[out] priv_out Refreshed key, MP_CRYPTO_FRODO_PRIV bytes
 * @param[in] privoutsize Bytes available at priv_out, at least MP_CRYPTO_FRODO_PRIV
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss Shared secret, MP_CRYPTO_FRODO_SS bytes
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_FRODO_SS
 * @return NO, with neither ss nor priv_out written, in the same cases as mp_crypto_frodo_decaps, and when priv_out is missing or privoutsize is short. YES otherwise.
 */
mp_bool_t mp_crypto_frodo_decaps_to(void *priv, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_bool_t ret;

	if(!priv_out || privlen != MP_CRYPTO_FRODO_PRIV || privoutsize < MP_CRYPTO_FRODO_PRIV || sssize < MP_CRYPTO_FRODO_SS)
		return(NO);
	key = mp_crypto_pool_take(&_frodo_pool, &slot);
	ret = _frodo_decaps_finish(&_frodo_ws[slot], priv, priv_out, ct, ctlen, ss);
	mp_crypto_pool_give(&_frodo_pool, slot, key);
	return(ret);
}

#ifdef MP_CRYPTO_SCA
/**
 * @brief Standard FrodoKEM secret key to masked shares
 * @param[in] std MP_CRYPTO_FRODO_PRIV_STD bytes, s || pk || S || SHAKE(pk)
 * @param[in] stdlen Length of std, exactly MP_CRYPTO_FRODO_PRIV_STD
 * @param[out] priv Masked key, MP_CRYPTO_FRODO_PRIV bytes
 * @param[in] privsize Bytes available at priv
 * @return FALSE when a length is wrong or the mask generator has no entropy
 */
mp_ret_t mp_crypto_frodo_priv_import(const void *std, unsigned int stdlen, void *priv, unsigned int privsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_crypto_mask_rng_t rng;
	mp_ret_t ret = FALSE;

	if(!std || !priv || stdlen != MP_CRYPTO_FRODO_PRIV_STD || privsize < MP_CRYPTO_FRODO_PRIV)
		return(FALSE);
	key = mp_crypto_pool_take(&_frodo_pool, &slot);
	if(mp_crypto_mask_start(&rng) == TRUE) {
		_sca_split(&_frodo_ws[slot], &rng, std, priv);
		mp_crypto_mask_stop(&rng);
		ret = TRUE;
	}
	mp_crypto_pool_give(&_frodo_pool, slot, key);
	return(ret);
}

/**
 * @brief Masked FrodoKEM secret key back to the standard layout
 * @param[in] priv MP_CRYPTO_FRODO_PRIV bytes
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_FRODO_PRIV
 * @param[out] std Standard key, MP_CRYPTO_FRODO_PRIV_STD bytes
 * @param[in] stdsize Bytes available at std
 * @return FALSE when a length is wrong
 */
mp_ret_t mp_crypto_frodo_priv_export(const void *priv, unsigned int privlen, void *std, unsigned int stdsize) {
	if(!priv || !std || privlen != MP_CRYPTO_FRODO_PRIV || stdsize < MP_CRYPTO_FRODO_PRIV_STD)
		return(FALSE);
	_sca_join(priv, std);
	return(TRUE);
}
#endif

static mp_bool_t _frodo_decaps_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss) {
	static int said;

	if(!ss || (ctlen && !ct))
		return(NO);
#ifdef MP_ARCH_FRODO
	mp_bool_t ok;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_FRODO) != YES)
		return(NO);
#endif
	ok = mp_arch_frodo_decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	if(ok != YES && !__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
		mp_printk("FrodoKEM: the accelerator refused the fuse");
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
		mp_printk("FrodoKEM: this build has no fuse");
	return(NO);
#endif
}



/**
 * @brief Decapsulate with a fuse slot
 *
 * A series that declares a FrodoKEM accelerator provides mp_arch_frodo_decaps_fuse().
 * wrapped is the blob that arch defines. This function does not burn a fuse.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_FRODO
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss Shared secret, MP_CRYPTO_FRODO_SS bytes
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_FRODO_SS
 * @return YES when the accelerator wrote ss, NO when this series has none
 */
mp_bool_t mp_crypto_frodo_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	if(sssize < MP_CRYPTO_FRODO_SS)
		return(NO);
	return(_frodo_decaps_fuse_locked(fuse, wrapped, wrappedlen, ct, ctlen, ss));
}


/**@}*/

#endif
