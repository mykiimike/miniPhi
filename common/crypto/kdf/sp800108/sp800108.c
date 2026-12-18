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

#ifdef SUPPORT_COMMON_CRYPTO_KDF_SP800108

#include <crypto/ct.h>
#include <crypto/hmac.h>
#include <crypto/hash.h>
#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC
	#include <crypto/cmac.h>
#endif

/**
@defgroup mpCommonSp800108 SP 800-108

@ingroup mpCommon

@brief NIST SP 800-108r1 KDF in counter, feedback and double-pipeline mode

NIST SP 800-108r1-upd1, section 4:

"Depending on the intended length of the keying material to be derived,
the KDF may require multiple invocations of the PRF used in its
construction. A method for iterating the multiple invocations is called
a mode of iteration. In this Recommendation, a counter mode, a feedback
mode, and a double-pipeline mode are specified in Sections 4.1, 4.2,
and 4.3, respectively, as iteration modes."

Section 4.1, counter mode:

"K(i) := PRF (KIN, [i]_2 || Label || 0x00 || Context || [L]_2)"

"KOUT := the leftmost L bits of result."

Section 4.2, feedback mode:

"K(i) := PRF(KIN, K(i-1) {|| [i]_2} || Label || 0x00 || Context || [L]_2)"

"K(0) := IV". The IV may be empty.

Section 4.3, double-pipeline mode:

"A(0) := Label || 0x00 || Context || [L]_2"
"A(i) := PRF(KIN, A(i-1))"
"K(i) := PRF(KIN, A(i){|| [i]_2} || Label || 0x00 || Context || [L]_2)"

"[i]_2" is the counter encoded as r bits, 1 <= r <= 32. This
implementation takes r in {8, 16, 24, 32} so the counter is whole
octets, most significant first. L in the call is bytes. [L]_2 is the
bit length 8*L as four octets, most significant first.

"One or more of these fixed input data fields may be omitted unless
required for certain purposes, as discussed in Section 6.5 and
Section 6.6." flags 0 omits the separator and [L]_2 so Label || Context
is the already encoded fixed input. NIST CAVP supplies that string as
FixedInputData.

The KDK is secret. Label, context, the counter, [L]_2 and the encoded
length are public. An empty KDK is refused: the Recommendation says
"a KDK shall be a cryptographic key", and CMAC accepts only 16, 24 or
32 bytes. HMAC would accept an empty key; this call does not.

mp_crypto_kdf() stays HKDF-only: that signature has no mode, PRF,
label, or counter width.

With MP_CRYPTO_SCA the KDK is the masked HMAC key. HMAC PRF outputs
stay in shares until the derived key is written. CMAC has no share
API. Each CMAC tag is opened when CMAC produces it, including as a
feedback or pipeline intermediate. HMAC already refuses a hash other
than SHA-1, SHA-256, SHA-384 or SHA-512 under MP_CRYPTO_SCA; this
call refuses those hashes too, with no plain fallback. No entropy
returns 0 and writes nothing.

@{
*/

#define _SP800108_HMAX MP_CRYPTO_HASH_SIZE_MAX

typedef struct {
	/** 1 HMAC, 0 CMAC */
	uint8_t hmac;
	/** hash name for HMAC, NULL for CMAC */
	const char *hash;
	/** PRF output bytes */
	unsigned int hLen;
} _sp800108_prf_t;

#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC
/** Compare two public C strings. */
static int _streq(const char *a, const char *b) {
	if(!a || !b)
		return(0);
	while(*a && *a == *b) {
		a++;
		b++;
	}
	return(*a == 0 && *b == 0);
}
#endif

/** SHA1, SHA256, SHA384 or SHA512. Other HASH names are refused. */
static int _hash_ok(const mp_crypto_hash_algo_t *algo) {
	const char *n;

	if(!algo || !algo->name)
		return(0);
	n = algo->name;
	if(n[0] != 'S' || n[1] != 'H' || n[2] != 'A')
		return(0);
	if(n[3] == '1' && n[4] == 0)
		return(1);
	if(n[3] == '2' && n[4] == '5' && n[5] == '6' && n[6] == 0)
		return(1);
	if(n[3] == '3' && n[4] == '8' && n[5] == '4' && n[6] == 0)
		return(1);
	if(n[3] == '5' && n[4] == '1' && n[5] == '2' && n[6] == 0)
		return(1);
	return(0);
}

/** Number of hLen blocks. Public lengths; no division. */
static unsigned int _blocks(unsigned int L, unsigned int hLen) {
	unsigned int n, left;

	n = 0;
	left = L;
	while(left) {
		n++;
		if(left <= hLen)
			break;
		left -= hLen;
	}
	return(n);
}

/** r in {8, 16, 24, 32}, or 0 when allow0. Public. */
static int _r_ok(unsigned int r, int allow0) {
	if(!r)
		return(allow0);
	return(r == 8u || r == 16u || r == 24u || r == 32u);
}

/** [i]_2 as r/8 octets, most significant first. r and i are public. */
static void _ctr(uint8_t *out, unsigned int r, unsigned int i) {
	unsigned int n, k;

	n = r >> 3;
	for(k = 0; k < n; k++)
		out[n - 1u - k] = (uint8_t)(i >> (8u * k));
}

/** [L]_2 as four octets of the bit length. L is a public byte count. */
static void _lbits(uint8_t out[4], unsigned int L) {
	unsigned int bits;

	bits = L << 3;
	out[0] = (uint8_t)(bits >> 24);
	out[1] = (uint8_t)(bits >> 16);
	out[2] = (uint8_t)(bits >> 8);
	out[3] = (uint8_t)bits;
}

static int _prf_find(const char *prf, _sp800108_prf_t *p) {
	const mp_crypto_hash_algo_t *algo;
	const char *hash;

	if(!prf || !p)
		return(0);
	p->hmac = 0;
	p->hash = NULL;
	p->hLen = 0;
	if(prf[0] == 'H' && prf[1] == 'M' && prf[2] == 'A' && prf[3] == 'C' && prf[4] == '-') {
		hash = prf + 5;
		algo = mp_crypto_hash_find(hash);
		if(!_hash_ok(algo))
			return(0);
		p->hmac = 1;
		p->hash = algo->name;
		p->hLen = algo->size;
		return(1);
	}
#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC
	if(_streq(prf, "CMAC")) {
		p->hmac = 0;
		p->hLen = MP_CRYPTO_CMAC_SIZE;
		return(1);
	}
#endif
	return(0);
}

#ifdef MP_CRYPTO_SCA

static void _unmask(uint8_t *out, const uint8_t *a, const uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)(mp_ct_barrier(a[i]) ^ mp_ct_barrier(b[i]));
}

static void _hmac_fixed(mp_crypto_hmac_t *ctx, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L) {
	uint8_t sep, lb[4];

	if(labellen)
		mp_crypto_hmac_update(ctx, label, labellen);
	if(flags & MP_CRYPTO_SP800108_SEP) {
		sep = 0;
		mp_crypto_hmac_update(ctx, &sep, 1);
	}
	if(contextlen)
		mp_crypto_hmac_update(ctx, context, contextlen);
	if(flags & MP_CRYPTO_SP800108_LEN) {
		_lbits(lb, L);
		mp_crypto_hmac_update(ctx, lb, 4);
		mp_crypto_wipe(lb, sizeof(lb));
	}
}

/**
 * One HMAC. prev shares, secret bytes, then public counter and fixed
 * input. Result stays in shares. 0 on failure.
 */
static unsigned int _hmac_shares(const _sp800108_prf_t *p, const void *kdk, unsigned int kdklen, const uint8_t *prev0, const uint8_t *prev1, unsigned int prevlen, const void *secret, unsigned int secretlen, int use_ctr, unsigned int r, unsigned int i, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L, uint8_t *out0, uint8_t *out1) {
	mp_crypto_hmac_t ctx;
	uint8_t ctr[4];
	unsigned int n, ctrn;

	if(mp_crypto_hmac_init(&ctx, p->hash, kdk, kdklen) != TRUE)
		return(0);
	if(prevlen) {
		if(prev1)
			mp_crypto_hmac_update_shares(&ctx, prev0, prev1, prevlen);
		else
			mp_crypto_hmac_update_secret(&ctx, prev0, prevlen);
	}
	if(secretlen)
		mp_crypto_hmac_update_secret(&ctx, secret, secretlen);
	if(use_ctr) {
		ctrn = r >> 3;
		_ctr(ctr, r, i);
		mp_crypto_hmac_update(&ctx, ctr, ctrn);
		mp_crypto_wipe(ctr, sizeof(ctr));
	}
	_hmac_fixed(&ctx, flags, label, labellen, context, contextlen, L);
	n = mp_crypto_hmac_final_shares(&ctx, out0, out1);
	if(n != p->hLen) {
		mp_crypto_hmac_free(&ctx);
		return(0);
	}
	return(n);
}

/** Pipeline A(i) = PRF(KDK, A(i-1)). First A(0) is the public fixed input. */
static unsigned int _hmac_a_shares(const _sp800108_prf_t *p, const void *kdk, unsigned int kdklen, int first, const uint8_t *a0, const uint8_t *a1, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L, uint8_t *out0, uint8_t *out1) {
	mp_crypto_hmac_t ctx;
	unsigned int n;

	if(mp_crypto_hmac_init(&ctx, p->hash, kdk, kdklen) != TRUE)
		return(0);
	if(first)
		_hmac_fixed(&ctx, flags, label, labellen, context, contextlen, L);
	else
		mp_crypto_hmac_update_shares(&ctx, a0, a1, p->hLen);
	n = mp_crypto_hmac_final_shares(&ctx, out0, out1);
	if(n != p->hLen) {
		mp_crypto_hmac_free(&ctx);
		return(0);
	}
	return(n);
}

#else

static void _hmac_fixed(mp_crypto_hmac_t *ctx, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L) {
	uint8_t sep, lb[4];

	if(labellen)
		mp_crypto_hmac_update(ctx, label, labellen);
	if(flags & MP_CRYPTO_SP800108_SEP) {
		sep = 0;
		mp_crypto_hmac_update(ctx, &sep, 1);
	}
	if(contextlen)
		mp_crypto_hmac_update(ctx, context, contextlen);
	if(flags & MP_CRYPTO_SP800108_LEN) {
		_lbits(lb, L);
		mp_crypto_hmac_update(ctx, lb, 4);
		mp_crypto_wipe(lb, sizeof(lb));
	}
}

static unsigned int _hmac_plain(const _sp800108_prf_t *p, const void *kdk, unsigned int kdklen, const uint8_t *prev, unsigned int prevlen, const void *secret, unsigned int secretlen, int use_ctr, unsigned int r, unsigned int i, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L, uint8_t *out) {
	mp_crypto_hmac_t ctx;
	uint8_t ctr[4];
	unsigned int n, ctrn;

	if(mp_crypto_hmac_init(&ctx, p->hash, kdk, kdklen) != TRUE)
		return(0);
	if(prevlen)
		mp_crypto_hmac_update(&ctx, prev, prevlen);
	if(secretlen)
		mp_crypto_hmac_update(&ctx, secret, secretlen);
	if(use_ctr) {
		ctrn = r >> 3;
		_ctr(ctr, r, i);
		mp_crypto_hmac_update(&ctx, ctr, ctrn);
		mp_crypto_wipe(ctr, sizeof(ctr));
	}
	_hmac_fixed(&ctx, flags, label, labellen, context, contextlen, L);
	n = mp_crypto_hmac_final(&ctx, out);
	if(n != p->hLen) {
		mp_crypto_hmac_free(&ctx);
		return(0);
	}
	return(n);
}

static unsigned int _hmac_a_plain(const _sp800108_prf_t *p, const void *kdk, unsigned int kdklen, int first, const uint8_t *a, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L, uint8_t *out) {
	mp_crypto_hmac_t ctx;
	unsigned int n;

	if(mp_crypto_hmac_init(&ctx, p->hash, kdk, kdklen) != TRUE)
		return(0);
	if(first)
		_hmac_fixed(&ctx, flags, label, labellen, context, contextlen, L);
	else
		mp_crypto_hmac_update(&ctx, a, p->hLen);
	n = mp_crypto_hmac_final(&ctx, out);
	if(n != p->hLen) {
		mp_crypto_hmac_free(&ctx);
		return(0);
	}
	return(n);
}

#endif

#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC

static void _cmac_fixed(mp_crypto_cmac_t *ctx, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L) {
	uint8_t sep, lb[4];

	if(labellen)
		mp_crypto_cmac_update(ctx, label, labellen);
	if(flags & MP_CRYPTO_SP800108_SEP) {
		sep = 0;
		mp_crypto_cmac_update(ctx, &sep, 1);
	}
	if(contextlen)
		mp_crypto_cmac_update(ctx, context, contextlen);
	if(flags & MP_CRYPTO_SP800108_LEN) {
		_lbits(lb, L);
		mp_crypto_cmac_update(ctx, lb, 4);
		mp_crypto_wipe(lb, sizeof(lb));
	}
}

/**
 * One CMAC. CMAC has no share API: the tag is opened here. Counter
 * mode publishes that tag as derived keying material. Feedback and
 * pipeline reuse it as the next PRF input; that residual is documented.
 */
static unsigned int _cmac_prf(const void *kdk, unsigned int kdklen, const uint8_t *prev, unsigned int prevlen, const void *secret, unsigned int secretlen, int use_ctr, unsigned int r, unsigned int i, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L, uint8_t *out) {
	mp_crypto_cmac_t ctx;
	uint8_t ctr[4];
	unsigned int n, ctrn;

	if(mp_crypto_cmac_init(&ctx, kdk, kdklen) != TRUE)
		return(0);
	if(prevlen)
		mp_crypto_cmac_update(&ctx, prev, prevlen);
	if(secretlen)
		mp_crypto_cmac_update(&ctx, secret, secretlen);
	if(use_ctr) {
		ctrn = r >> 3;
		_ctr(ctr, r, i);
		mp_crypto_cmac_update(&ctx, ctr, ctrn);
		mp_crypto_wipe(ctr, sizeof(ctr));
	}
	_cmac_fixed(&ctx, flags, label, labellen, context, contextlen, L);
	n = mp_crypto_cmac_final(&ctx, out);
	if(n != MP_CRYPTO_CMAC_SIZE) {
		mp_crypto_cmac_free(&ctx);
		return(0);
	}
	return(n);
}

static unsigned int _cmac_a(const void *kdk, unsigned int kdklen, int first, const uint8_t *a, unsigned int flags, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, unsigned int L, uint8_t *out) {
	mp_crypto_cmac_t ctx;
	unsigned int n;

	if(mp_crypto_cmac_init(&ctx, kdk, kdklen) != TRUE)
		return(0);
	if(first)
		_cmac_fixed(&ctx, flags, label, labellen, context, contextlen, L);
	else
		mp_crypto_cmac_update(&ctx, a, MP_CRYPTO_CMAC_SIZE);
	n = mp_crypto_cmac_final(&ctx, out);
	if(n != MP_CRYPTO_CMAC_SIZE) {
		mp_crypto_cmac_free(&ctx);
		return(0);
	}
	return(n);
}

#endif

/**
 * @brief Derive L bytes
 * @return L, or 0
 */
unsigned int mp_crypto_sp800108(const char *prf, unsigned int mode, unsigned int r, unsigned int flags, const void *kdk, unsigned int kdklen, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, const void *iv, unsigned int ivlen, uint8_t *out, unsigned int L) {
	_sp800108_prf_t p;
	unsigned int n, i, off, take, use_ctr;
#ifdef MP_CRYPTO_SCA
	uint8_t k0[_SP800108_HMAX], k1[_SP800108_HMAX];
	uint8_t a0[_SP800108_HMAX], a1[_SP800108_HMAX];
#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC
	uint8_t k[_SP800108_HMAX];
	uint8_t a[_SP800108_HMAX];
#endif
#else
	uint8_t k[_SP800108_HMAX];
	uint8_t a[_SP800108_HMAX];
#endif

	if(!_prf_find(prf, &p) || !out || !L)
		return(0);
	if(!kdk || !kdklen)
		return(0);
	if((labellen && !label) || (contextlen && !context) || (ivlen && !iv))
		return(0);
	if(flags & ~(MP_CRYPTO_SP800108_SEP | MP_CRYPTO_SP800108_LEN))
		return(0);
	if(L > 255u * p.hLen)
		return(0);
	if(L > (0xffffffffu >> 3))
		return(0);
	n = _blocks(L, p.hLen);
	if(!n || n > 255u)
		return(0);

	if(mode == MP_CRYPTO_SP800108_COUNTER) {
		if(!_r_ok(r, 0))
			return(0);
		if(r < 32u && n > ((1u << r) - 1u))
			return(0);
		use_ctr = 1;
	}
	else if(mode == MP_CRYPTO_SP800108_FEEDBACK || mode == MP_CRYPTO_SP800108_PIPELINE) {
		if(!_r_ok(r, 1))
			return(0);
		use_ctr = r != 0;
	}
	else
		return(0);

	off = 0;
#ifdef MP_CRYPTO_SCA
	if(p.hmac) {
		if(mode == MP_CRYPTO_SP800108_PIPELINE) {
			if(_hmac_a_shares(&p, kdk, kdklen, 1, NULL, NULL, flags, label, labellen, context, contextlen, L, a0, a1) != p.hLen)
				goto fail;
		}
		else if(mode == MP_CRYPTO_SP800108_FEEDBACK && ivlen) {
			/* first feedback block uses the IV as secret bytes */
		}
		for(i = 1; off < L; i++) {
			if(mode == MP_CRYPTO_SP800108_COUNTER) {
				if(_hmac_shares(&p, kdk, kdklen, NULL, NULL, 0, NULL, 0, 1, r, i, flags, label, labellen, context, contextlen, L, k0, k1) != p.hLen)
					goto fail;
			}
			else if(mode == MP_CRYPTO_SP800108_FEEDBACK) {
				if(i == 1) {
					if(_hmac_shares(&p, kdk, kdklen, NULL, NULL, 0, iv, ivlen, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k0, k1) != p.hLen)
						goto fail;
				}
				else if(_hmac_shares(&p, kdk, kdklen, k0, k1, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k0, k1) != p.hLen)
					goto fail;
			}
			else {
				if(i > 1) {
					if(_hmac_a_shares(&p, kdk, kdklen, 0, a0, a1, flags, label, labellen, context, contextlen, L, a0, a1) != p.hLen)
						goto fail;
				}
				if(_hmac_shares(&p, kdk, kdklen, a0, a1, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k0, k1) != p.hLen)
					goto fail;
			}
			take = p.hLen;
			if(off + take > L)
				take = L - off;
			_unmask(out + off, k0, k1, take);
			off += take;
		}
		mp_crypto_wipe(k0, sizeof(k0));
		mp_crypto_wipe(k1, sizeof(k1));
		mp_crypto_wipe(a0, sizeof(a0));
		mp_crypto_wipe(a1, sizeof(a1));
		return(L);
	}
#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC
	else {
		if(mode == MP_CRYPTO_SP800108_PIPELINE) {
			if(_cmac_a(kdk, kdklen, 1, NULL, flags, label, labellen, context, contextlen, L, a) != p.hLen)
				goto fail_cmac;
		}
		for(i = 1; off < L; i++) {
			if(mode == MP_CRYPTO_SP800108_COUNTER) {
				if(_cmac_prf(kdk, kdklen, NULL, 0, NULL, 0, 1, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail_cmac;
			}
			else if(mode == MP_CRYPTO_SP800108_FEEDBACK) {
				if(i == 1) {
					if(_cmac_prf(kdk, kdklen, NULL, 0, iv, ivlen, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
						goto fail_cmac;
				}
				else if(_cmac_prf(kdk, kdklen, k, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail_cmac;
			}
			else {
				if(i > 1) {
					if(_cmac_a(kdk, kdklen, 0, a, flags, label, labellen, context, contextlen, L, a) != p.hLen)
						goto fail_cmac;
				}
				if(_cmac_prf(kdk, kdklen, a, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail_cmac;
			}
			take = p.hLen;
			if(off + take > L)
				take = L - off;
			memcpy(out + off, k, take);
			off += take;
		}
		mp_crypto_wipe(k, sizeof(k));
		mp_crypto_wipe(a, sizeof(a));
		return(L);
	fail_cmac:
		mp_crypto_wipe(k, sizeof(k));
		mp_crypto_wipe(a, sizeof(a));
		if(off)
			mp_crypto_wipe(out, off);
		return(0);
	}
#endif
	goto fail;
fail:
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	if(off)
		mp_crypto_wipe(out, off);
	return(0);

#else /* !MP_CRYPTO_SCA */

	if(p.hmac) {
		if(mode == MP_CRYPTO_SP800108_PIPELINE) {
			if(_hmac_a_plain(&p, kdk, kdklen, 1, NULL, flags, label, labellen, context, contextlen, L, a) != p.hLen)
				goto fail;
		}
		for(i = 1; off < L; i++) {
			if(mode == MP_CRYPTO_SP800108_COUNTER) {
				if(_hmac_plain(&p, kdk, kdklen, NULL, 0, NULL, 0, 1, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail;
			}
			else if(mode == MP_CRYPTO_SP800108_FEEDBACK) {
				if(i == 1) {
					if(_hmac_plain(&p, kdk, kdklen, NULL, 0, iv, ivlen, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
						goto fail;
				}
				else if(_hmac_plain(&p, kdk, kdklen, k, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail;
			}
			else {
				if(i > 1) {
					if(_hmac_a_plain(&p, kdk, kdklen, 0, a, flags, label, labellen, context, contextlen, L, a) != p.hLen)
						goto fail;
				}
				if(_hmac_plain(&p, kdk, kdklen, a, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail;
			}
			take = p.hLen;
			if(off + take > L)
				take = L - off;
			memcpy(out + off, k, take);
			off += take;
		}
		mp_crypto_wipe(k, sizeof(k));
		mp_crypto_wipe(a, sizeof(a));
		return(L);
	}
#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC
	else {
		if(mode == MP_CRYPTO_SP800108_PIPELINE) {
			if(_cmac_a(kdk, kdklen, 1, NULL, flags, label, labellen, context, contextlen, L, a) != p.hLen)
				goto fail;
		}
		for(i = 1; off < L; i++) {
			if(mode == MP_CRYPTO_SP800108_COUNTER) {
				if(_cmac_prf(kdk, kdklen, NULL, 0, NULL, 0, 1, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail;
			}
			else if(mode == MP_CRYPTO_SP800108_FEEDBACK) {
				if(i == 1) {
					if(_cmac_prf(kdk, kdklen, NULL, 0, iv, ivlen, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
						goto fail;
				}
				else if(_cmac_prf(kdk, kdklen, k, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail;
			}
			else {
				if(i > 1) {
					if(_cmac_a(kdk, kdklen, 0, a, flags, label, labellen, context, contextlen, L, a) != p.hLen)
						goto fail;
				}
				if(_cmac_prf(kdk, kdklen, a, p.hLen, NULL, 0, use_ctr, r, i, flags, label, labellen, context, contextlen, L, k) != p.hLen)
					goto fail;
			}
			take = p.hLen;
			if(off + take > L)
				take = L - off;
			memcpy(out + off, k, take);
			off += take;
		}
		mp_crypto_wipe(k, sizeof(k));
		mp_crypto_wipe(a, sizeof(a));
		return(L);
	}
#endif
	return(0);
fail:
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(a, sizeof(a));
	if(off)
		mp_crypto_wipe(out, off);
	return(0);
#endif
}

/**@}*/

#endif
