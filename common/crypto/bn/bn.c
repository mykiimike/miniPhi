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

#ifdef SUPPORT_COMMON_CRYPTO_BN

#ifndef SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_BN_PROVIDE_WIPE
#include <crypto/ct.h>
#undef SUPPORT_COMMON_CRYPTO_CT
#else
#include <crypto/ct.h>
#endif

#ifdef MP_BN_PROVIDE_WIPE
void mp_crypto_wipe(void *p, size_t size) {
	if(!p || !size)
		return;
	memset(p, 0, size);
	__asm__ volatile("" : : "r"(p) : "memory");
}
#endif

/**
@defgroup mpCommonBn Bignum

@ingroup mpCommon

@brief Unsigned words for the signature algorithms

Little-endian 32-bit words, at most MP_CRYPTO_BN_MAX of them. Multiplication is
schoolbook, division is restoring, and the exponentiation is Montgomery
(CIOS) so a 2048-bit power does not divide. mp_crypto_bn_modexp_blind is that
exponentiation with a 64-bit multiple of (m-1) added to the exponent and every
bit of the fixed width scanned; RSA calls it for the CRT exponents. Each
caller holds one scratch, taken with mp_crypto_bn_enter() and released with
mp_crypto_bn_leave(); these functions do not take it. An interrupt must not
enter: the pool spins and it raises the task ceiling.

@{
*/

MP_CRYPTO_POOL(_bn_pool, MP_CRYPTO_BN_SLOTS);

mp_crypto_lock_t mp_crypto_bn_enter(void) {
	unsigned int slot;

	return(mp_crypto_pool_take(&_bn_pool, &slot));
}

void mp_crypto_bn_leave(mp_crypto_lock_t key) {
	int slot;

	slot = mp_crypto_pool_mine(&_bn_pool);
	if(slot >= 0)
		mp_crypto_pool_give(&_bn_pool, (unsigned int)slot, key);
}

struct _bn_ws {
	uint32_t div_q[MP_CRYPTO_BN_MAX * 2];
	uint32_t div_num[MP_CRYPTO_BN_MAX * 2];
	uint32_t div_rem[MP_CRYPTO_BN_MAX + 2];
	uint32_t div_den[MP_CRYPTO_BN_MAX + 2];
	/** constant-time subtract target for the restoring division; never the quotient */
	uint32_t div_sub[MP_CRYPTO_BN_MAX + 2];
	/** shared by exp, inv and the prime test; they do not nest */
	uint32_t w[8][MP_CRYPTO_BN_MAX];
	uint32_t wide[MP_CRYPTO_BN_MAX * 2];
	/* nm1, odd and the witness bound outlive mp_crypto_bn_modexp, which reuses w and the div scratch */
	uint32_t nm1[MP_CRYPTO_BN_PRIME_MAX];
	uint32_t odd[MP_CRYPTO_BN_PRIME_MAX];
	uint32_t bound[MP_CRYPTO_BN_PRIME_MAX];
	uint32_t witness[MP_CRYPTO_BN_PRIME_MAX];
	uint32_t x[MP_CRYPTO_BN_PRIME_MAX];
};

static struct _bn_ws _bn_ws[MP_CRYPTO_BN_SLOTS];

#ifdef MP_CRYPTO_BN_TEST
volatile unsigned int mp_crypto_bn_noslot;
#endif

/* NULL when the caller holds no slot. The call is refused: falling back to
 * a shared scratch would mix the values of two callers. */
static struct _bn_ws *_bn_mine(void) {
	static mp_bool_t said = NO;
	int slot;

	slot = mp_crypto_pool_mine(&_bn_pool);
	if(slot >= 0 && slot < MP_CRYPTO_BN_SLOTS)
		return(&_bn_ws[slot]);
#ifdef MP_CRYPTO_BN_TEST
	mp_crypto_bn_noslot++;
#endif
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("BN: call outside mp_crypto_bn_enter refused");
	}
	return(NULL);
}

void mp_crypto_bn_zero(uint32_t *a, int n) {
	memset(a, 0, (unsigned int)n * sizeof(uint32_t));
}

void mp_crypto_bn_copy(uint32_t *dst, const uint32_t *src, int n) {
	memcpy(dst, src, (unsigned int)n * sizeof(uint32_t));
}

void mp_crypto_bn_clean(void) {
	struct _bn_ws *ws = _bn_mine();

	if(ws)
		mp_crypto_wipe(ws, sizeof(*ws));
}

int mp_crypto_bn_cmp(const uint32_t *a, const uint32_t *b, int n) {
	int i;

	for(i = n - 1; i >= 0; i--) {
		if(a[i] > b[i])
			return(1);
		if(a[i] < b[i])
			return(-1);
	}
	return(0);
}

int mp_crypto_bn_is_zero(const uint32_t *a, int n) {
	int i;

	for(i = 0; i < n; i++)
		if(a[i])
			return(0);
	return(1);
}

int mp_crypto_bn_is_zero_ct(const uint32_t *a, int n) {
	uint32_t any = 0;
	int i;

	for(i = 0; i < n; i++)
		any |= a[i];
	return((int)mp_ct_is_zero(any));
}

/* Carry through 16-bit halves. A uint64 add is a compare on the target compiler, and that compare branches. */
static uint32_t _bn_addw(uint32_t *r, uint32_t a, uint32_t b, uint32_t cin) {
	uint32_t slo = (a & 0xFFFFu) + (b & 0xFFFFu) + cin;
	uint32_t shi = (a >> 16) + (b >> 16) + (slo >> 16);

	*r = (slo & 0xFFFFu) | ((shi & 0xFFFFu) << 16);
	return(shi >> 16);
}

static uint32_t _bn_subw(uint32_t *r, uint32_t a, uint32_t b, uint32_t brin) {
	uint32_t dlo = ((a & 0xFFFFu) | 0x10000u) - (b & 0xFFFFu) - brin;
	uint32_t br = 1u ^ ((dlo >> 16) & 1u);
	uint32_t dhi = ((a >> 16) | 0x10000u) - (b >> 16) - br;

	*r = (dlo & 0xFFFFu) | ((dhi & 0xFFFFu) << 16);
	return(1u ^ ((dhi >> 16) & 1u));
}

static uint32_t _bn_lt(uint32_t a, uint32_t b) {
	uint32_t dlo = ((a & 0xFFFFu) | 0x10000u) - (b & 0xFFFFu);
	uint32_t br = 1u ^ ((dlo >> 16) & 1u);
	uint32_t dhi = ((a >> 16) | 0x10000u) - (b >> 16) - br;

	return(1u ^ ((dhi >> 16) & 1u));
}

uint32_t mp_crypto_bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
	uint32_t c = 0;
	int i;

	for(i = 0; i < n; i++)
		c = _bn_addw(&r[i], a[i], b[i], c);
	return(c);
}

uint32_t mp_crypto_bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
	uint32_t br = 0;
	int i;

	for(i = 0; i < n; i++)
		br = _bn_subw(&r[i], a[i], b[i], br);
	return(br);
}

uint32_t mp_crypto_bn_shl1(uint32_t *r, const uint32_t *a, int n) {
	uint32_t c = 0;
	int i;

	for(i = 0; i < n; i++) {
		uint32_t next = a[i] >> 31;

		r[i] = (a[i] << 1) | c;
		c = next;
	}
	return(c);
}

uint32_t mp_crypto_bn_shr1(uint32_t *r, const uint32_t *a, int n) {
	uint32_t c = 0;
	int i;

	for(i = n - 1; i >= 0; i--) {
		uint32_t next = a[i] & 1;

		r[i] = (a[i] >> 1) | (c << 31);
		c = next;
	}
	return(c);
}

void mp_crypto_bn_cmov(uint32_t *dst, const uint32_t *src, int n, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < n; i++)
		dst[i] = (dst[i] & ~mask) | (src[i] & mask);
}

void mp_crypto_bn_from_be(uint32_t *a, int n, const uint8_t *be, unsigned int len) {
	unsigned int i;

	mp_crypto_bn_zero(a, n);
	for(i = 0; i < len && i < (unsigned int)n * 4; i++) {
		unsigned int at = len - 1 - i;

		a[i >> 2] |= (uint32_t)be[at] << (8 * (i & 3));
	}
}

void mp_crypto_bn_to_be(uint8_t *be, unsigned int len, const uint32_t *a, int n) {
	unsigned int i;

	for(i = 0; i < len; i++) {
		unsigned int at = len - 1 - i;
		unsigned int word = i >> 2;

		if(word < (unsigned int)n)
			be[at] = (uint8_t)(a[word] >> (8 * (i & 3)));
		else
			be[at] = 0;
	}
}

void mp_crypto_bn_from_le(uint32_t *a, int n, const uint8_t *le, unsigned int len) {
	unsigned int i;

	mp_crypto_bn_zero(a, n);
	for(i = 0; i < len && i < (unsigned int)n * 4; i++)
		a[i >> 2] |= (uint32_t)le[i] << (8 * (i & 3));
}

void mp_crypto_bn_to_le(uint8_t *le, unsigned int len, const uint32_t *a, int n) {
	unsigned int i;

	for(i = 0; i < len; i++) {
		unsigned int word = i >> 2;

		if(word < (unsigned int)n)
			le[i] = (uint8_t)(a[word] >> (8 * (i & 3)));
		else
			le[i] = 0;
	}
}

/* lo + term + *carry. *carry comes back under 2^34 for a 32-bit product. */
static void _bn_acc(uint32_t *lo, uint64_t *carry, uint64_t term) {
	uint32_t sum;
	uint32_t cy1 = _bn_addw(&sum, *lo, (uint32_t)term, 0);
	uint32_t cy2 = _bn_addw(&sum, sum, (uint32_t)(*carry), 0);

	*lo = sum;
	*carry = (uint64_t)(uint32_t)(term >> 32) + (uint32_t)(*carry >> 32) + cy1 + cy2;
}

void mp_crypto_bn_mul(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
	int i, j, k;

	mp_crypto_bn_zero(r, n * 2);
	for(i = 0; i < n; i++) {
		uint64_t c = 0;

		for(j = 0; j < n; j++)
			_bn_acc(&r[i + j], &c, mp_ct_mul(a[j], b[i]));
		for(k = i + n; k < n * 2; k++) {
			uint32_t sum;
			uint32_t cy = _bn_addw(&sum, r[k], (uint32_t)c, 0);

			r[k] = sum;
			c = (c >> 32) + cy;
		}
	}
}

/* gt/lt are 0 or 1. Every word is visited; open drops further differences once one has decided. */
static void _bn_scan(const uint32_t *a, const uint32_t *b, int n, uint32_t *gt, uint32_t *lt) {
	uint32_t g = 0;
	uint32_t l = 0;
	int i;

	for(i = n - 1; i >= 0; i--) {
		uint32_t open = 0u - (1u ^ (g | l));

		g |= _bn_lt(b[i], a[i]) & open;
		l |= _bn_lt(a[i], b[i]) & open;
	}
	*gt = g;
	*lt = l;
}

/* 1 when a >= b. */
static uint32_t _bn_ge(const uint32_t *a, const uint32_t *b, int n) {
	uint32_t gt, lt;

	_bn_scan(a, b, n, &gt, &lt);
	return(1u ^ lt);
}

int mp_crypto_bn_cmp_ct(const uint32_t *a, const uint32_t *b, int n) {
	uint32_t gt, lt;

	_bn_scan(a, b, n, &gt, &lt);
	return((int)gt - (int)lt);
}

uint32_t mp_crypto_bn_ge_ct(const uint32_t *a, const uint32_t *b, int n) {
	uint32_t gt, lt;

	_bn_scan(a, b, n, &gt, &lt);
	return(1u ^ lt);
}

void mp_crypto_bn_mod(uint32_t *r, const uint32_t *num, int nn, const uint32_t *den, int n) {
	struct _bn_ws *ws = _bn_mine();
	int bits = nn * 32;
	int i;

	if(!ws) {
		mp_crypto_bn_zero(r, n);
		return;
	}
	mp_crypto_bn_zero(ws->div_rem, n + 1);
	mp_crypto_bn_zero(ws->div_den, n + 1);
	mp_crypto_bn_copy(ws->div_den, den, n);
	mp_crypto_bn_copy(ws->div_num, num, nn);
	for(i = bits - 1; i >= 0; i--) {
		uint32_t top = mp_crypto_bn_shl1(ws->div_rem, ws->div_rem, n + 1);
		uint32_t ge;

		ws->div_rem[0] |= (ws->div_num[i >> 5] >> (i & 31)) & 1u;
		/* rem had n+1 words and was < den before the shift, so the bit that
		 * fell off is 0; top stays 0 and the compare is n+1 words against den */
		(void)top;
		ge = _bn_ge(ws->div_rem, ws->div_den, n + 1);
		/* subtract every iteration; cmov keeps rem - den only when ge is 1 */
		mp_crypto_bn_sub(ws->div_sub, ws->div_rem, ws->div_den, n + 1);
		mp_crypto_bn_cmov(ws->div_rem, ws->div_sub, n + 1, ge);
		if((i >> 5) < MP_CRYPTO_BN_MAX * 2)
			ws->div_q[i >> 5] |= (uint32_t)ge << (i & 31);
	}
	mp_crypto_bn_copy(r, ws->div_rem, n);
	mp_crypto_bn_zero(ws->div_q, MP_CRYPTO_BN_MAX * 2);
}

void mp_crypto_bn_add_mod(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n) {
	/* r = a+b, then subtract m when the sum reached or passed it. Constant time:
	 * the subtract always runs and the result is selected by cmov; _bn_ge has no
	 * early exit, unlike mp_crypto_bn_cmp. */
	struct _bn_ws *ws = _bn_mine();
	uint32_t c;
	uint32_t ge;

	if(!ws) {
		mp_crypto_bn_zero(r, n);
		return;
	}
	c = mp_crypto_bn_add(ws->w[7], a, b, n);
	mp_crypto_bn_sub(ws->w[6], ws->w[7], m, n);
	ge = c | _bn_ge(ws->w[7], m, n);
	mp_crypto_bn_cmov(ws->w[7], ws->w[6], n, ge);
	mp_crypto_bn_copy(r, ws->w[7], n);
}

void mp_crypto_bn_sub_mod(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n) {
	struct _bn_ws *ws = _bn_mine();
	uint32_t br;

	if(!ws) {
		mp_crypto_bn_zero(r, n);
		return;
	}
	br = mp_crypto_bn_sub(ws->w[7], a, b, n);
	mp_crypto_bn_add(ws->w[6], ws->w[7], m, n);
	mp_crypto_bn_cmov(ws->w[7], ws->w[6], n, br);
	mp_crypto_bn_copy(r, ws->w[7], n);
}

/* Restoring division by one word, n*32 steps. rem stays below m, so the extra bit of
 * the shift is a carry and the subtract is a mask. */
static uint32_t _bn_div_u32(struct _bn_ws *ws, uint32_t *q, const uint32_t *a, int n, uint32_t m) {
	uint32_t rem = 0;
	int bits;
	int i;

	if(!ws || n <= 0 || n > MP_CRYPTO_BN_MAX * 2 || !m) {
		if(q && n > 0 && n <= MP_CRYPTO_BN_MAX * 2)
			mp_crypto_bn_zero(q, n);
		return(0);
	}
	mp_crypto_bn_zero(ws->div_q, n);
	bits = n * 32;
	for(i = bits - 1; i >= 0; i--) {
		uint32_t bit = (a[i >> 5] >> (i & 31)) & 1u;
		uint32_t carry = rem >> 31;
		uint32_t low = (rem << 1) | bit;
		uint32_t ge = carry | (_bn_lt(low, m) ^ 1u);
		uint32_t mask = 0u - ge;

		rem = low - (m & mask);
		ws->div_q[i >> 5] |= ge << (i & 31);
	}
	if(q)
		mp_crypto_bn_copy(q, ws->div_q, n);
	mp_crypto_bn_zero(ws->div_q, MP_CRYPTO_BN_MAX * 2);
	return(rem);
}

uint32_t mp_crypto_bn_mod_u32(const uint32_t *a, int n, uint32_t m) {
	return(_bn_div_u32(_bn_mine(), NULL, a, n, m));
}

uint32_t mp_crypto_bn_div_u32(uint32_t *q, const uint32_t *a, int n, uint32_t m) {
	return(_bn_div_u32(_bn_mine(), q, a, n, m));
}

static uint32_t _bn_n0(uint32_t odd) {
	uint32_t x = odd;
	int i;

	/* Newton: five rounds give the inverse mod 2^32, then negate it.
	 * Only the low 32 bits are kept; mp_ct_mul avoids a long multiply. */
	for(i = 0; i < 5; i++)
		x = (uint32_t)mp_ct_mul(x, 2u - (uint32_t)mp_ct_mul(odd, x));
	return(0u - x);
}

/* CIOS. r may alias a or b; both are read in full before r is written. m is odd. */
static void _bn_mont(struct _bn_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n, uint32_t n0) {
	uint32_t *t = ws->div_rem;
	int i, j;

	mp_crypto_bn_zero(t, n + 2);
	for(i = 0; i < n; i++) {
		uint64_t c = 0;
		uint32_t mprime;

		for(j = 0; j < n; j++)
			_bn_acc(&t[j], &c, mp_ct_mul(a[j], b[i]));
		{
			uint32_t sum;
			uint32_t cy = _bn_addw(&sum, t[n], (uint32_t)c, 0);

			t[n] = sum;
			t[n + 1] = (uint32_t)(c >> 32) + cy;
		}

		c = 0;
		mprime = (uint32_t)mp_ct_mul(t[0], n0);
		for(j = 0; j < n; j++)
			_bn_acc(&t[j], &c, mp_ct_mul(mprime, m[j]));
		{
			uint32_t sum;
			uint32_t cy = _bn_addw(&sum, t[n], (uint32_t)c, 0);
			uint32_t hi;

			t[n] = sum;
			cy = _bn_addw(&hi, t[n + 1], (uint32_t)(c >> 32) + cy, 0);
			t[n + 1] = hi;
			(void)cy;
		}

		for(j = 0; j <= n; j++)
			t[j] = t[j + 1];
		t[n + 1] = 0;
	}
	/* CIOS leaves a value under 2*m; a second subtract covers a slack word */
	{
		int pass;

		mp_crypto_bn_zero(ws->div_den, n + 1);
		mp_crypto_bn_copy(ws->div_den, m, n);
		for(pass = 0; pass < 2; pass++) {
			uint32_t br = 0;
			uint32_t ge;
			int k;

			for(k = 0; k < n + 1; k++)
				br = _bn_subw(&ws->div_q[k], t[k], ws->div_den[k], br);
			ge = 1u ^ br;
			mp_crypto_bn_cmov(t, ws->div_q, n + 1, ge);
		}
	}
	mp_crypto_bn_copy(r, t, n);
}

/* r = 2*a mod m, a < m, constant time. Uses w[6] and w[7]. */
static void _bn_dbl_mod(struct _bn_ws *ws, uint32_t *a, const uint32_t *m, int n) {
	uint32_t c = mp_crypto_bn_shl1(ws->w[6], a, n);
	uint32_t br = 0;
	uint32_t ge;
	int i;

	for(i = 0; i < n; i++)
		br = _bn_subw(&ws->w[7][i], ws->w[6][i], m[i], br);
	/* a < m, so 2*a < 2*m and the reduced value fits in n words */
	ge = c | (br ^ 1u);
	mp_crypto_bn_cmov(ws->w[6], ws->w[7], n, ge);
	mp_crypto_bn_copy(a, ws->w[6], n);
}

/* r = a * (lo + (hi << 32)), n + 2 words. a has n words and does not overlap r.
 * a < 2^(32n) and a 64-bit mask, so the product fits in n + 2 words. */
static void _bn_mul_mask(uint32_t *r, const uint32_t *a, int n, uint32_t lo, uint32_t hi) {
	uint64_t c;
	int i;

	mp_crypto_bn_zero(r, n + 2);
	c = 0;
	for(i = 0; i < n; i++)
		_bn_acc(&r[i], &c, mp_ct_mul(a[i], lo));
	{
		int k;

		for(k = n; k < n + 2; k++) {
			uint32_t sum;
			uint32_t cy = _bn_addw(&sum, r[k], (uint32_t)c, 0);

			r[k] = sum;
			c = (c >> 32) + cy;
		}
	}
	c = 0;
	for(i = 0; i < n; i++)
		_bn_acc(&r[i + 1], &c, mp_ct_mul(a[i], hi));
	{
		uint32_t sum;
		uint32_t cy = _bn_addw(&sum, r[n + 1], (uint32_t)c, 0);

		r[n + 1] = sum;
		c = (c >> 32) + cy;
	}
	(void)c;
}

#ifdef MP_CRYPTO_MASK_TVLA
void mp_crypto_mask_tvla_probe(uint32_t v);
#define _BN_PROBE(on, v) do { if(on) mp_crypto_mask_tvla_probe((uint32_t)(v)); } while(0)
#else
#define _BN_PROBE(on, v) ((void)0)
#endif

/* Exponent already sits in w[1], en words, en <= MP_CRYPTO_BN_MAX.
 * probe is public: 1 marks the blinded exponentiation for the host leakage test. */
static mp_ret_t _bn_modexp_run(struct _bn_ws *ws, uint32_t *r, const uint32_t *base, int en, const uint32_t *m, int n, int probe) {
	uint32_t n0;
	int i;

#ifndef MP_CRYPTO_MASK_TVLA
	(void)probe;
#endif

	mp_crypto_bn_copy(ws->w[0], m, n);
	mp_crypto_bn_mod(ws->w[2], base, n, ws->w[0], n);
	mp_crypto_bn_zero(ws->w[3], n);
	ws->w[3][0] = 1;
	for(i = 0; i < 2 * 32 * n; i++)
		_bn_dbl_mod(ws, ws->w[3], ws->w[0], n);
	n0 = _bn_n0(ws->w[0][0]);
	mp_crypto_bn_zero(ws->w[5], n);
	ws->w[5][0] = 1;
	_bn_mont(ws, ws->w[4], ws->w[5], ws->w[3], ws->w[0], n, n0);
	_bn_mont(ws, ws->w[5], ws->w[2], ws->w[3], ws->w[0], n, n0);
	for(i = en * 32 - 1; i >= 0; i--) {
		uint32_t bit = (ws->w[1][i >> 5] >> (i & 31)) & 1u;

		_bn_mont(ws, ws->w[4], ws->w[4], ws->w[4], ws->w[0], n, n0);
		_bn_mont(ws, ws->w[6], ws->w[4], ws->w[5], ws->w[0], n, n0);
		mp_crypto_bn_cmov(ws->w[4], ws->w[6], n, bit);
		/* Accumulator low words. Meaningful once the caller has blinded base and exponent. */
		_BN_PROBE(probe, ws->w[4][0]);
		if(n > 1)
			_BN_PROBE(probe, ws->w[4][1]);
	}
	mp_crypto_bn_zero(ws->w[6], n);
	ws->w[6][0] = 1;
	_bn_mont(ws, r, ws->w[4], ws->w[6], ws->w[0], n, n0);
	return(TRUE);
}

mp_ret_t mp_crypto_bn_modexp(uint32_t *r, const uint32_t *base, const uint32_t *exp, int en, const uint32_t *m, int n) {
	struct _bn_ws *ws;

	if(n <= 0 || n > MP_CRYPTO_BN_MAX || en <= 0 || en > MP_CRYPTO_BN_MAX)
		return(FALSE);
	/* Montgomery needs an odd modulus. The parity is the rejection bit. */
	if(!mp_ct_public(m[0] & 1u))
		return(FALSE);
	/* Wider than the modulus is mp_crypto_bn_modexp_blind. Ignoring the extra
	 * words would be a wrong power, so this refuses instead. */
	if(en > n)
		return(FALSE);
	ws = _bn_mine();
	if(!ws) {
		mp_crypto_bn_zero(r, n);
		return(FALSE);
	}
	mp_crypto_bn_zero(ws->w[1], en);
	mp_crypto_bn_copy(ws->w[1], exp, en);
	return(_bn_modexp_run(ws, r, base, en, m, n, 0));
}

mp_ret_t mp_crypto_bn_modexp_blind(uint32_t *r, const uint32_t *base, const uint32_t *exp, const uint32_t *m, int n, uint32_t mask_lo, uint32_t mask_hi) {
	struct _bn_ws *ws;
	uint32_t cy;
	int i;

	if(n <= 0 || n > MP_CRYPTO_BN_MAX - 2)
		return(FALSE);
	/* Same parity rejection as mp_crypto_bn_modexp. An RSA prime is odd. */
	if(!mp_ct_public(m[0] & 1u))
		return(FALSE);
	/* m is odd, so m - 1 fits in n words. The 64-bit multiple fits in n + 2. */
	ws = _bn_mine();
	if(!ws) {
		mp_crypto_bn_zero(r, n);
		return(FALSE);
	}
	mp_crypto_bn_copy(ws->w[6], m, n);
	mp_crypto_bn_zero(ws->w[7], n);
	ws->w[7][0] = 1;
	mp_crypto_bn_sub(ws->w[6], ws->w[6], ws->w[7], n);
	_bn_mul_mask(ws->wide, ws->w[6], n, mask_lo, mask_hi);
	cy = 0;
	for(i = 0; i < n; i++)
		cy = _bn_addw(&ws->wide[i], ws->wide[i], exp[i], cy);
	cy = _bn_addw(&ws->wide[n], ws->wide[n], 0, cy);
	cy = _bn_addw(&ws->wide[n + 1], ws->wide[n + 1], 0, cy);
	(void)cy;
	mp_crypto_bn_copy(ws->w[1], ws->wide, n + 2);
	mp_crypto_wipe(ws->wide, (unsigned)(n + 2) * sizeof(uint32_t));
	return(_bn_modexp_run(ws, r, base, n + 2, m, n, 1));
}

mp_bool_t mp_crypto_bn_prime(const uint32_t *a, int n, int rounds, mp_crypto_bn_fill_t fill, void *user) {
	struct _bn_ws *ws;
	int s, round;
	uint32_t two[1];

	if(n <= 0 || n > MP_CRYPTO_BN_PRIME_MAX || !fill || (a[0] & 1u) == 0)
		return(NO);
	if(n == 1 && a[0] < 3)
		return(NO);
	ws = _bn_mine();
	if(!ws)
		return(NO);
	mp_crypto_bn_zero(ws->w[7], n);
	ws->w[7][0] = 1;
	if(mp_crypto_bn_sub(ws->nm1, a, ws->w[7], n))
		return(NO);
	/* a == 1. Every word of a - 1 is 0, and the shift below would not end. */
	if(mp_crypto_bn_is_zero_ct(ws->nm1, n))
		return(NO);
	mp_crypto_bn_copy(ws->odd, ws->nm1, n);
	/* v2(a-1), fixed n*32-1 shifts. The later square loop still runs s-1
	 * times: that count is a key-generation leak of the trailing zeros of
	 * a-1, not of an online signature. */
	s = 0;
	{
		uint32_t done = ws->odd[0] & 1u;
		int k;

		for(k = 0; k < n * 32 - 1; k++) {
			uint32_t go = 1u ^ done;

			mp_crypto_bn_shr1(ws->w[6], ws->odd, n);
			mp_crypto_bn_cmov(ws->odd, ws->w[6], n, go);
			s += (int)go;
			done |= ws->odd[0] & 1u;
		}
	}
	/* witnesses are drawn in [2, a - 2], i.e. 2 + a number mod (a - 3).
	 * That interval is empty for the prime 3, at any width. */
	ws->w[7][0] = 2;
	{
		uint32_t br = mp_crypto_bn_sub(ws->bound, ws->nm1, ws->w[7], n);
		int z = mp_crypto_bn_is_zero_ct(ws->bound, n);

		if(br || z) {
		mp_crypto_bn_zero(ws->w[7], n);
		ws->w[7][0] = 3;
		return(mp_crypto_bn_cmp_ct(a, ws->w[7], n) == 0 ? YES : NO);
		}
	}
	two[0] = 2;
	for(round = 0; round < rounds; round++) {
		uint8_t raw[MP_CRYPTO_BN_PRIME_MAX * 4];
		int r;
		int matched;

		fill(user, raw, (unsigned int)n * 4);
		mp_crypto_bn_from_le(ws->witness, n, raw, (unsigned int)n * 4);
		mp_crypto_wipe(raw, sizeof(raw));
		mp_crypto_bn_mod(ws->witness, ws->witness, n, ws->bound, n);
		mp_crypto_bn_zero(ws->w[7], n);
		ws->w[7][0] = 2;
		mp_crypto_bn_add(ws->witness, ws->witness, ws->w[7], n);
		if(mp_crypto_bn_modexp(ws->x, ws->witness, ws->odd, n, a, n) != TRUE)
			return(NO);
		{
			uint32_t low1 = mp_ct_eq(ws->x[0], 1u);
			uint32_t is_nm1;

			if(n > 1)
				low1 &= (uint32_t)mp_crypto_bn_is_zero_ct(ws->x + 1, n - 1);
			is_nm1 = (uint32_t)mp_ct_is_zero((uint32_t)mp_crypto_bn_cmp_ct(ws->x, ws->nm1, n));
			if(low1 | is_nm1)
				continue;
		}
		matched = 0;
		for(r = 1; r < s; r++) {
			if(mp_crypto_bn_modexp(ws->x, ws->x, two, 1, a, n) != TRUE)
				return(NO);
			if(mp_crypto_bn_cmp_ct(ws->x, ws->nm1, n) == 0) {
				matched = 1;
				break;
			}
			{
				uint32_t low1 = mp_ct_eq(ws->x[0], 1u);

				if(n > 1)
					low1 &= (uint32_t)mp_crypto_bn_is_zero_ct(ws->x + 1, n - 1);
				if(low1)
					return(NO);
			}
		}
		if(!matched)
			return(NO);
	}
	return(YES);
}

/* x = x/2 mod m. x < m, m odd. dst does not alias x or div_sub. */
static void _bn_halve(struct _bn_ws *ws, uint32_t *dst, const uint32_t *x, const uint32_t *m, int n) {
	uint32_t carry = mp_crypto_bn_add(ws->div_sub, x, m, n);
	uint32_t c = carry;
	uint32_t odd = x[0] & 1u;
	int i;

	for(i = n - 1; i >= 0; i--) {
		uint32_t next = ws->div_sub[i] & 1u;

		ws->div_sub[i] = (ws->div_sub[i] >> 1) | (c << 31);
		c = next;
	}
	mp_crypto_bn_shr1(dst, x, n);
	mp_crypto_bn_cmov(dst, ws->div_sub, n, odd);
}

static void _bn_subm(struct _bn_ws *ws, uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n) {
	uint32_t br = mp_crypto_bn_sub(dst, a, b, n);

	mp_crypto_bn_add(ws->wide, dst, m, n);
	mp_crypto_bn_cmov(dst, ws->wide, n, br);
}

/* One binary-gcd step. State is w[0]=u, w[1]=v, w[2]=x1, w[3]=x2. */
static void _bn_inv_step(struct _bn_ws *ws, const uint32_t *m, int n) {
	uint32_t *u = ws->w[0];
	uint32_t *v = ws->w[1];
	uint32_t *x1 = ws->w[2];
	uint32_t *x2 = ws->w[3];
	uint32_t *u_sh = ws->w[4];
	uint32_t *x1_sh = ws->w[5];
	uint32_t *v_sh = ws->w[6];
	uint32_t *x2_sh = ws->w[7];
	uint32_t *u_mv = ws->div_q;
	uint32_t *v_mu = ws->div_q + n;
	uint32_t *x1_mx = ws->div_num;
	uint32_t *x2_mx = ws->div_num + n;
	uint32_t u_even = 1u ^ (u[0] & 1u);
	uint32_t v_even = 1u ^ (v[0] & 1u);
	uint32_t both = (u[0] & 1u) & (v[0] & 1u);
	uint32_t uge = _bn_ge(u, v, n);
	uint32_t do_shu = u_even;
	uint32_t do_shv = v_even & (1u ^ u_even);
	uint32_t do_subu = both & uge;
	uint32_t do_subv = both & (1u ^ uge);

	_bn_halve(ws, u_sh, u, m, n);
	_bn_halve(ws, x1_sh, x1, m, n);
	_bn_halve(ws, v_sh, v, m, n);
	_bn_halve(ws, x2_sh, x2, m, n);
	mp_crypto_bn_sub(u_mv, u, v, n);
	mp_crypto_bn_sub(v_mu, v, u, n);
	_bn_subm(ws, x1_mx, x1, x2, m, n);
	_bn_subm(ws, x2_mx, x2, x1, m, n);
	mp_crypto_bn_cmov(u, u_sh, n, do_shu);
	mp_crypto_bn_cmov(x1, x1_sh, n, do_shu);
	mp_crypto_bn_cmov(v, v_sh, n, do_shv);
	mp_crypto_bn_cmov(x2, x2_sh, n, do_shv);
	mp_crypto_bn_cmov(u, u_mv, n, do_subu);
	mp_crypto_bn_cmov(x1, x1_mx, n, do_subu);
	mp_crypto_bn_cmov(v, v_mu, n, do_subv);
	mp_crypto_bn_cmov(x2, x2_mx, n, do_subv);
}

/* g = gcd(a, b). Common factors of two come off in n*32 masked shifts.
 * Stein then runs 3*n*32 steps. Values that fit in n words are below
 * 2^(32n), and the slowest pair of that size, (2^(32n)-1, 2^(32n-1)),
 * finishes in 3*32n-2 steps. A later step sees a zero operand and, because
 * it is masked, does not change the other. g may alias a or b. */
void mp_crypto_bn_gcd(uint32_t *g, const uint32_t *a, const uint32_t *b, int n) {
	struct _bn_ws *ws;
	int bits, i, steps;
	uint32_t common, ov;

	if(n <= 0 || n > MP_CRYPTO_BN_MAX)
		return;
	ws = _bn_mine();
	if(!ws) {
		mp_crypto_bn_zero(g, n);
		return;
	}
	mp_crypto_bn_copy(ws->w[0], a, n);
	mp_crypto_bn_copy(ws->w[1], b, n);
	bits = n << 5;
	common = 0;
	for(i = 0; i < bits; i++) {
		uint32_t za = (uint32_t)mp_crypto_bn_is_zero_ct(ws->w[0], n);
		uint32_t zb = (uint32_t)mp_crypto_bn_is_zero_ct(ws->w[1], n);
		uint32_t both_even = (1u ^ (ws->w[0][0] & 1u)) & (1u ^ (ws->w[1][0] & 1u));
		uint32_t go = both_even & (1u ^ (za & zb));

		mp_crypto_bn_shr1(ws->w[2], ws->w[0], n);
		mp_crypto_bn_shr1(ws->w[3], ws->w[1], n);
		mp_crypto_bn_cmov(ws->w[0], ws->w[2], n, go);
		mp_crypto_bn_cmov(ws->w[1], ws->w[3], n, go);
		common += go;
	}
	steps = bits + bits + bits;
	for(i = 0; i < steps; i++) {
		uint32_t za = (uint32_t)mp_crypto_bn_is_zero_ct(ws->w[0], n);
		uint32_t zb = (uint32_t)mp_crypto_bn_is_zero_ct(ws->w[1], n);
		uint32_t active = (1u ^ za) & (1u ^ zb);
		uint32_t a_even = 1u ^ (ws->w[0][0] & 1u);
		uint32_t b_even = 1u ^ (ws->w[1][0] & 1u);
		uint32_t both_odd = (ws->w[0][0] & 1u) & (ws->w[1][0] & 1u);
		uint32_t age = _bn_ge(ws->w[0], ws->w[1], n);
		uint32_t do_sha = active & a_even;
		uint32_t do_shb = active & b_even & (1u ^ a_even);
		uint32_t do_suba = active & both_odd & age;
		uint32_t do_subb = active & both_odd & (1u ^ age);

		mp_crypto_bn_shr1(ws->w[4], ws->w[0], n);
		mp_crypto_bn_shr1(ws->w[5], ws->w[1], n);
		mp_crypto_bn_sub(ws->w[2], ws->w[0], ws->w[1], n);
		mp_crypto_bn_sub(ws->w[3], ws->w[1], ws->w[0], n);
		mp_crypto_bn_cmov(ws->w[0], ws->w[4], n, do_sha);
		mp_crypto_bn_cmov(ws->w[1], ws->w[5], n, do_shb);
		mp_crypto_bn_cmov(ws->w[0], ws->w[2], n, do_suba);
		mp_crypto_bn_cmov(ws->w[1], ws->w[3], n, do_subb);
	}
	{
		uint32_t za = (uint32_t)mp_crypto_bn_is_zero_ct(ws->w[0], n);

		mp_crypto_bn_cmov(ws->w[0], ws->w[1], n, za);
	}
	mp_crypto_bn_copy(g, ws->w[0], n);
	mp_crypto_bn_zero(ws->w[3], n);
	ov = 0;
	for(i = 0; i < bits; i++) {
		uint32_t go = mp_ct_lt((uint32_t)i, common);
		uint32_t c = mp_crypto_bn_shl1(ws->w[2], g, n);

		ov |= c & go;
		mp_crypto_bn_cmov(g, ws->w[2], n, go);
	}
	mp_crypto_bn_cmov(g, ws->w[3], n, ov);
}

mp_ret_t mp_crypto_bn_modinv(uint32_t *r, const uint32_t *a, const uint32_t *m, int n) {
	struct _bn_ws *ws;
	int steps, i;
	uint32_t az, diff, ok;

	if(n <= 0 || n > MP_CRYPTO_BN_MAX)
		return(FALSE);
	/* Parity of m is a precondition. An even modulus has no Montgomery inverse. */
	if(!mp_ct_public(m[0] & 1u))
		return(FALSE);
	ws = _bn_mine();
	if(!ws) {
		mp_crypto_bn_zero(r, n);
		return(FALSE);
	}
	mp_crypto_bn_mod(ws->w[0], a, n, m, n);
	/* A multiple of m has no inverse. The steps still run, so a zero does not
	 * shorten the loop. u stays 0 and the extra steps only shift u. */
	az = (uint32_t)mp_crypto_bn_is_zero_ct(ws->w[0], n);
	mp_crypto_bn_copy(ws->w[1], m, n);
	mp_crypto_bn_zero(ws->w[2], n);
	ws->w[2][0] = 1;
	mp_crypto_bn_zero(ws->w[3], n);
	/* 3*n*32 covers the binary gcd. Once u is 0 the extra steps only shift u. */
	steps = 3 * n * 32;
	for(i = 0; i < steps; i++)
		_bn_inv_step(ws, m, n);
	mp_crypto_bn_zero(ws->w[4], n);
	ws->w[4][0] = 1;
	diff = 0;
	for(i = 0; i < n; i++)
		diff |= ws->w[1][i] ^ ws->w[4][i];
	ok = mp_ct_is_zero(diff) & (1u ^ az);
	/* r is left as the caller passed it when ok is 0 */
	mp_crypto_bn_cmov(r, ws->w[3], n, ok);
	/* Whether an inverse exists is the return value. */
	if(!mp_ct_public(ok))
		return(FALSE);
	return(TRUE);
}

/**@}*/

#endif
