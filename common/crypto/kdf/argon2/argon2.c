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

#ifdef SUPPORT_COMMON_CRYPTO_KDF_ARGON2

#include <crypto/blake2.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif

/*
 * Without MP_CRYPTO_SCA, d, i and id are the RFC and stay interoperable.
 * With MP_CRYPTO_SCA the same three run on Boolean shares. H0, H' and
 * the matrix stay shared: a leak of those early values would be a cheap
 * offline dictionary filter that skips the memory. Argon2i addresses
 * come from the public counters. Argon2d and the data-dependent half of
 * Argon2id recombine one 64-bit word, _open_ref64(), the first word of
 * the previous block (RFC 9106 section 3.4), and use it as an address.
 * That is the specification's leak. It is not hidden with mp_ct_public.
 * There is no oblivious scan. Argon2i is the variant to use under SCA.
 */
#if !MP_CRYPTO_BLAKE2B
	#error Argon2 needs BLAKE2b (MP_CRYPTO_BLAKE2B)
#endif

#include <crypto/ct.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC)
	#include <crypto/hash.h>
	#include <crypto/hmac.h>
#endif

/**
@defgroup mpCommonArgon2 Argon2

@ingroup mpCommon

@brief Argon2d, Argon2i and Argon2id (RFC 9106 version 0x13)

The caller owns the context, the workspace and the tag. Nothing is
allocated. The matrix is m' 1 KiB blocks, m' = 4*p*floor(m/(4*p)).
H0 includes the requested m, not m'. One thread walks slices,
then lanes. Passes after the first xor into the blocks they replace.

Without MP_CRYPTO_SCA the three variants are the RFC, and fBlaMka
multiplies through mp_ct_mul. That does not hide addresses. With
MP_CRYPTO_SCA, H0 uses mp_crypto_blake2b_init_secret(), update_secret()
for the password and K, and update() for the public parameters, the
salt and X. H' and the matrix stay on shares. fBlaMka converts the low
halves with mp_crypto_mask_b2a64(), multiplies them with
mp_crypto_mask_mul_a64(), shifts the arithmetic shares (times two) and
converts back with mp_crypto_mask_a2b64(). The raw tag is recombined
only into the caller's output buffer. mp_crypto_argon2_shares()
writes that tag as two shares instead.

Argon2i builds its reference from an address block whose inputs are
only the public counters (pass, lane, slice, m', t, type). That block
uses the public permutation. The password does not enter it.

Argon2d, and Argon2id from the third slice of the first pass on, take
the reference from the previous block (RFC 9106 section 3.4). Under
MP_CRYPTO_SCA, _open_ref64() recombines that one word for the address.
Nothing else in the matrix is opened. A cache, a bus, or any
data-dependent memory system can see the address. Argon2id's
data-dependent half is about half a pass of that filter per guess.
A cacheless MCU is not immune. PHC encode does not hash a secret.

The global crypto lock is not taken. The yield callback runs with no
lock held; this file does not call the scheduler.

@{
*/

#define _BLOCK 1024u
#define _WORDS 128u
/** Accept token. Not 0 and not 1, so a stuck flag is not a pass. */
#define _ACCEPT 0xC3A5u
/** Test hook: force the first comparison to succeed. */
#define _FAULT_CMP 1
/** Test hook: report a completed-block count of 0 (a skipped fill). */
#define _FAULT_BLOCKS 2

static int _fault(void) {
#ifdef MP_ARGON2_TEST_FAULT
	extern int mp_crypto_argon2_test_fault;

	return(mp_crypto_argon2_test_fault);
#else
	return(0);
#endif
}

static uint32_t _token_eq(uint32_t equal) {
	return(mp_ct_select(mp_ct_mask(equal), _ACCEPT, 0));
}

/* Both comparisons and the completed-block count. Anything else is 0. */
static uint32_t _decide(uint32_t t1, uint32_t t2, uint32_t count_ok) {
	uint32_t m = mp_ct_mask(mp_ct_eq(t1, _ACCEPT))
		& mp_ct_mask(mp_ct_eq(t2, _ACCEPT))
		& mp_ct_mask(count_ok);

	return(mp_ct_select(m, _ACCEPT, 0));
}

typedef mp_crypto_argon2_word_t _word_t;

static void _le32(uint8_t p[4], uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static uint64_t _le64(const uint8_t *p) {
	return((uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24)
		| ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) | ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56));
}

static void _put64(uint8_t *p, uint64_t w) {
	p[0] = (uint8_t)w;
	p[1] = (uint8_t)(w >> 8);
	p[2] = (uint8_t)(w >> 16);
	p[3] = (uint8_t)(w >> 24);
	p[4] = (uint8_t)(w >> 32);
	p[5] = (uint8_t)(w >> 40);
	p[6] = (uint8_t)(w >> 48);
	p[7] = (uint8_t)(w >> 56);
}

static int _span(const void *p, size_t n, uintptr_t *a, uintptr_t *b) {
	uintptr_t s;

	if(!n) {
		*a = 0;
		*b = 0;
		return(1);
	}
	if(!p)
		return(0);
	s = (uintptr_t)p;
	if(n > UINTPTR_MAX - s)
		return(0);
	*a = s;
	*b = s + n;
	return(1);
}

static int _overlap(const void *p, size_t n, const void *q, size_t m) {
	uintptr_t a0, a1, b0, b1;

	if(!_span(p, n, &a0, &a1) || !_span(q, m, &b0, &b1))
		return(1);
	if(a0 == a1 || b0 == b1)
		return(0);
	return(a0 < b1 && b0 < a1);
}

static int _ptr_ok(const void *p, uint32_t n) {
	uintptr_t start, end;

	return((size_t)n == n && _span(p, (size_t)n, &start, &end));
}

static int _param_rfc(const mp_crypto_argon2_param_t *par) {
	uint32_t sync;

	if(!par)
		return(0);
	if(par->version != MP_CRYPTO_ARGON2_VERSION)
		return(0);
	if(par->type != MP_CRYPTO_ARGON2_D && par->type != MP_CRYPTO_ARGON2_I && par->type != MP_CRYPTO_ARGON2_ID)
		return(0);
	if(par->p < 1 || par->p > MP_CRYPTO_ARGON2_P_MAX)
		return(0);
	if(par->t < 1)
		return(0);
	sync = par->p << 3;
	if(par->m < sync)
		return(0);
	return(1);
}

/* Arguments are public. Keep divisions out of the audited fill loop. */
static __attribute__((noinline)) int _round_m(const mp_crypto_argon2_param_t *par, uint32_t *m_prime, uint32_t *lane, uint32_t *seg) {
	uint32_t column, q, mp, ll;

	column = par->p << 2;
	q = par->m / column;
	if(q < 2)
		return(0);
	mp = column * q;
	ll = q << 2;
	*m_prime = mp;
	*lane = ll;
	*seg = ll >> 2;
	return(1);
}

static int _size_mul(size_t a, size_t b, size_t *out) {
	if(a != 0 && b > SIZE_MAX / a)
		return(0);
	*out = a * b;
	return(1);
}

static int _size_add(size_t a, size_t b, size_t *out) {
	if(a > SIZE_MAX - b)
		return(0);
	*out = a + b;
	return(1);
}

/* payload after the caller pointer is aligned up to 8 */
static int _layout_bytes(uint32_t m_prime, uint32_t outlen, size_t *bytes) {
	size_t matrix, scratch, stage, body;

	if((size_t)m_prime != m_prime || (size_t)outlen != outlen)
		return(0);
	if(!_size_mul((size_t)m_prime, _BLOCK, &matrix))
		return(0);
#ifdef MP_CRYPTO_SCA
	/* Two shares of the matrix, shared R and tmp, and the public address scratch. */
	if(!_size_mul(matrix, 2, &matrix))
		return(0);
	if(!_size_mul(8, _BLOCK, &scratch))
		return(0);
	if(!_size_mul((size_t)outlen, 2, &stage))
		return(0);
#else
	if(!_size_mul(4, _BLOCK, &scratch))
		return(0);
	stage = (size_t)outlen;
#endif
	if(!_size_add(matrix, scratch, &body) || !_size_add(body, stage, &body))
		return(0);
	if(!_size_add(body, 7, bytes))
		return(0);
	return(1);
}

static int _under_policy(const mp_crypto_argon2_policy_t *pol, const mp_crypto_argon2_param_t *par, uint32_t salt_len, uint32_t tag_len) {
	uint32_t mmin, smin, tmin, pmin;

	if(!pol || !_param_rfc(par))
		return(0);
	if(pol->types && !(pol->types & (1u << par->type)))
		return(0);
	/* floors: p >= 1, t >= 1, salt >= 8, tag >= 4, m >= 8*p. A policy minimum below the floor is raised. */
	pmin = pol->p_min < 1 ? 1 : pol->p_min;
	if(par->p < pmin || par->p > pol->p_max)
		return(0);
	if(par->t < (pol->t_min < 1 ? 1 : pol->t_min) || par->t > pol->t_max)
		return(0);
	mmin = pol->m_min;
	if(mmin < (par->p << 3))
		mmin = par->p << 3;
	if(par->m < mmin || par->m > pol->m_max)
		return(0);
	smin = pol->salt_min < MP_CRYPTO_ARGON2_SALT_MIN ? MP_CRYPTO_ARGON2_SALT_MIN : pol->salt_min;
	tmin = pol->tag_min < MP_CRYPTO_ARGON2_TAG_MIN ? MP_CRYPTO_ARGON2_TAG_MIN : pol->tag_min;
	if(pol->salt_max < smin || pol->tag_max < tmin)
		return(0);
	if(salt_len < smin || salt_len > pol->salt_max)
		return(0);
	if(tag_len < tmin || tag_len > pol->tag_max)
		return(0);
	return(1);
}

mp_ret_t mp_crypto_argon2_workspace(const mp_crypto_argon2_param_t *param, uint32_t outlen, size_t *bytes, size_t *align) {
	uint32_t m_prime, lane, seg;
	size_t n;

	if(!bytes || !align || outlen < MP_CRYPTO_ARGON2_TAG_MIN || !_param_rfc(param))
		return(FALSE);
	if(!_round_m(param, &m_prime, &lane, &seg) || !_layout_bytes(m_prime, outlen, &n))
		return(FALSE);
	*bytes = n;
	*align = 8;
	return(TRUE);
}

mp_ret_t mp_crypto_argon2_phc_workspace(const mp_crypto_argon2_policy_t *policy, size_t *bytes, size_t *align) {
	mp_crypto_argon2_param_t par;
	size_t az, extra, n, al;
	uint32_t tag;

	if(!policy || !bytes || !align)
		return(FALSE);
	if(policy->m_max < 8 || policy->tag_max < MP_CRYPTO_ARGON2_TAG_MIN || policy->salt_max < MP_CRYPTO_ARGON2_SALT_MIN)
		return(FALSE);
	if(policy->m_min > policy->m_max || policy->t_min > policy->t_max || policy->p_min > policy->p_max)
		return(FALSE);
	tag = policy->tag_max;
	memset(&par, 0, sizeof(par));
	par.m = policy->m_max;
	par.t = 1;
	par.p = 1;
	par.version = MP_CRYPTO_ARGON2_VERSION;
	par.type = MP_CRYPTO_ARGON2_I;
	if(mp_crypto_argon2_workspace(&par, tag, &az, &al) != TRUE)
		return(FALSE);
	/* salt, the tag from the string, and the recomputed tag (two shares under SCA). */
	if((size_t)policy->salt_max != policy->salt_max || (size_t)policy->tag_max != policy->tag_max)
		return(FALSE);
	if(!_size_add((size_t)policy->salt_max, (size_t)policy->tag_max, &extra)
		|| !_size_add(extra, (size_t)policy->tag_max, &extra)
#ifdef MP_CRYPTO_SCA
		|| !_size_add(extra, (size_t)policy->tag_max, &extra)
#endif
		|| !_size_add(az, extra, &n))
		return(FALSE);
	*bytes = n;
	*align = al;
	return(TRUE);
}

static mp_ret_t _b2_update(mp_crypto_blake2b_t *st, const void *data, uint32_t len) {
	const uint8_t *p = data;

	if(len && !data)
		return(FALSE);
	while(len) {
		unsigned int n = len > 1024u ? 1024u : (unsigned int)len;

		if(mp_crypto_blake2b_update(st, p, n) != TRUE) {
			mp_crypto_wipe(st, sizeof(*st));
			return(FALSE);
		}
		p += n;
		len -= n;
	}
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA

static void _skip_empty(mp_crypto_argon2_ctx_t *ctx);
static void _advance(mp_crypto_argon2_ctx_t *ctx);
static void _addr_init(mp_crypto_argon2_ctx_t *ctx);
static void _next_addresses(mp_crypto_argon2_ctx_t *ctx);
static uint32_t _mod_public(uint32_t x, uint32_t m, uint64_t mu);
static uint32_t _index_alpha(const mp_crypto_argon2_ctx_t *ctx, uint32_t rand32, uint32_t ref_lane);
static _word_t *_block_at(mp_crypto_argon2_ctx_t *ctx, uint32_t lane, uint32_t index);
static _word_t *_addr(mp_crypto_argon2_ctx_t *ctx);
static void _wipe_ctx(mp_crypto_argon2_ctx_t *ctx);

static mp_crypto_mask_rng_t *_rng(mp_crypto_argon2_ctx_t *ctx) {
	return((mp_crypto_mask_rng_t *)ctx->mask);
}

static _word_t *_b1(const mp_crypto_argon2_ctx_t *ctx, uint32_t lane, uint32_t index) {
	return(ctx->matrix1 + ((size_t)lane * ctx->lane_length + index) * _WORDS);
}

/*
 * RFC 9106 section 3.4. The only value opened before the tag: J1||J2, the
 * first word of the previous block, used as the data-dependent address.
 * Argon2i does not call this. Not mp_ct_public: a taint build of Argon2d
 * still sees the address. There is no oblivious scan of the lane.
 */
static uint64_t _open_ref64(uint64_t share0, uint64_t share1) {
	return(mp_ct_barrier64(share0) ^ mp_ct_barrier64(share1));
}

static mp_ret_t _b2_sec(mp_crypto_blake2b_t *st, const void *data, uint32_t len) {
	const uint8_t *p = data;

	if(len && !data)
		return(FALSE);
	while(len) {
		unsigned int n = len > 1024u ? 1024u : (unsigned int)len;

		if(mp_crypto_blake2b_update_secret(st, p, n) != TRUE) {
			mp_crypto_wipe(st, sizeof(*st));
			return(FALSE);
		}
		p += n;
		len -= n;
	}
	return(TRUE);
}

static mp_ret_t _b2_sh(mp_crypto_blake2b_t *st, const uint8_t *a, const uint8_t *b, uint32_t len) {
	if(len && (!a || !b))
		return(FALSE);
	while(len) {
		unsigned int n = len > 1024u ? 1024u : (unsigned int)len;

		if(mp_crypto_blake2b_update_shares(st, a, b, n) != TRUE) {
			mp_crypto_wipe(st, sizeof(*st));
			return(FALSE);
		}
		a += n;
		b += n;
		len -= n;
	}
	return(TRUE);
}

/* V is the 64-byte shared hash. The first 32 bytes are already the next output chunk. */
static mp_ret_t _expand_v(uint8_t v0[64], uint8_t v1[64], uint8_t *out0, uint8_t *out1, uint32_t outlen) {
	uint8_t n0[64], n1[64];
	uint8_t *o0, *o1;
	uint32_t left;
	unsigned int i;

	for(i = 0; i < 32u; i++)
		out0[i] = v0[i];
	__asm__ volatile("" ::: "memory");
	for(i = 0; i < 32u; i++)
		out1[i] = v1[i];
	o0 = out0 + 32;
	o1 = out1 + 32;
	left = outlen - 32u;
	while(left > 64u) {
		mp_crypto_blake2b_t st;

		if(mp_crypto_blake2b_init_secret(&st, 64) != TRUE) {
			mp_crypto_wipe(n0, sizeof(n0));
			mp_crypto_wipe(n1, sizeof(n1));
			return(FALSE);
		}
		if(_b2_sh(&st, v0, v1, 64) != TRUE || mp_crypto_blake2b_final_shares(&st, n0, n1) != TRUE) {
			mp_crypto_wipe(n0, sizeof(n0));
			mp_crypto_wipe(n1, sizeof(n1));
			return(FALSE);
		}
		memcpy(v0, n0, 64);
		memcpy(v1, n1, 64);
		memcpy(o0, v0, 32);
		memcpy(o1, v1, 32);
		o0 += 32;
		o1 += 32;
		left -= 32u;
	}
	{
		mp_crypto_blake2b_t st;

		if(mp_crypto_blake2b_init_secret(&st, left) != TRUE
			|| _b2_sh(&st, v0, v1, 64) != TRUE
			|| mp_crypto_blake2b_final_shares(&st, o0, o1) != TRUE) {
			mp_crypto_wipe(n0, sizeof(n0));
			mp_crypto_wipe(n1, sizeof(n1));
			return(FALSE);
		}
	}
	mp_crypto_wipe(n0, sizeof(n0));
	mp_crypto_wipe(n1, sizeof(n1));
	return(TRUE);
}

static mp_ret_t _hprime_sh(const uint8_t *in0, const uint8_t *in1, uint32_t inlen, uint8_t *out0, uint8_t *out1, uint32_t outlen) {
	mp_crypto_blake2b_t st;
	uint8_t lenb[4], v0[64], v1[64];

	_le32(lenb, outlen);
	if(outlen <= 64) {
		if(mp_crypto_blake2b_init_secret(&st, outlen) != TRUE)
			return(FALSE);
		if(_b2_update(&st, lenb, 4) != TRUE || _b2_sh(&st, in0, in1, inlen) != TRUE
			|| mp_crypto_blake2b_final_shares(&st, out0, out1) != TRUE) {
			mp_crypto_wipe(lenb, sizeof(lenb));
			return(FALSE);
		}
		mp_crypto_wipe(lenb, sizeof(lenb));
		return(TRUE);
	}
	if(mp_crypto_blake2b_init_secret(&st, 64) != TRUE)
		return(FALSE);
	if(_b2_update(&st, lenb, 4) != TRUE || _b2_sh(&st, in0, in1, inlen) != TRUE
		|| mp_crypto_blake2b_final_shares(&st, v0, v1) != TRUE) {
		mp_crypto_wipe(lenb, sizeof(lenb));
		mp_crypto_wipe(v0, sizeof(v0));
		mp_crypto_wipe(v1, sizeof(v1));
		return(FALSE);
	}
	mp_crypto_wipe(lenb, sizeof(lenb));
	if(_expand_v(v0, v1, out0, out1, outlen) != TRUE) {
		mp_crypto_wipe(v0, sizeof(v0));
		mp_crypto_wipe(v1, sizeof(v1));
		return(FALSE);
	}
	mp_crypto_wipe(v0, sizeof(v0));
	mp_crypto_wipe(v1, sizeof(v1));
	return(TRUE);
}

/* First blocks: LE32(1024) || H0 shares || LE32(index) || LE32(lane). */
static mp_ret_t _hprime_head(mp_crypto_argon2_ctx_t *ctx, uint32_t which, uint8_t *out0, uint8_t *out1) {
	mp_crypto_blake2b_t st;
	uint8_t lenb[4], tail[8], v0[64], v1[64];

	_le32(lenb, _BLOCK);
	_le32(tail, which);
	_le32(tail + 4, ctx->lane);
	if(mp_crypto_blake2b_init_secret(&st, 64) != TRUE)
		return(FALSE);
	if(_b2_update(&st, lenb, 4) != TRUE
		|| _b2_sh(&st, ctx->h0_sh[0], ctx->h0_sh[1], 64) != TRUE
		|| _b2_update(&st, tail, 8) != TRUE
		|| mp_crypto_blake2b_final_shares(&st, v0, v1) != TRUE) {
		mp_crypto_wipe(lenb, sizeof(lenb));
		mp_crypto_wipe(tail, sizeof(tail));
		mp_crypto_wipe(v0, sizeof(v0));
		mp_crypto_wipe(v1, sizeof(v1));
		return(FALSE);
	}
	mp_crypto_wipe(lenb, sizeof(lenb));
	mp_crypto_wipe(tail, sizeof(tail));
	if(_expand_v(v0, v1, out0, out1, _BLOCK) != TRUE) {
		mp_crypto_wipe(v0, sizeof(v0));
		mp_crypto_wipe(v1, sizeof(v1));
		return(FALSE);
	}
	mp_crypto_wipe(v0, sizeof(v0));
	mp_crypto_wipe(v1, sizeof(v1));
	return(TRUE);
}

static mp_ret_t _h0_m(mp_crypto_argon2_ctx_t *ctx, const void *password, uint32_t password_len,
	const void *salt, uint32_t salt_len, const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len) {
	mp_crypto_blake2b_t st;
	uint8_t w[4];
	uint32_t fields[6];
	int i;

	fields[0] = ctx->param.p;
	fields[1] = ctx->outlen;
	fields[2] = ctx->param.m;
	fields[3] = ctx->param.t;
	fields[4] = ctx->param.version;
	fields[5] = (uint32_t)ctx->param.type;
	if(mp_crypto_blake2b_init_secret(&st, 64) != TRUE)
		return(FALSE);
	for(i = 0; i < 6; i++) {
		_le32(w, fields[i]);
		if(_b2_update(&st, w, 4) != TRUE) {
			mp_crypto_wipe(w, sizeof(w));
			return(FALSE);
		}
	}
	_le32(w, password_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_sec(&st, password, password_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	_le32(w, salt_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_update(&st, salt, salt_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	_le32(w, secret_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_sec(&st, secret, secret_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	_le32(w, ad_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_update(&st, ad, ad_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	mp_crypto_wipe(w, sizeof(w));
	if(mp_crypto_blake2b_final_shares(&st, ctx->h0_sh[0], ctx->h0_sh[1]) != TRUE)
		return(FALSE);
	mp_crypto_wipe(ctx->h0, sizeof(ctx->h0));
	return(TRUE);
}

/* fBlaMka on Boolean shares: x + y + 2 * lo32(x) * lo32(y) mod 2^64. */
static void _fblamka_m(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]) {
	uint64_t xx[2], yy[2], lx[2], ly[2], prod[2], sum[2];

	xx[0] = x[0];
	xx[1] = x[1];
	yy[0] = y[0];
	yy[1] = y[1];
	lx[0] = (uint64_t)(uint32_t)xx[0];
	lx[1] = (uint64_t)(uint32_t)xx[1];
	ly[0] = (uint64_t)(uint32_t)yy[0];
	ly[1] = (uint64_t)(uint32_t)yy[1];
	mp_crypto_mask_refresh64(rng, lx);
	mp_crypto_mask_refresh64(rng, ly);
	mp_crypto_mask_b2a64(rng, lx);
	mp_crypto_mask_b2a64(rng, ly);
	mp_crypto_mask_mul_a64(rng, prod, lx, ly);
	prod[0] = mp_ct_barrier64(prod[0] << 1);
	prod[1] = mp_ct_barrier64(prod[1] << 1);
	mp_crypto_mask_a2b64(rng, prod);
	mp_crypto_mask_add64(rng, sum, xx, yy);
	mp_crypto_mask_add64(rng, z, sum, prod);
	MP_CRYPTO_MASK_PROBE((uint32_t)z[0]);
	mp_crypto_wipe(xx, sizeof(xx));
	mp_crypto_wipe(yy, sizeof(yy));
	mp_crypto_wipe(lx, sizeof(lx));
	mp_crypto_wipe(ly, sizeof(ly));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(sum, sizeof(sum));
}

static void _xor_rot_m(uint64_t x0, uint64_t x1, uint64_t y0, uint64_t y1, unsigned int n, uint64_t *o0, uint64_t *o1) {
	uint64_t a = mp_ct_barrier64(x0 ^ y0);
	uint64_t b = mp_ct_barrier64(x1 ^ y1);

	*o0 = mp_ct_barrier64((a >> n) | (a << (64u - n)));
	*o1 = mp_ct_barrier64((b >> n) | (b << (64u - n)));
}

static void _gb_m(mp_crypto_mask_rng_t *rng, uint64_t *a0, uint64_t *a1, uint64_t *b0, uint64_t *b1,
	uint64_t *c0, uint64_t *c1, uint64_t *d0, uint64_t *d1) {
	uint64_t x[2], y[2], z[2];

	x[0] = *a0;
	x[1] = *a1;
	y[0] = *b0;
	y[1] = *b1;
	_fblamka_m(rng, z, x, y);
	*a0 = z[0];
	*a1 = z[1];
	_xor_rot_m(*d0, *d1, *a0, *a1, 32, d0, d1);
	x[0] = *c0;
	x[1] = *c1;
	y[0] = *d0;
	y[1] = *d1;
	_fblamka_m(rng, z, x, y);
	*c0 = z[0];
	*c1 = z[1];
	_xor_rot_m(*b0, *b1, *c0, *c1, 24, b0, b1);
	x[0] = *a0;
	x[1] = *a1;
	y[0] = *b0;
	y[1] = *b1;
	_fblamka_m(rng, z, x, y);
	*a0 = z[0];
	*a1 = z[1];
	_xor_rot_m(*d0, *d1, *a0, *a1, 16, d0, d1);
	x[0] = *c0;
	x[1] = *c1;
	y[0] = *d0;
	y[1] = *d1;
	_fblamka_m(rng, z, x, y);
	*c0 = z[0];
	*c1 = z[1];
	_xor_rot_m(*b0, *b1, *c0, *c1, 63, b0, b1);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
}

static void _round_blk(mp_crypto_mask_rng_t *rng, uint64_t *v0, uint64_t *v1) {
	_gb_m(rng, &v0[0], &v1[0], &v0[4], &v1[4], &v0[8], &v1[8], &v0[12], &v1[12]);
	_gb_m(rng, &v0[1], &v1[1], &v0[5], &v1[5], &v0[9], &v1[9], &v0[13], &v1[13]);
	_gb_m(rng, &v0[2], &v1[2], &v0[6], &v1[6], &v0[10], &v1[10], &v0[14], &v1[14]);
	_gb_m(rng, &v0[3], &v1[3], &v0[7], &v1[7], &v0[11], &v1[11], &v0[15], &v1[15]);
	_gb_m(rng, &v0[0], &v1[0], &v0[5], &v1[5], &v0[10], &v1[10], &v0[15], &v1[15]);
	_gb_m(rng, &v0[1], &v1[1], &v0[6], &v1[6], &v0[11], &v1[11], &v0[12], &v1[12]);
	_gb_m(rng, &v0[2], &v1[2], &v0[7], &v1[7], &v0[8], &v1[8], &v0[13], &v1[13]);
	_gb_m(rng, &v0[3], &v1[3], &v0[4], &v1[4], &v0[9], &v1[9], &v0[14], &v1[14]);
}

static void _share_xor(uint64_t *d, const uint64_t *a, const uint64_t *b) {
	unsigned int i;

	for(i = 0; i < _WORDS; i++) {
		uint64_t x = a[i];

		if(b)
			x ^= b[i];
		d[i] = mp_ct_barrier64(x);
	}
}

static void _fill_block_m(mp_crypto_argon2_ctx_t *ctx, const _word_t *prev0, const _word_t *prev1,
	const _word_t *ref0, const _word_t *ref1, _word_t *next0, _word_t *next1, int with_xor) {
	mp_crypto_mask_rng_t *rng = _rng(ctx);
	_word_t *r0 = ctx->sh_r;
	_word_t *r1 = ctx->sh_r + _WORDS;
	_word_t *t0 = ctx->sh_tmp;
	_word_t *t1 = ctx->sh_tmp + _WORDS;
	unsigned int i, j;

	_share_xor(r0, ref0, prev0);
	__asm__ volatile("" ::: "memory");
	_share_xor(r1, ref1, prev1);
	memcpy(t0, r0, _BLOCK);
	__asm__ volatile("" ::: "memory");
	memcpy(t1, r1, _BLOCK);
	if(with_xor) {
		_share_xor(t0, t0, next0);
		__asm__ volatile("" ::: "memory");
		_share_xor(t1, t1, next1);
	}
	for(i = 0; i < 8u; i++)
		_round_blk(rng, r0 + 16u * i, r1 + 16u * i);
	for(i = 0; i < 8u; i++) {
		uint64_t w0[16], w1[16];

		for(j = 0; j < 8u; j++) {
			w0[j * 2u] = r0[16u * j + 2u * i];
			w0[j * 2u + 1u] = r0[16u * j + 2u * i + 1u];
			w1[j * 2u] = r1[16u * j + 2u * i];
			w1[j * 2u + 1u] = r1[16u * j + 2u * i + 1u];
		}
		_round_blk(rng, w0, w1);
		for(j = 0; j < 8u; j++) {
			r0[16u * j + 2u * i] = w0[j * 2u];
			r0[16u * j + 2u * i + 1u] = w0[j * 2u + 1u];
			r1[16u * j + 2u * i] = w1[j * 2u];
			r1[16u * j + 2u * i + 1u] = w1[j * 2u + 1u];
		}
		mp_crypto_wipe(w0, sizeof(w0));
		mp_crypto_wipe(w1, sizeof(w1));
	}
	_share_xor(next0, r0, t0);
	__asm__ volatile("" ::: "memory");
	_share_xor(next1, r1, t1);
	mp_crypto_mask_refresh_bytes(rng, (uint8_t *)next0, (uint8_t *)next1, _BLOCK);
	mp_crypto_wipe(ctx->sh_r, 2u * _BLOCK);
	mp_crypto_wipe(ctx->sh_tmp, 2u * _BLOCK);
}

static void _words_from_bytes(_word_t *w0, _word_t *w1, const uint8_t *b0, const uint8_t *b1) {
	unsigned int i;

	for(i = 0; i < _WORDS; i++)
		w0[i] = _le64(b0 + (size_t)i * 8u);
	__asm__ volatile("" ::: "memory");
	for(i = 0; i < _WORDS; i++)
		w1[i] = _le64(b1 + (size_t)i * 8u);
}

static void _bytes_from_words(uint8_t *b0, uint8_t *b1, const _word_t *w0, const _word_t *w1) {
	unsigned int i;

	for(i = 0; i < _WORDS; i++)
		_put64(b0 + (size_t)i * 8u, w0[i]);
	__asm__ volatile("" ::: "memory");
	for(i = 0; i < _WORDS; i++)
		_put64(b1 + (size_t)i * 8u, w1[i]);
}

static mp_ret_t _step_head_m(mp_crypto_argon2_ctx_t *ctx) {
	uint8_t *b0 = (uint8_t *)ctx->sh_tmp;
	uint8_t *b1 = b0 + _BLOCK;
	_word_t *dst0 = _block_at(ctx, ctx->lane, ctx->head_i);
	_word_t *dst1 = _b1(ctx, ctx->lane, ctx->head_i);

	if(_hprime_head(ctx, ctx->head_i, b0, b1) != TRUE) {
		mp_crypto_wipe(ctx->sh_tmp, 2u * _BLOCK);
		return(FALSE);
	}
	_words_from_bytes(dst0, dst1, b0, b1);
	mp_crypto_mask_refresh_bytes(_rng(ctx), (uint8_t *)dst0, (uint8_t *)dst1, _BLOCK);
	mp_crypto_wipe(ctx->sh_tmp, 2u * _BLOCK);
	ctx->head_i++;
	if(ctx->head_i == 2) {
		ctx->head_i = 0;
		ctx->lane++;
		if(ctx->lane == ctx->param.p) {
			ctx->phase = 1;
			ctx->pass = 0;
			ctx->slice = 0;
			ctx->lane = 0;
			ctx->index = 2;
			ctx->addr_on = 0;
			_skip_empty(ctx);
		}
	}
	return(TRUE);
}

static void _step_fill_m(mp_crypto_argon2_ctx_t *ctx) {
	int indep = ctx->param.type == MP_CRYPTO_ARGON2_I
		|| (ctx->param.type == MP_CRYPTO_ARGON2_ID && ctx->pass == 0 && ctx->slice < 2);
	uint32_t lane_index = ctx->slice * ctx->segment_length + ctx->index;
	uint32_t prev_index = lane_index == 0 ? ctx->lane_length - 1u : lane_index - 1u;
	_word_t *prev0 = _block_at(ctx, ctx->lane, prev_index);
	_word_t *prev1 = _b1(ctx, ctx->lane, prev_index);
	uint64_t pseudo;
	uint32_t ref_lane, ref_index;

	if(indep) {
		if(!ctx->addr_on)
			_addr_init(ctx);
		else if((ctx->index % _WORDS) == 0)
			_next_addresses(ctx);
		pseudo = _addr(ctx)[ctx->index % _WORDS];
	}
	else
		pseudo = _open_ref64(prev0[0], prev1[0]);
	if(ctx->pass == 0 && ctx->slice == 0)
		ref_lane = ctx->lane;
	else
		ref_lane = _mod_public((uint32_t)(pseudo >> 32), ctx->param.p, ctx->lane_reciprocal);
	ref_index = _index_alpha(ctx, (uint32_t)pseudo, ref_lane);
	_fill_block_m(ctx, prev0, prev1,
		_block_at(ctx, ref_lane, ref_index), _b1(ctx, ref_lane, ref_index),
		_block_at(ctx, ctx->lane, lane_index), _b1(ctx, ctx->lane, lane_index),
		ctx->pass != 0);
	_advance(ctx);
}

static mp_ret_t _finish_m(mp_crypto_argon2_ctx_t *ctx) {
	_word_t *a0 = ctx->sh_r;
	_word_t *a1 = ctx->sh_r + _WORDS;
	uint8_t *raw0 = (uint8_t *)ctx->sh_tmp;
	uint8_t *raw1 = raw0 + _BLOCK;
	uint8_t *s0 = ctx->stage;
	uint8_t *s1 = ctx->stage + ctx->outlen;
	uint32_t lane, i;
	uint8_t *out;
	uint32_t n;

	memcpy(a0, _block_at(ctx, 0, ctx->lane_length - 1u), _BLOCK);
	memcpy(a1, _b1(ctx, 0, ctx->lane_length - 1u), _BLOCK);
	for(lane = 1; lane < ctx->param.p; lane++) {
		_word_t *b0 = _block_at(ctx, lane, ctx->lane_length - 1u);
		_word_t *b1 = _b1(ctx, lane, ctx->lane_length - 1u);

		for(i = 0; i < _WORDS; i++)
			a0[i] = mp_ct_barrier64(a0[i] ^ b0[i]);
		__asm__ volatile("" ::: "memory");
		for(i = 0; i < _WORDS; i++)
			a1[i] = mp_ct_barrier64(a1[i] ^ b1[i]);
	}
	_bytes_from_words(raw0, raw1, a0, a1);
	if(_hprime_sh(raw0, raw1, _BLOCK, s0, s1, ctx->outlen) != TRUE) {
		mp_crypto_wipe(ctx->sh_r, 2u * _BLOCK);
		mp_crypto_wipe(ctx->sh_tmp, 2u * _BLOCK);
		return(FALSE);
	}
	mp_crypto_mask_refresh_bytes(_rng(ctx), s0, s1, ctx->outlen);
	out = ctx->out;
	n = ctx->outlen;
	if(ctx->out1) {
		memcpy(out, s0, n);
		memcpy(ctx->out1, s1, n);
	}
	else {
		for(i = 0; i < n; i++)
			out[i] = (uint8_t)(s0[i] ^ s1[i]);
		mp_ct_public_mem(out, n);
	}
	_wipe_ctx(ctx);
	return(TRUE);
}

/* Difference of the shared tag and a public expected tag, opened only as one bit. */
static uint32_t _share_eq(mp_crypto_mask_rng_t *rng, const uint8_t *a0, const uint8_t *a1, const uint8_t *exp, uint32_t n) {
	uint32_t acc[2];
	uint32_t i;

	acc[0] = 0;
	acc[1] = 0;
	for(i = 0; i + 4u <= n; i += 4u) {
		uint32_t w[2];

		w[0] = (uint32_t)a0[i] | ((uint32_t)a0[i + 1u] << 8) | ((uint32_t)a0[i + 2u] << 16) | ((uint32_t)a0[i + 3u] << 24);
		w[1] = (uint32_t)a1[i] | ((uint32_t)a1[i + 1u] << 8) | ((uint32_t)a1[i + 2u] << 16) | ((uint32_t)a1[i + 3u] << 24);
		w[0] ^= (uint32_t)exp[i] | ((uint32_t)exp[i + 1u] << 8) | ((uint32_t)exp[i + 2u] << 16) | ((uint32_t)exp[i + 3u] << 24);
		mp_crypto_mask_or(rng, acc, acc, w);
	}
	if(i < n) {
		uint32_t w[2], e, b;

		w[0] = 0;
		w[1] = 0;
		e = 0;
		for(b = 0; i + b < n; b++) {
			w[0] |= (uint32_t)a0[i + b] << (8u * b);
			w[1] |= (uint32_t)a1[i + b] << (8u * b);
			e |= (uint32_t)exp[i + b] << (8u * b);
		}
		w[0] ^= e;
		mp_crypto_mask_or(rng, acc, acc, w);
	}
	return(mp_crypto_mask_is_zero(rng, acc));
}

#endif

#ifndef MP_CRYPTO_SCA
/* RFC 9106 H': BLAKE2b with a variable digest. Above 64 bytes the output is the first 32 bytes of each intermediate hash, then a final variable hash. */
static mp_ret_t _hprime(const uint8_t *in, uint32_t inlen, uint8_t *out, uint32_t outlen) {
	mp_crypto_blake2b_t st;
	uint8_t lenb[4];
	uint8_t cur[64], nxt[64];
	uint32_t left;
	uint8_t *op;

	_le32(lenb, outlen);
	if(outlen <= 64) {
		if(mp_crypto_blake2b_init(&st, outlen) != TRUE)
			return(FALSE);
		if(_b2_update(&st, lenb, 4) != TRUE || _b2_update(&st, in, inlen) != TRUE) {
			mp_crypto_wipe(lenb, sizeof(lenb));
			return(FALSE);
		}
		if(mp_crypto_blake2b_final(&st, out) != TRUE) {
			mp_crypto_wipe(lenb, sizeof(lenb));
			return(FALSE);
		}
		mp_crypto_wipe(lenb, sizeof(lenb));
		return(TRUE);
	}
	if(mp_crypto_blake2b_init(&st, 64) != TRUE)
		return(FALSE);
	if(_b2_update(&st, lenb, 4) != TRUE || _b2_update(&st, in, inlen) != TRUE) {
		mp_crypto_wipe(lenb, sizeof(lenb));
		return(FALSE);
	}
	if(mp_crypto_blake2b_final(&st, cur) != TRUE) {
		mp_crypto_wipe(lenb, sizeof(lenb));
		return(FALSE);
	}
	mp_crypto_wipe(lenb, sizeof(lenb));
	memcpy(out, cur, 32);
	op = out + 32;
	left = outlen - 32;
	while(left > 64) {
		if(mp_crypto_blake2b(cur, 64, nxt, 64) != TRUE) {
			mp_crypto_wipe(cur, sizeof(cur));
			mp_crypto_wipe(nxt, sizeof(nxt));
			return(FALSE);
		}
		memcpy(cur, nxt, 64);
		memcpy(op, cur, 32);
		op += 32;
		left -= 32;
	}
	if(mp_crypto_blake2b(cur, 64, nxt, left) != TRUE) {
		mp_crypto_wipe(cur, sizeof(cur));
		mp_crypto_wipe(nxt, sizeof(nxt));
		return(FALSE);
	}
	memcpy(op, nxt, left);
	mp_crypto_wipe(cur, sizeof(cur));
	mp_crypto_wipe(nxt, sizeof(nxt));
	return(TRUE);
}
#endif

static mp_ret_t _h0(mp_crypto_argon2_ctx_t *ctx, const void *password, uint32_t password_len,
	const void *salt, uint32_t salt_len, const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len) {
#ifdef MP_CRYPTO_SCA
	return(_h0_m(ctx, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len));
#else
	mp_crypto_blake2b_t st;
	uint8_t w[4];
	uint32_t fields[6];
	int i;

	fields[0] = ctx->param.p;
	fields[1] = ctx->outlen;
	fields[2] = ctx->param.m;
	fields[3] = ctx->param.t;
	fields[4] = ctx->param.version;
	fields[5] = (uint32_t)ctx->param.type;
	if(mp_crypto_blake2b_init(&st, 64) != TRUE)
		return(FALSE);
	for(i = 0; i < 6; i++) {
		_le32(w, fields[i]);
		if(_b2_update(&st, w, 4) != TRUE) {
			mp_crypto_wipe(w, sizeof(w));
			return(FALSE);
		}
	}
	_le32(w, password_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_update(&st, password, password_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	_le32(w, salt_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_update(&st, salt, salt_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	_le32(w, secret_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_update(&st, secret, secret_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	_le32(w, ad_len);
	if(_b2_update(&st, w, 4) != TRUE || _b2_update(&st, ad, ad_len) != TRUE) {
		mp_crypto_wipe(w, sizeof(w));
		return(FALSE);
	}
	mp_crypto_wipe(w, sizeof(w));
	if(mp_crypto_blake2b_final(&st, ctx->h0) != TRUE)
		return(FALSE);
	return(TRUE);
#endif
}

static uint64_t _fblamka(uint64_t x, uint64_t y) {
	uint64_t p = mp_ct_mul((uint32_t)x, (uint32_t)y);

	return(x + y + (p << 1));
}

static uint64_t _rotr(uint64_t x, unsigned n) {
	return((x >> n) | (x << (64u - n)));
}

static void _gb(_word_t *a, _word_t *b, _word_t *c, _word_t *d) {
	*a = _fblamka(*a, *b);
	*d = _rotr(*d ^ *a, 32);
	*c = _fblamka(*c, *d);
	*b = _rotr(*b ^ *c, 24);
	*a = _fblamka(*a, *b);
	*d = _rotr(*d ^ *a, 16);
	*c = _fblamka(*c, *d);
	*b = _rotr(*b ^ *c, 63);
}

static void _round(_word_t v[16]) {
	_gb(&v[0], &v[4], &v[8], &v[12]);
	_gb(&v[1], &v[5], &v[9], &v[13]);
	_gb(&v[2], &v[6], &v[10], &v[14]);
	_gb(&v[3], &v[7], &v[11], &v[15]);
	_gb(&v[0], &v[5], &v[10], &v[15]);
	_gb(&v[1], &v[6], &v[11], &v[12]);
	_gb(&v[2], &v[7], &v[8], &v[13]);
	_gb(&v[3], &v[4], &v[9], &v[14]);
}

static void _fill_block(_word_t *R, _word_t *tmp, const _word_t *prev, const _word_t *ref, _word_t *next, int with_xor) {
	unsigned i, j;

	for(i = 0; i < _WORDS; i++) {
		uint64_t x = ref[i];

		if(prev)
			x ^= prev[i];
		R[i] = x;
		tmp[i] = x;
	}
	if(with_xor) {
		for(i = 0; i < _WORDS; i++)
			tmp[i] ^= next[i];
	}
	for(i = 0; i < 8; i++)
		_round(R + 16u * i);
	for(i = 0; i < 8; i++) {
		uint64_t w[16];

		for(j = 0; j < 8; j++) {
			w[j * 2u] = R[16u * j + 2u * i];
			w[j * 2u + 1u] = R[16u * j + 2u * i + 1u];
		}
		_round(w);
		for(j = 0; j < 8; j++) {
			R[16u * j + 2u * i] = w[j * 2u];
			R[16u * j + 2u * i + 1u] = w[j * 2u + 1u];
		}
		mp_crypto_wipe(w, sizeof(w));
	}
	for(i = 0; i < _WORDS; i++)
		next[i] = R[i] ^ tmp[i];
}

#ifndef MP_CRYPTO_SCA
static void _bytes_to_block(_word_t *block) {
	uint8_t *raw = (uint8_t *)block;
	unsigned i;

	for(i = _WORDS; i-- > 0; ) {
		block[i] = _le64(raw + i * 8u);
	}
}

static void _block_to_bytes(uint8_t *dst, const _word_t *src) {
	unsigned i;

	for(i = 0; i < _WORDS; i++)
		_put64(dst + i * 8u, src[i]);
}
#endif

static _word_t *_R(mp_crypto_argon2_ctx_t *ctx) { return(ctx->scratch); }
static _word_t *_tmp(mp_crypto_argon2_ctx_t *ctx) { return(ctx->scratch + _WORDS); }
static _word_t *_addr(mp_crypto_argon2_ctx_t *ctx) { return(ctx->scratch + 2u * _WORDS); }
static _word_t *_inblk(mp_crypto_argon2_ctx_t *ctx) { return(ctx->scratch + 3u * _WORDS); }

static _word_t *_block_at(mp_crypto_argon2_ctx_t *ctx, uint32_t lane, uint32_t index) {
	return(ctx->matrix + ((size_t)lane * ctx->lane_length + index) * _WORDS);
}

/* Called once with the public lane count, never with an index. */
static __attribute__((noinline)) uint64_t _lane_reciprocal(uint32_t lanes) {
	if((lanes & (lanes - 1u)) == 0)
		return(0);
	return(UINT64_MAX / (uint64_t)lanes);
}

/* x mod m, m public and at least 1. No secret division. */
static uint32_t _mod_public(uint32_t x, uint32_t m, uint64_t mu) {
	uint64_t lo, hi, mid, q;
	uint32_t r, prod, ge;

	if(!mu)
		return(x & (m - 1u));
	lo = mp_ct_mul(x, (uint32_t)mu);
	hi = mp_ct_mul(x, (uint32_t)(mu >> 32));
	mid = (lo >> 32) + (uint32_t)hi;
	q = (hi >> 32) + (mid >> 32);
	prod = (uint32_t)mp_ct_mul((uint32_t)q, m);
	r = x - prod;
	ge = mp_ct_ge(r, m);
	r -= mp_ct_mask(ge) & m;
	ge = mp_ct_ge(r, m);
	r -= mp_ct_mask(ge) & m;
	return(r);
}

static uint32_t _index_alpha(const mp_crypto_argon2_ctx_t *ctx, uint32_t rand32, uint32_t ref_lane) {
	uint32_t area_same, area_other, area, rel, relative, start, same, idx0;
	uint64_t sq, prod;

	if(ctx->pass == 0) {
		if(ctx->slice == 0) {
			area_same = ctx->index - 1u;
			area_other = area_same;
		}
		else {
			area_same = ctx->slice * ctx->segment_length + ctx->index - 1u;
			idx0 = mp_ct_is_zero(ctx->index);
			area_other = ctx->slice * ctx->segment_length - idx0;
		}
	}
	else {
		area_same = ctx->lane_length - ctx->segment_length + ctx->index - 1u;
		idx0 = mp_ct_is_zero(ctx->index);
		area_other = ctx->lane_length - ctx->segment_length - idx0;
	}
	same = mp_ct_eq(ref_lane, ctx->lane);
	if(ctx->pass == 0 && ctx->slice == 0)
		same = 1;
	area = mp_ct_select(mp_ct_mask(same), area_same, area_other);
	sq = mp_ct_mul(rand32, rand32);
	rel = (uint32_t)(sq >> 32);
	prod = mp_ct_mul(area, rel);
	relative = area - 1u - (uint32_t)(prod >> 32);
	if(ctx->pass == 0)
		start = 0;
	else if(ctx->slice == 3)
		start = 0;
	else
		start = (ctx->slice + 1u) * ctx->segment_length;
	{
		uint64_t sum = (uint64_t)start + relative;
		uint32_t hi = (uint32_t)(sum >> 32);
		uint32_t lo = (uint32_t)sum;
		uint32_t ge = mp_ct_neq(hi, 0) | (mp_ct_eq(hi, 0) & mp_ct_ge(lo, ctx->lane_length));

		return(lo - (mp_ct_mask(ge) & ctx->lane_length));
	}
}

static void _next_addresses(mp_crypto_argon2_ctx_t *ctx) {
	_word_t *in = _inblk(ctx);

	in[6]++;
	_fill_block(_R(ctx), _tmp(ctx), NULL, in, _addr(ctx), 0);
	_fill_block(_R(ctx), _tmp(ctx), NULL, _addr(ctx), _addr(ctx), 0);
}

static void _addr_init(mp_crypto_argon2_ctx_t *ctx) {
	_word_t *in = _inblk(ctx);

	memset(in, 0, _BLOCK);
	in[0] = ctx->pass;
	in[1] = ctx->lane;
	in[2] = ctx->slice;
	in[3] = ctx->m_prime;
	in[4] = ctx->param.t;
	in[5] = (uint64_t)ctx->param.type;
	in[6] = 0;
	_next_addresses(ctx);
	ctx->addr_on = 1;
}

static void _skip_empty(mp_crypto_argon2_ctx_t *ctx) {
	while(ctx->pass < ctx->param.t && ctx->index >= ctx->segment_length) {
		ctx->lane++;
		ctx->addr_on = 0;
		ctx->index = 0;
		if(ctx->lane >= ctx->param.p) {
			ctx->lane = 0;
			ctx->slice++;
			if(ctx->slice >= 4) {
				ctx->slice = 0;
				ctx->pass++;
			}
		}
		if(ctx->pass == 0 && ctx->slice == 0)
			ctx->index = 2;
	}
}

static void _advance(mp_crypto_argon2_ctx_t *ctx) {
	ctx->index++;
	if(ctx->index >= ctx->segment_length) {
		ctx->index = 0;
		ctx->lane++;
		ctx->addr_on = 0;
		if(ctx->lane >= ctx->param.p) {
			ctx->lane = 0;
			ctx->slice++;
			if(ctx->slice >= 4) {
				ctx->slice = 0;
				ctx->pass++;
			}
		}
		if(ctx->pass == 0 && ctx->slice == 0)
			ctx->index = 2;
	}
	_skip_empty(ctx);
}

static void _wipe_ctx(mp_crypto_argon2_ctx_t *ctx) {
	void *ws;
	size_t n;

	if(!ctx)
		return;
	ws = ctx->workspace;
	n = ctx->workspace_len;
	if(ws && n)
		mp_crypto_wipe(ws, n);
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

static mp_ret_t _step_head(mp_crypto_argon2_ctx_t *ctx) {
#ifdef MP_CRYPTO_SCA
	return(_step_head_m(ctx));
#else
	uint8_t seed[72];
	_word_t *blk;

	memcpy(seed, ctx->h0, 64);
	_le32(seed + 64, ctx->head_i);
	_le32(seed + 68, ctx->lane);
	blk = _block_at(ctx, ctx->lane, ctx->head_i);
	if(_hprime(seed, 72, (uint8_t *)blk, _BLOCK) != TRUE) {
		mp_crypto_wipe(seed, sizeof(seed));
		return(FALSE);
	}
	_bytes_to_block(blk);
	mp_crypto_wipe(seed, sizeof(seed));
	ctx->head_i++;
	if(ctx->head_i == 2) {
		ctx->head_i = 0;
		ctx->lane++;
		if(ctx->lane == ctx->param.p) {
			ctx->phase = 1;
			ctx->pass = 0;
			ctx->slice = 0;
			ctx->lane = 0;
			ctx->index = 2;
			ctx->addr_on = 0;
			_skip_empty(ctx);
		}
	}
	return(TRUE);
#endif
}

static void _step_fill(mp_crypto_argon2_ctx_t *ctx) {
#ifdef MP_CRYPTO_SCA
	_step_fill_m(ctx);
#else
	int indep = ctx->param.type == MP_CRYPTO_ARGON2_I
		|| (ctx->param.type == MP_CRYPTO_ARGON2_ID && ctx->pass == 0 && ctx->slice < 2);
	uint32_t lane_index = ctx->slice * ctx->segment_length + ctx->index;
	uint32_t prev_index = lane_index == 0 ? ctx->lane_length - 1u : lane_index - 1u;
	_word_t *prev = _block_at(ctx, ctx->lane, prev_index);
	uint64_t pseudo;
	uint32_t ref_lane, ref_index;

	if(indep) {
		if(!ctx->addr_on)
			_addr_init(ctx);
		else if((ctx->index % _WORDS) == 0)
			_next_addresses(ctx);
		pseudo = _addr(ctx)[ctx->index % _WORDS];
	}
	else {
		/* RFC 9106 §3.4. The previous block selects the reference.
		 * The address depends on the secret. Do not call mp_ct_public.
		 * cttaint covers Argon2i only; this branch is Argon2d and the
		 * data-dependent half of Argon2id. */
		pseudo = prev[0];
	}
	if(ctx->pass == 0 && ctx->slice == 0)
		ref_lane = ctx->lane;
	else
		ref_lane = _mod_public((uint32_t)(pseudo >> 32), ctx->param.p, ctx->lane_reciprocal);
	ref_index = _index_alpha(ctx, (uint32_t)pseudo, ref_lane);
	_fill_block(_R(ctx), _tmp(ctx), prev, _block_at(ctx, ref_lane, ref_index),
		_block_at(ctx, ctx->lane, lane_index), ctx->pass != 0);
	_advance(ctx);
#endif
}

static mp_ret_t _finish(mp_crypto_argon2_ctx_t *ctx) {
#ifdef MP_CRYPTO_SCA
	return(_finish_m(ctx));
#else
	_word_t *acc = _R(ctx);
	uint8_t *raw = (uint8_t *)_tmp(ctx);
	uint32_t lane, i;
	uint8_t *out;
	uint32_t n;

	memcpy(acc, _block_at(ctx, 0, ctx->lane_length - 1u), _BLOCK);
	for(lane = 1; lane < ctx->param.p; lane++) {
		_word_t *b = _block_at(ctx, lane, ctx->lane_length - 1u);

		for(i = 0; i < _WORDS; i++)
			acc[i] ^= b[i];
	}
	_block_to_bytes(raw, acc);
	if(_hprime(raw, _BLOCK, ctx->stage, ctx->outlen) != TRUE)
		return(FALSE);
	out = ctx->out;
	n = ctx->outlen;
	memcpy(out, ctx->stage, n);
	_wipe_ctx(ctx);
	return(TRUE);
#endif
}

static int _inputs_ok(mp_crypto_argon2_ctx_t *ctx, const mp_crypto_argon2_param_t *param,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
	void *workspace, size_t workspace_len, uint8_t *out, uint32_t outlen) {
	size_t need;
	uint32_t m_prime, lane, seg;

	if(!ctx || ctx->live || !_ptr_ok(out, outlen) || !_param_rfc(param) || outlen < MP_CRYPTO_ARGON2_TAG_MIN)
		return(0);
	if(salt_len < MP_CRYPTO_ARGON2_SALT_MIN || !_ptr_ok(salt, salt_len))
		return(0);
	if(!_ptr_ok(password, password_len) || !_ptr_ok(secret, secret_len) || !_ptr_ok(ad, ad_len))
		return(0);
	if(!_round_m(param, &m_prime, &lane, &seg))
		return(0);
	if(!_layout_bytes(m_prime, outlen, &need) || !workspace || workspace_len < need)
		return(0);
	if((uintptr_t)workspace > UINTPTR_MAX - 7u)
		return(0);
	if(_overlap(workspace, workspace_len, ctx, sizeof(*ctx))
		|| _overlap(workspace, workspace_len, param, sizeof(*param))
		|| _overlap(workspace, workspace_len, password, password_len)
		|| _overlap(workspace, workspace_len, salt, salt_len)
		|| _overlap(workspace, workspace_len, secret, secret_len)
		|| _overlap(workspace, workspace_len, ad, ad_len)
		|| _overlap(workspace, workspace_len, out, outlen)
		|| _overlap(ctx, sizeof(*ctx), param, sizeof(*param))
		|| _overlap(ctx, sizeof(*ctx), password, password_len)
		|| _overlap(ctx, sizeof(*ctx), salt, salt_len)
		|| _overlap(ctx, sizeof(*ctx), secret, secret_len)
		|| _overlap(ctx, sizeof(*ctx), ad, ad_len)
		|| _overlap(ctx, sizeof(*ctx), out, outlen)
		|| _overlap(out, outlen, param, sizeof(*param))
		|| _overlap(out, outlen, password, password_len)
		|| _overlap(out, outlen, salt, salt_len)
		|| _overlap(out, outlen, secret, secret_len)
		|| _overlap(out, outlen, ad, ad_len))
		return(0);
	return(1);
}

static int _out_pair(const uint8_t *out, const uint8_t *out1, uint32_t outlen,
	const void *workspace, size_t workspace_len, const void *ctx, size_t ctx_n,
	const void *param, const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len) {
	if(!out1)
		return(1);
	if(!_ptr_ok(out1, outlen))
		return(0);
	if(_overlap(out1, outlen, out, outlen)
		|| _overlap(out1, outlen, workspace, workspace_len)
		|| _overlap(out1, outlen, ctx, ctx_n)
		|| _overlap(out1, outlen, param, sizeof(mp_crypto_argon2_param_t))
		|| _overlap(out1, outlen, password, password_len)
		|| _overlap(out1, outlen, salt, salt_len)
		|| _overlap(out1, outlen, secret, secret_len)
		|| _overlap(out1, outlen, ad, ad_len))
		return(0);
	return(1);
}

static mp_ret_t _begin(mp_crypto_argon2_ctx_t *ctx, const mp_crypto_argon2_param_t *param,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
	void *workspace, size_t workspace_len, uint8_t *out, uint8_t *out1, uint32_t outlen) {
	uint8_t *aligned;
	uint32_t m_prime, lane, seg;
	uint64_t total;

	if(!_inputs_ok(ctx, param, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len,
		workspace, workspace_len, out, outlen))
		return(FALSE);
	if(!_out_pair(out, out1, outlen, workspace, workspace_len, ctx, sizeof(*ctx), param,
		password, password_len, salt, salt_len, secret, secret_len, ad, ad_len))
		return(FALSE);
	_round_m(param, &m_prime, &lane, &seg);
	total = mp_ct_mul(param->t, m_prime);
	if(total > UINT32_MAX)
		return(FALSE);
	aligned = (uint8_t *)(((uintptr_t)workspace + 7u) & ~(uintptr_t)7u);
	memset(ctx, 0, sizeof(*ctx));
	ctx->param = *param;
	ctx->m_prime = m_prime;
	ctx->lane_length = lane;
	ctx->segment_length = seg;
	ctx->lane_reciprocal = _lane_reciprocal(param->p);
	ctx->outlen = outlen;
	ctx->blocks_expect = total;
	ctx->blocks_total = (uint32_t)total;
	ctx->workspace = workspace;
	ctx->workspace_len = workspace_len;
	ctx->matrix = (_word_t *)aligned;
#ifdef MP_CRYPTO_SCA
	ctx->matrix1 = ctx->matrix + (size_t)m_prime * _WORDS;
	ctx->sh_r = ctx->matrix1 + (size_t)m_prime * _WORDS;
	ctx->sh_tmp = ctx->sh_r + 2u * _WORDS;
	ctx->scratch = ctx->sh_tmp + 2u * _WORDS;
	ctx->out1 = out1;
#else
	ctx->scratch = ctx->matrix + (size_t)m_prime * _WORDS;
	(void)out1;
#endif
	ctx->stage = (uint8_t *)(ctx->scratch + 4u * _WORDS);
	ctx->out = out;
	ctx->live = 1;
	if(_h0(ctx, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len) != TRUE) {
		_wipe_ctx(ctx);
		return(FALSE);
	}
	return(TRUE);
}

mp_ret_t mp_crypto_argon2_begin(mp_crypto_argon2_ctx_t *ctx, const mp_crypto_argon2_param_t *param,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
	void *workspace, size_t workspace_len, uint8_t *out, uint32_t outlen) {
	return(_begin(ctx, param, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len,
		workspace, workspace_len, out, NULL, outlen));
}

mp_ret_t mp_crypto_argon2_pump(mp_crypto_argon2_ctx_t *ctx, uint32_t max_blocks, mp_bool_t *done) {
	uint32_t budget;
	int unlimited;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	int started = 0;
#endif

	if(!ctx || !ctx->live || !done)
		return(FALSE);
	if(_overlap(done, sizeof(*done), ctx, sizeof(*ctx))
		|| _overlap(done, sizeof(*done), ctx->workspace, ctx->workspace_len)
		|| _overlap(done, sizeof(*done), ctx->out, ctx->outlen)
#ifdef MP_CRYPTO_SCA
		|| (ctx->out1 && _overlap(done, sizeof(*done), ctx->out1, ctx->outlen))
#endif
		)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE) {
		if(ctx->out && ctx->outlen)
			mp_crypto_wipe(ctx->out, ctx->outlen);
		if(ctx->out1 && ctx->outlen)
			mp_crypto_wipe(ctx->out1, ctx->outlen);
		_wipe_ctx(ctx);
		return(FALSE);
	}
	ctx->mask = &rng;
	started = 1;
#endif
	*done = NO;
	unlimited = max_blocks == 0;
	budget = max_blocks;
	while((unlimited || budget) && ctx->pass < ctx->param.t) {
		if(ctx->phase == 0) {
			if(_step_head(ctx) != TRUE) {
#ifdef MP_CRYPTO_SCA
				if(ctx->out && ctx->outlen)
					mp_crypto_wipe(ctx->out, ctx->outlen);
				if(ctx->out1 && ctx->outlen)
					mp_crypto_wipe(ctx->out1, ctx->outlen);
				ctx->mask = NULL;
				mp_crypto_mask_stop(&rng);
				started = 0;
#endif
				_wipe_ctx(ctx);
				return(FALSE);
			}
		}
		else
			_step_fill(ctx);
		if(ctx->blocks_done < UINT32_MAX)
			ctx->blocks_done++;
		if(!unlimited)
			budget--;
		if(ctx->phase == 1 && ctx->pass >= ctx->param.t)
			break;
	}
	if(ctx->pass >= ctx->param.t && ctx->phase == 1) {
		uint32_t seen = ctx->blocks_done;

		if(_fault() == _FAULT_BLOCKS)
			seen = 0;
		if(ctx->blocks_report)
			*ctx->blocks_report = seen;
		if((uint64_t)seen != ctx->blocks_expect) {
#ifdef MP_CRYPTO_SCA
			ctx->mask = NULL;
			mp_crypto_mask_stop(&rng);
#endif
			_wipe_ctx(ctx);
			return(FALSE);
		}
		if(_finish(ctx) != TRUE) {
#ifdef MP_CRYPTO_SCA
			if(started) {
				mp_crypto_mask_stop(&rng);
				started = 0;
			}
#endif
			_wipe_ctx(ctx);
			return(FALSE);
		}
#ifdef MP_CRYPTO_SCA
		/* _finish wiped the context. The generator is still ours. */
		mp_crypto_mask_stop(&rng);
		started = 0;
#endif
		*done = YES;
		return(TRUE);
	}
#ifdef MP_CRYPTO_SCA
	ctx->mask = NULL;
	if(started)
		mp_crypto_mask_stop(&rng);
#endif
	*done = NO;
	return(TRUE);
}

void mp_crypto_argon2_cancel(mp_crypto_argon2_ctx_t *ctx) {
	if(!ctx || !ctx->live)
		return;
	_wipe_ctx(ctx);
}

static mp_ret_t _run(mp_crypto_argon2_ctx_t *ctx, mp_crypto_argon2_yield_t yield, void *user) {
	mp_bool_t done = NO;

	if(!yield)
		return(mp_crypto_argon2_pump(ctx, 0, &done));
	for(;;) {
		if(mp_crypto_argon2_pump(ctx, 1, &done) != TRUE)
			return(FALSE);
		if(done == YES)
			return(TRUE);
		if(yield(user, ctx->blocks_done, ctx->blocks_total) != TRUE) {
			mp_crypto_argon2_cancel(ctx);
			return(FALSE);
		}
	}
}

mp_ret_t mp_crypto_argon2(const mp_crypto_argon2_param_t *param,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
	void *workspace, size_t workspace_len, uint8_t *out, uint32_t outlen,
	mp_crypto_argon2_yield_t yield, void *user) {
	mp_crypto_argon2_ctx_t ctx = {0};

	if(mp_crypto_argon2_begin(&ctx, param, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len,
		workspace, workspace_len, out, outlen) != TRUE)
		return(FALSE);
	return(_run(&ctx, yield, user));
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_argon2_begin_shares(mp_crypto_argon2_ctx_t *ctx, const mp_crypto_argon2_param_t *param,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
	void *workspace, size_t workspace_len, uint8_t *out0, uint8_t *out1, uint32_t outlen) {
	if(!out0 || !out1)
		return(FALSE);
	return(_begin(ctx, param, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len,
		workspace, workspace_len, out0, out1, outlen));
}

mp_ret_t mp_crypto_argon2_shares(const mp_crypto_argon2_param_t *param,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const void *secret, uint32_t secret_len, const void *ad, uint32_t ad_len,
	void *workspace, size_t workspace_len, uint8_t *out0, uint8_t *out1, uint32_t outlen,
	mp_crypto_argon2_yield_t yield, void *user) {
	mp_crypto_argon2_ctx_t ctx = {0};

	if(mp_crypto_argon2_begin_shares(&ctx, param, password, password_len, salt, salt_len, secret, secret_len, ad, ad_len,
		workspace, workspace_len, out0, out1, outlen) != TRUE)
		return(FALSE);
	return(_run(&ctx, yield, user));
}
#endif

static const char *_type_name(int type) {
	if(type == MP_CRYPTO_ARGON2_D)
		return("argon2d");
	if(type == MP_CRYPTO_ARGON2_I)
		return("argon2i");
	if(type == MP_CRYPTO_ARGON2_ID)
		return("argon2id");
	return(NULL);
}

static __attribute__((noinline)) size_t _digits(uint32_t v) {
	size_t n = 1;

	while(v >= 10u) {
		v /= 10u;
		n++;
	}
	return(n);
}

static __attribute__((noinline)) void _write_u32(char *p, uint32_t v, size_t n) {
	while(n--) {
		p[n] = (char)('0' + (v % 10u));
		v /= 10u;
	}
}

static int _b64_val(int c) {
	if(c >= 'A' && c <= 'Z')
		return(c - 'A');
	if(c >= 'a' && c <= 'z')
		return(c - 'a' + 26);
	if(c >= '0' && c <= '9')
		return(c - '0' + 52);
	if(c == '+')
		return(62);
	if(c == '/')
		return(63);
	return(-1);
}

static __attribute__((noinline)) int _b64_len(uint32_t n, size_t *len) {
	size_t full;
	uint32_t groups = n / 3u;
	unsigned int tail = (unsigned int)(n % 3u);

	return((size_t)groups == groups && _size_mul((size_t)groups, 4, &full)
		&& _size_add(full, tail ? tail + 1u : 0u, len));
}

static void _b64_encode(char *out, const uint8_t *in, uint32_t n) {
	static const char tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	uint32_t i = 0;

	while(n - i >= 3) {
		uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8) | in[i + 2];

		*out++ = tab[(v >> 18) & 63];
		*out++ = tab[(v >> 12) & 63];
		*out++ = tab[(v >> 6) & 63];
		*out++ = tab[v & 63];
		i += 3;
	}
	if(n - i == 1) {
		uint32_t v = (uint32_t)in[i] << 16;

		*out++ = tab[(v >> 18) & 63];
		*out++ = tab[(v >> 12) & 63];
	}
	else if(n - i == 2) {
		uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8);

		*out++ = tab[(v >> 18) & 63];
		*out++ = tab[(v >> 12) & 63];
		*out++ = tab[(v >> 6) & 63];
	}
}

static int _b64_decode(uint8_t *out, const char *in, size_t n, size_t *wrote) {
	size_t i = 0, o = 0;

	if((n & 3u) == 1)
		return(0);
	while(n - i >= 4) {
		int a = _b64_val((unsigned char)in[i]);
		int b = _b64_val((unsigned char)in[i + 1]);
		int c = _b64_val((unsigned char)in[i + 2]);
		int d = _b64_val((unsigned char)in[i + 3]);
		uint32_t v;

		if(a < 0 || b < 0 || c < 0 || d < 0)
			return(0);
		v = ((uint32_t)a << 18) | ((uint32_t)b << 12) | ((uint32_t)c << 6) | (uint32_t)d;
		out[o++] = (uint8_t)(v >> 16);
		out[o++] = (uint8_t)(v >> 8);
		out[o++] = (uint8_t)v;
		i += 4;
	}
	if(i < n) {
		int a = _b64_val((unsigned char)in[i]);
		int b = _b64_val((unsigned char)in[i + 1]);

		if(a < 0 || b < 0)
			return(0);
		if(n - i == 2) {
			if(b & 0x0f)
				return(0);
			out[o++] = (uint8_t)((a << 2) | (b >> 4));
		}
		else if(n - i == 3) {
			int c = _b64_val((unsigned char)in[i + 2]);

			if(c < 0 || (c & 0x03))
				return(0);
			out[o++] = (uint8_t)((a << 2) | (b >> 4));
			out[o++] = (uint8_t)(((b & 0x0f) << 4) | (c >> 2));
		}
		else
			return(0);
	}
	*wrote = o;
	return(1);
}

static int _parse_u32(const char **pp, const char *end, uint32_t *out) {
	const char *p = *pp;
	uint32_t v = 0;
	int any = 0;

	if(p >= end || *p < '0' || *p > '9')
		return(0);
	if(*p == '0' && p + 1 < end && p[1] >= '0' && p[1] <= '9')
		return(0);
	while(p < end && *p >= '0' && *p <= '9') {
		uint32_t d = (uint32_t)(*p - '0');

		if(v > UINT32_MAX / 10u || (v == UINT32_MAX / 10u && d > UINT32_MAX % 10u))
			return(0);
		v = v * 10u + d;
		p++;
		any = 1;
	}
	if(!any)
		return(0);
	*out = v;
	*pp = p;
	return(1);
}

size_t mp_crypto_argon2_phc_encode(const mp_crypto_argon2_param_t *param,
	const void *salt, uint32_t salt_len, const uint8_t *tag, uint32_t tag_len,
	char *out, size_t out_cap) {
	const char *name;
	size_t nlen, sl, tl, need, with_nul;
	char *p;

	if(!_param_rfc(param) || salt_len < MP_CRYPTO_ARGON2_SALT_MIN || tag_len < MP_CRYPTO_ARGON2_TAG_MIN
		|| !_ptr_ok(salt, salt_len) || !_ptr_ok(tag, tag_len) || !out)
		return(0);
	name = _type_name(param->type);
	if(!name)
		return(0);
	nlen = strlen(name);
	if(!_b64_len(salt_len, &sl) || !_b64_len(tag_len, &tl))
		return(0);
	need = 1 + nlen + 1 + 4 + 1 + 2 + _digits(param->m) + 3 + _digits(param->t) + 3 + _digits(param->p) + 2;
	if(!_size_add(need, sl, &need) || !_size_add(need, tl, &need) || !_size_add(need, 1, &with_nul)
		|| out_cap < with_nul
		|| _overlap(out, with_nul, param, sizeof(*param))
		|| _overlap(out, with_nul, salt, salt_len)
		|| _overlap(out, with_nul, tag, tag_len))
		return(0);
	p = out;
	*p++ = '$';
	memcpy(p, name, nlen);
	p += nlen;
	memcpy(p, "$v=19$m=", 8);
	p += 8;
	_write_u32(p, param->m, _digits(param->m));
	p += _digits(param->m);
	memcpy(p, ",t=", 3);
	p += 3;
	_write_u32(p, param->t, _digits(param->t));
	p += _digits(param->t);
	memcpy(p, ",p=", 3);
	p += 3;
	_write_u32(p, param->p, _digits(param->p));
	p += _digits(param->p);
	*p++ = '$';
	_b64_encode(p, salt, salt_len);
	p += sl;
	*p++ = '$';
	_b64_encode(p, tag, tag_len);
	p += tl;
	*p = 0;
	return(need);
}

mp_ret_t mp_crypto_argon2_phc_verify(const mp_crypto_argon2_policy_t *policy,
	const void *password, uint32_t password_len, const char *phc, size_t phc_len,
	void *workspace, size_t workspace_len, 	mp_crypto_argon2_yield_t yield, void *user) {
	const char *p, *end, *salt_b64, *tag_b64;
	size_t salt_b64_n, tag_b64_n, salt_n, tag_n, az, align_ignored;
	mp_crypto_argon2_param_t par;
	uint8_t *salt, *expect, *stage;
	size_t got;
	size_t max_salt_b64, max_tag_b64, max_text;
	uintptr_t start, finish;
	mp_ret_t ok;

	if(!policy || !_ptr_ok(password, password_len) || !workspace || phc_len == 0
		|| phc_len > (size_t)PTRDIFF_MAX || !_span(phc, phc_len, &start, &finish))
		return(FALSE);
	/* Fixed fields and three uint32 decimals use at most 57 bytes. */
	if(_b64_len(policy->salt_max, &max_salt_b64) && _b64_len(policy->tag_max, &max_tag_b64)
		&& _size_add(max_salt_b64, max_tag_b64, &max_text)
		&& _size_add(max_text, 57, &max_text) && phc_len > max_text)
		return(FALSE);
	p = phc;
	end = phc + phc_len;
	memset(&par, 0, sizeof(par));
	par.version = MP_CRYPTO_ARGON2_VERSION;
	if(phc_len >= 10 && memcmp(p, "$argon2id$", 10) == 0) {
		par.type = MP_CRYPTO_ARGON2_ID;
		p += 10;
	}
	else if(phc_len >= 9 && memcmp(p, "$argon2i$", 9) == 0) {
		par.type = MP_CRYPTO_ARGON2_I;
		p += 9;
	}
	else if(phc_len >= 9 && memcmp(p, "$argon2d$", 9) == 0) {
		par.type = MP_CRYPTO_ARGON2_D;
		p += 9;
	}
	else
		return(FALSE);
	if((size_t)(end - p) < 5 || memcmp(p, "v=19$", 5) != 0)
		return(FALSE);
	p += 5;
	if((size_t)(end - p) < 2 || p[0] != 'm' || p[1] != '=')
		return(FALSE);
	p += 2;
	if(!_parse_u32(&p, end, &par.m) || p >= end || *p != ',')
		return(FALSE);
	p++;
	if((size_t)(end - p) < 2 || p[0] != 't' || p[1] != '=')
		return(FALSE);
	p += 2;
	if(!_parse_u32(&p, end, &par.t) || p >= end || *p != ',')
		return(FALSE);
	p++;
	if((size_t)(end - p) < 2 || p[0] != 'p' || p[1] != '=')
		return(FALSE);
	p += 2;
	if(!_parse_u32(&p, end, &par.p) || p >= end || *p != '$')
		return(FALSE);
	p++;
	salt_b64 = p;
	while(p < end && *p != '$')
		p++;
	if(p >= end || *p != '$')
		return(FALSE);
	salt_b64_n = (size_t)(p - salt_b64);
	p++;
	tag_b64 = p;
	while(p < end && *p != '$')
		p++;
	if(p != end)
		return(FALSE);
	tag_b64_n = (size_t)(p - tag_b64);
	{
		size_t sn = 0, tn = 0;
		size_t i;

		if((salt_b64_n & 3u) == 1 || (tag_b64_n & 3u) == 1)
			return(FALSE);
		sn = (salt_b64_n / 4u) * 3u + ((salt_b64_n & 3u) ? (salt_b64_n & 3u) - 1u : 0u);
		tn = (tag_b64_n / 4u) * 3u + ((tag_b64_n & 3u) ? (tag_b64_n & 3u) - 1u : 0u);
		if(sn > UINT32_MAX || tn > UINT32_MAX || !_under_policy(policy, &par, (uint32_t)sn, (uint32_t)tn))
			return(FALSE);
		for(i = 0; i < salt_b64_n; i++) {
			if(_b64_val((unsigned char)salt_b64[i]) < 0)
				return(FALSE);
		}
		for(i = 0; i < tag_b64_n; i++) {
			if(_b64_val((unsigned char)tag_b64[i]) < 0)
				return(FALSE);
		}
		/* Canonical unpadded base64: the unused low bits of a short group are zero. Checked before any write. */
		if((salt_b64_n & 3u) == 2 && (_b64_val((unsigned char)salt_b64[salt_b64_n - 1]) & 0x0f))
			return(FALSE);
		if((salt_b64_n & 3u) == 3 && (_b64_val((unsigned char)salt_b64[salt_b64_n - 1]) & 0x03))
			return(FALSE);
		if((tag_b64_n & 3u) == 2 && (_b64_val((unsigned char)tag_b64[tag_b64_n - 1]) & 0x0f))
			return(FALSE);
		if((tag_b64_n & 3u) == 3 && (_b64_val((unsigned char)tag_b64[tag_b64_n - 1]) & 0x03))
			return(FALSE);
		salt_n = sn;
		tag_n = tn;
	}
	if(mp_crypto_argon2_workspace(&par, (uint32_t)tag_n, &az, &align_ignored) != TRUE)
		return(FALSE);
	if(az > SIZE_MAX - salt_n || az + salt_n > SIZE_MAX - tag_n || az + salt_n + tag_n > SIZE_MAX - tag_n)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(az + salt_n + tag_n + tag_n > SIZE_MAX - tag_n)
		return(FALSE);
	if(workspace_len < az + salt_n + tag_n + tag_n + tag_n)
		return(FALSE);
#else
	if(workspace_len < az + salt_n + tag_n + tag_n)
		return(FALSE);
#endif
	if(_overlap(workspace, workspace_len, policy, sizeof(*policy))
		|| _overlap(workspace, workspace_len, password, password_len)
		|| _overlap(workspace, workspace_len, phc, phc_len)
		|| _overlap(workspace, workspace_len, &par, sizeof(par)))
		return(FALSE);
	salt = (uint8_t *)workspace + az;
	expect = salt + salt_n;
	stage = expect + tag_n;
	if(!_b64_decode(salt, salt_b64, salt_b64_n, &got) || got != salt_n) {
		mp_crypto_wipe(workspace, workspace_len);
		return(FALSE);
	}
	if(!_b64_decode(expect, tag_b64, tag_b64_n, &got) || got != tag_n) {
		mp_crypto_wipe(workspace, workspace_len);
		return(FALSE);
	}
	{
		mp_crypto_argon2_ctx_t actx = {0};
		uint32_t seen = 0, t1 = 0, t2 = 0, count_ok, decision;
		uint32_t m_prime, lane, seg;

		_round_m(&par, &m_prime, &lane, &seg);
#ifdef MP_CRYPTO_SCA
		ok = _begin(&actx, &par, password, password_len, salt, (uint32_t)salt_n, NULL, 0, NULL, 0,
			workspace, az, stage, stage + tag_n, (uint32_t)tag_n);
#else
		ok = _begin(&actx, &par, password, password_len, salt, (uint32_t)salt_n, NULL, 0, NULL, 0,
			workspace, az, stage, NULL, (uint32_t)tag_n);
#endif
		if(ok == TRUE) {
			actx.blocks_report = &seen;
			ok = _run(&actx, yield, user);
		}
		if(ok == TRUE) {
#ifdef MP_CRYPTO_SCA
			mp_crypto_mask_rng_t rng;

			if(mp_crypto_mask_start(&rng) != TRUE) {
				mp_crypto_wipe(workspace, workspace_len);
				return(FALSE);
			}
			t1 = _token_eq(_share_eq(&rng, stage, stage + tag_n, expect, (uint32_t)tag_n));
			if(_fault() == _FAULT_CMP)
				t1 = _ACCEPT;
			mp_crypto_mask_refresh_bytes(&rng, stage, stage + tag_n, tag_n);
			t2 = _token_eq(_share_eq(&rng, stage, stage + tag_n, expect, (uint32_t)tag_n));
			mp_crypto_mask_stop(&rng);
#else
			t1 = _token_eq(mp_ct_is_zero(mp_ct_memneq(stage, expect, tag_n)));
			if(_fault() == _FAULT_CMP)
				t1 = _ACCEPT;
			t2 = _token_eq(mp_ct_is_zero(mp_ct_memneq(stage, expect, tag_n)));
#endif
		}
		count_ok = (ok == TRUE && (uint64_t)seen == mp_ct_mul(par.t, m_prime)) ? 1u : 0u;
		decision = _decide(t1, t2, count_ok);
		mp_crypto_wipe(workspace, workspace_len);
		return(decision == _ACCEPT ? TRUE : FALSE);
	}
}

#if defined(SUPPORT_COMMON_CRYPTO_MAC_HMAC)

static const char _pin_k[] = "miniPhi.argon2.pin.k.v1";
static const char _pin_v[] = "miniPhi.argon2.pin.v.v1";
static const char _pw_k[] = "miniPhi.argon2.password.k.v1";
static const char _pw_v[] = "miniPhi.argon2.password.v.v1";

static void _hmac_u32(mp_crypto_hmac_t *hmac, uint32_t v) {
	uint8_t b[4];

	_le32(b, v);
	mp_crypto_hmac_update(hmac, b, 4);
	mp_crypto_wipe(b, sizeof(b));
}

static void _hmac_chunk(mp_crypto_hmac_t *hmac, const void *data, uint32_t len) {
	const uint8_t *p = data;

	while(len) {
		unsigned int n = len > 1024u ? 1024u : (unsigned int)len;

		mp_crypto_hmac_update(hmac, p, n);
		p += n;
		len -= n;
	}
}

static mp_ret_t _device(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
	const void *secret_in, uint32_t secret_len, const void *salt, uint32_t salt_len,
	const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
	uint8_t tag[32], mp_crypto_argon2_yield_t yield, void *user,
	const char *dom_k, const char *dom_v, uint32_t len_min, uint32_t len_max) {
	mp_crypto_hmac_t hmac;
	mp_crypto_argon2_ctx_t ctx = {0};
	uint8_t pepper[32], raw[32], ver[32];
	unsigned int n, klen, vlen;
	mp_ret_t ok;
	size_t need, align;
	uint32_t seen = 0;
	uint64_t expect = 0;

	if(!param || !policy || !fuse || !tag || !dom_k || !dom_v || param->type != MP_CRYPTO_ARGON2_ID)
		return(FALSE);
	if(!_ptr_ok(secret_in, secret_len) || secret_len < len_min || secret_len > len_max)
		return(FALSE);
	if(!_under_policy(policy, param, salt_len, 32) || !_ptr_ok(salt, salt_len))
		return(FALSE);
	if(mp_crypto_argon2_workspace(param, 32, &need, &align) != TRUE || !workspace || workspace_len < need)
		return(FALSE);
	klen = (unsigned int)strlen(dom_k);
	vlen = (unsigned int)strlen(dom_v);
	if(_overlap(tag, 32, workspace, workspace_len)
		|| _overlap(tag, 32, secret_in, secret_len) || _overlap(tag, 32, salt, salt_len)
		|| _overlap(tag, 32, param, sizeof(*param))
		|| _overlap(tag, 32, policy, sizeof(*policy))
		|| _overlap(workspace, workspace_len, policy, sizeof(*policy))
		|| _overlap(workspace, workspace_len, param, sizeof(*param))
		|| _overlap(workspace, workspace_len, secret_in, secret_len)
		|| _overlap(workspace, workspace_len, salt, salt_len)
#ifdef SUPPORT_COMMON_CRYPTO_FUSE
		|| _overlap(workspace, workspace_len, fuse, sizeof(*fuse))
		|| _overlap(tag, 32, fuse, sizeof(*fuse))
#endif
		|| _overlap(pepper, sizeof(pepper), workspace, workspace_len)
		|| _overlap(raw, sizeof(raw), workspace, workspace_len)
		|| _overlap(&hmac, sizeof(hmac), workspace, workspace_len))
		return(FALSE);
	if(mp_crypto_hmac_init_fuse(&hmac, "SHA256", fuse) != TRUE) {
		mp_crypto_wipe(&hmac, sizeof(hmac));
		return(FALSE);
	}
	_hmac_u32(&hmac, klen);
	mp_crypto_hmac_update(&hmac, dom_k, klen);
	_hmac_u32(&hmac, secret_len);
	_hmac_chunk(&hmac, secret_in, secret_len);
	_hmac_u32(&hmac, salt_len);
	_hmac_chunk(&hmac, salt, salt_len);
	n = mp_crypto_hmac_final(&hmac, pepper);
	mp_crypto_wipe(&hmac, sizeof(hmac));
	if(n != 32) {
		mp_crypto_wipe(pepper, sizeof(pepper));
		return(FALSE);
	}
	/*
	 * The raw tag is recombined into raw[] only so this second fuse HMAC
	 * can take it. The record is bound to the fuse key and is useless
	 * offline. H0 and the matrix are not opened.
	 */
	ok = mp_crypto_argon2_begin(&ctx, param, secret_in, secret_len, salt, salt_len, pepper, 32, NULL, 0,
		workspace, workspace_len, raw, 32);
	mp_crypto_wipe(pepper, sizeof(pepper));
	if(ok == TRUE) {
		expect = ctx.blocks_expect;
		ctx.blocks_report = &seen;
		ok = _run(&ctx, yield, user);
	}
	if(ok != TRUE || (uint64_t)seen != expect) {
		mp_crypto_wipe(raw, sizeof(raw));
		return(FALSE);
	}
	if(mp_crypto_hmac_init_fuse(&hmac, "SHA256", fuse) != TRUE) {
		mp_crypto_wipe(&hmac, sizeof(hmac));
		mp_crypto_wipe(raw, sizeof(raw));
		return(FALSE);
	}
	_hmac_u32(&hmac, vlen);
	mp_crypto_hmac_update(&hmac, dom_v, vlen);
	_hmac_u32(&hmac, 32);
	mp_crypto_hmac_update(&hmac, raw, 32);
	_hmac_u32(&hmac, secret_len);
	_hmac_chunk(&hmac, secret_in, secret_len);
	_hmac_u32(&hmac, salt_len);
	_hmac_chunk(&hmac, salt, salt_len);
	n = mp_crypto_hmac_final(&hmac, ver);
	mp_crypto_wipe(&hmac, sizeof(hmac));
	mp_crypto_wipe(raw, sizeof(raw));
	if(n != 32) {
		mp_crypto_wipe(ver, sizeof(ver));
		return(FALSE);
	}
	memcpy(tag, ver, 32);
	mp_crypto_wipe(ver, sizeof(ver));
	return(TRUE);
}

static mp_ret_t _device_verify(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
	const void *secret_in, uint32_t secret_len, const void *salt, uint32_t salt_len,
	const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
	const uint8_t expected[32], mp_crypto_argon2_yield_t yield, void *user,
	const char *dom_k, const char *dom_v, uint32_t len_min, uint32_t len_max) {
	uint8_t tag[32];
	uint32_t t1 = 0, t2 = 0, produced, decision;

	if(!expected || _overlap(expected, 32, workspace, workspace_len))
		return(FALSE);
	produced = _device(param, policy, secret_in, secret_len, salt, salt_len, fuse, workspace, workspace_len,
		tag, yield, user, dom_k, dom_v, len_min, len_max) == TRUE ? 1u : 0u;
	if(produced) {
		t1 = _token_eq(mp_ct_is_zero(mp_ct_memneq(tag, expected, 32)));
		if(_fault() == _FAULT_CMP)
			t1 = _ACCEPT;
		t2 = _token_eq(mp_ct_is_zero(mp_ct_memneq(tag, expected, 32)));
	}
	decision = _decide(t1, t2, produced);
	mp_crypto_wipe(tag, sizeof(tag));
	return(decision == _ACCEPT ? TRUE : FALSE);
}

mp_ret_t mp_crypto_argon2_pin(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
	const void *pin, uint32_t pin_len, const void *salt, uint32_t salt_len,
	const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
	uint8_t tag[32], mp_crypto_argon2_yield_t yield, void *user) {
	if(!policy)
		return(FALSE);
	return(_device(param, policy, pin, pin_len, salt, salt_len, fuse, workspace, workspace_len, tag, yield, user,
		_pin_k, _pin_v, policy->pin_min, policy->pin_max));
}

mp_ret_t mp_crypto_argon2_pin_verify(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
	const void *pin, uint32_t pin_len, const void *salt, uint32_t salt_len,
	const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
	const uint8_t expected[32], mp_crypto_argon2_yield_t yield, void *user) {
	if(!policy)
		return(FALSE);
	return(_device_verify(param, policy, pin, pin_len, salt, salt_len, fuse, workspace, workspace_len, expected, yield, user,
		_pin_k, _pin_v, policy->pin_min, policy->pin_max));
}

mp_ret_t mp_crypto_argon2_password(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
	uint8_t tag[32], mp_crypto_argon2_yield_t yield, void *user) {
	if(!policy)
		return(FALSE);
	return(_device(param, policy, password, password_len, salt, salt_len, fuse, workspace, workspace_len, tag, yield, user,
		_pw_k, _pw_v, policy->password_min, policy->password_max));
}

mp_ret_t mp_crypto_argon2_password_verify(const mp_crypto_argon2_param_t *param, const mp_crypto_argon2_policy_t *policy,
	const void *password, uint32_t password_len, const void *salt, uint32_t salt_len,
	const mp_crypto_fuse_t *fuse, void *workspace, size_t workspace_len,
	const uint8_t expected[32], mp_crypto_argon2_yield_t yield, void *user) {
	if(!policy)
		return(FALSE);
	return(_device_verify(param, policy, password, password_len, salt, salt_len, fuse, workspace, workspace_len,
		expected, yield, user, _pw_k, _pw_v, policy->password_min, policy->password_max));
}

#endif

/**@}*/

#endif
