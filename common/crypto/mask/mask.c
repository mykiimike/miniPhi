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

#if defined(SUPPORT_COMMON_CRYPTO_MASK) && defined(MP_CRYPTO_SCA) && !defined(_MP_COMMON_CRYPTO_MASK_C)
#define _MP_COMMON_CRYPTO_MASK_C

#include <crypto/ct.h>
#include <crypto/mask.h>
#if !defined(MP_CRYPTO_MASK_ENTROPY) && defined(SUPPORT_COMMON_CRYPTO_RNG)
	#include <crypto/rng.h>
#endif

/**
@defgroup mpCommonCryptoMask First-order masking

@ingroup mpCommon

@brief Shares, gadgets and the mask generator of MP_CRYPTO_SCA

A protected operation draws 32 bytes of entropy once and expands them with
ChaCha8: masking needs far more random words than a DRBG draw should
serve. The gadgets are the classic first-order ones: and with a refreshed
second operand, Kogge-Stone addition of and gadgets (Coron, Grossschaedl,
Tibouchi, Vadnais 2015), which also converts arithmetic shares mod 2^k
to Boolean, Goubin's Boolean to arithmetic conversion (CHES 2001), and
mod q conversions through one masked addition and a masked conditional
subtraction.

The barriers keep each cross product masked by its fresh word: the
optimiser cannot see that two shares belong to one value, but it can
reassociate an expression, and a reassociated share product is the leak
this module exists to prevent.

@{
*/

#if !defined(MP_CRYPTO_MASK_ENTROPY) && !defined(SUPPORT_COMMON_CRYPTO_RNG)
	#error MP_CRYPTO_SCA needs the RNG module: masks are drawn from mp_crypto_rng_bytes
#endif

#define _ROTL(v, n) (((v) << (n)) | ((v) >> (32 - (n))))
#define _QR(a, b, c, d) \
	a += b; d ^= a; d = _ROTL(d, 16); \
	c += d; b ^= c; b = _ROTL(b, 12); \
	a += b; d ^= a; d = _ROTL(d, 8); \
	c += d; b ^= c; b = _ROTL(b, 7)

static void _block(mp_crypto_mask_rng_t *rng) {
	uint32_t x[16];
	int i;

	x[0] = 0x61707865u;
	x[1] = 0x3320646eu;
	x[2] = 0x79622d32u;
	x[3] = 0x6b206574u;
	for(i = 0; i < 8; i++)
		x[4 + i] = rng->key[i];
	x[12] = rng->counter++;
	x[13] = 0;
	x[14] = 0;
	x[15] = 0;
	for(i = 0; i < 16; i++)
		rng->block[i] = x[i];
	for(i = 0; i < 4; i++) {
		_QR(x[0], x[4], x[8], x[12]);
		_QR(x[1], x[5], x[9], x[13]);
		_QR(x[2], x[6], x[10], x[14]);
		_QR(x[3], x[7], x[11], x[15]);
		_QR(x[0], x[5], x[10], x[15]);
		_QR(x[1], x[6], x[11], x[12]);
		_QR(x[2], x[7], x[8], x[13]);
		_QR(x[3], x[4], x[9], x[14]);
	}
	for(i = 0; i < 16; i++)
		rng->block[i] += x[i];
	rng->pos = 0;
	mp_crypto_wipe(x, sizeof(x));
}

/**
 * @brief Entropy for a generator key or a blinding value
 * @param[out] out Bytes
 * @param[in] len Byte count
 * @return FALSE when the source has nothing; out is then wiped
 */
mp_ret_t mp_crypto_mask_entropy(void *out, size_t len) {
	mp_ret_t ok;

	if(!out || !len)
		return(FALSE);
#ifdef MP_CRYPTO_MASK_ENTROPY
	ok = MP_CRYPTO_MASK_ENTROPY(out, len) ? TRUE : FALSE;
#else
	ok = FALSE;
	if(len <= 0xFFFFu)
		ok = mp_crypto_rng_bytes(out, (unsigned int)len) == TRUE ? TRUE : FALSE;
#endif
	if(ok != TRUE)
		mp_crypto_wipe(out, len);
	return(ok);
}

/**
 * @brief Key the generator of one protected operation
 * @param[out] rng Generator
 * @return FALSE when no entropy is available; the caller must then fail
 */
mp_ret_t mp_crypto_mask_start(mp_crypto_mask_rng_t *rng) {
	uint8_t seed[32];
	int i;

	if(!rng)
		return(FALSE);
	if(mp_crypto_mask_entropy(seed, sizeof(seed)) != TRUE) {
		mp_crypto_wipe(rng, sizeof(*rng));
		return(FALSE);
	}
	for(i = 0; i < 8; i++)
		rng->key[i] = (uint32_t)seed[4 * i] | ((uint32_t)seed[4 * i + 1] << 8) | ((uint32_t)seed[4 * i + 2] << 16) | ((uint32_t)seed[4 * i + 3] << 24);
	mp_crypto_wipe(seed, sizeof(seed));
	rng->counter = 0;
	rng->pos = 16;
	return(TRUE);
}

/**
 * @brief One random word
 * @param[in,out] rng Generator
 * @return 32 random bits
 */
uint32_t mp_crypto_mask_word(mp_crypto_mask_rng_t *rng) {
	if(rng->pos >= 16)
		_block(rng);
	return(rng->block[rng->pos++]);
}

/**
 * @brief Random bytes
 * @param[in,out] rng Generator
 * @param[out] out Bytes
 * @param[in] len Byte count
 */
void mp_crypto_mask_fill(mp_crypto_mask_rng_t *rng, void *out, size_t len) {
	uint8_t *p = out;
	uint32_t w = 0;
	size_t i;

	for(i = 0; i < len; i++) {
		if(!(i & 3u))
			w = mp_crypto_mask_word(rng);
		p[i] = (uint8_t)w;
		w >>= 8;
	}
}

/**
 * @brief Wipe the generator
 * @param[out] rng Generator
 */
void mp_crypto_mask_stop(mp_crypto_mask_rng_t *rng) {
	mp_crypto_wipe(rng, sizeof(*rng));
}

/**
 * @brief New shares of the same value
 * @param[in,out] rng Generator
 * @param[in,out] x Boolean shares
 */
void mp_crypto_mask_refresh(mp_crypto_mask_rng_t *rng, uint32_t x[2]) {
	uint32_t r = mp_crypto_mask_word(rng);

	x[0] = mp_ct_barrier(x[0] ^ r);
	x[1] = mp_ct_barrier(x[1] ^ r);
}

/**
 * @brief z = x & y
 *
 * y is refreshed first, so x and y may come from one sharing. Each cross
 * product is masked by r before it meets a same-index product.
 *
 * @param[in,out] rng Generator
 * @param[out] z Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_and(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t r = mp_crypto_mask_word(rng);
	uint32_t s = mp_crypto_mask_word(rng);
	uint32_t y0 = mp_ct_barrier(y[0] ^ s);
	uint32_t y1 = mp_ct_barrier(y[1] ^ s);
	uint32_t x0 = x[0], x1 = x[1];
	uint32_t c0 = mp_ct_barrier((x0 & y1) ^ r);
	uint32_t c1 = mp_ct_barrier((x1 & y0) ^ r);

	MP_CRYPTO_MASK_PROBE(c0);
	z[0] = mp_ct_barrier((x0 & y0) ^ c0);
	z[1] = mp_ct_barrier((x1 & y1) ^ c1);
	MP_CRYPTO_MASK_PROBE(z[0]);
}

/**
 * @brief z = x + y mod 2^32, Boolean shares
 *
 * y is refreshed first, so x and y may come from one sharing. The propagate
 * share is x ^ y ^ r, and the low bit of the output mask includes r: the
 * generate is shifted up by one before it is xored in.
 *
 * @param[in,out] rng Generator
 * @param[out] z Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_add(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t p[2], g[2], h[2], t[2], s0, s1;
	uint32_t r, xl[2], yl[2];
	unsigned int sh;

	xl[0] = x[0];
	xl[1] = x[1];
	yl[0] = y[0];
	yl[1] = y[1];
	r = mp_crypto_mask_word(rng);
	yl[0] = mp_ct_barrier(yl[0] ^ r);
	yl[1] = mp_ct_barrier(yl[1] ^ r);
	p[0] = xl[0] ^ yl[0];
	p[1] = xl[1] ^ yl[1];
	MP_CRYPTO_MASK_PROBE(p[0]);
	s0 = p[0];
	s1 = p[1];
	mp_crypto_mask_and(rng, g, xl, yl);
	for(sh = 1; sh < 32; sh <<= 1) {
		t[0] = g[0] << sh;
		t[1] = g[1] << sh;
		mp_crypto_mask_and(rng, h, p, t);
		g[0] ^= h[0];
		g[1] ^= h[1];
		if(sh < 16) {
			t[0] = p[0] << sh;
			t[1] = p[1] << sh;
			mp_crypto_mask_and(rng, p, p, t);
		}
	}
	z[0] = mp_ct_barrier(s0 ^ (g[0] << 1));
	z[1] = mp_ct_barrier(s1 ^ (g[1] << 1));
	MP_CRYPTO_MASK_PROBE(z[0]);
	mp_crypto_wipe(p, sizeof(p));
	mp_crypto_wipe(g, sizeof(g));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
}

/**
 * @brief z = x - y mod 2^32, Boolean shares: x + ~y + 1
 *
 * Both additions refresh an operand, so x and y may come from one sharing.
 *
 * @param[in,out] rng Generator
 * @param[out] z Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_sub(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t n[2], t[2];
	static const uint32_t one[2] = { 1u, 0u };

	n[0] = ~y[0];
	n[1] = y[1];
	mp_crypto_mask_add(rng, t, x, n);
	mp_crypto_mask_add(rng, z, t, one);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(t, sizeof(t));
}

/**
 * @brief New shares of the same 64-bit value
 * @param[in,out] rng Generator
 * @param[in,out] x Boolean shares
 */
void mp_crypto_mask_refresh64(mp_crypto_mask_rng_t *rng, uint64_t x[2]) {
	uint64_t r = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);

	x[0] = mp_ct_barrier64(x[0] ^ r);
	x[1] = mp_ct_barrier64(x[1] ^ r);
}

/**
 * @brief z = x & y on 64 bits, as mp_crypto_mask_and()
 * @param[in,out] rng Generator
 * @param[out] z Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_and64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]) {
	uint64_t r = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);
	uint64_t s = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);
	uint64_t y0 = mp_ct_barrier64(y[0] ^ s);
	uint64_t y1 = mp_ct_barrier64(y[1] ^ s);
	uint64_t x0 = x[0], x1 = x[1];
	uint64_t c0 = mp_ct_barrier64((x0 & y1) ^ r);
	uint64_t c1 = mp_ct_barrier64((x1 & y0) ^ r);

	MP_CRYPTO_MASK_PROBE(c0);
	MP_CRYPTO_MASK_PROBE(c0 >> 32);
	z[0] = mp_ct_barrier64((x0 & y0) ^ c0);
	z[1] = mp_ct_barrier64((x1 & y1) ^ c1);
}

/**
 * @brief z = x + y mod 2^64, Boolean shares
 *
 * y is refreshed first, so x and y may come from one sharing. The propagate
 * share is x ^ y ^ r, and the low bit of the output mask includes r.
 *
 * @param[in,out] rng Generator
 * @param[out] z Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_add64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]) {
	uint64_t p[2], g[2], h[2], t[2], s0, s1;
	uint64_t r, xl[2], yl[2];
	unsigned int sh;

	xl[0] = x[0];
	xl[1] = x[1];
	yl[0] = y[0];
	yl[1] = y[1];
	r = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);
	yl[0] = mp_ct_barrier64(yl[0] ^ r);
	yl[1] = mp_ct_barrier64(yl[1] ^ r);
	p[0] = xl[0] ^ yl[0];
	p[1] = xl[1] ^ yl[1];
	MP_CRYPTO_MASK_PROBE((uint32_t)p[0]);
	MP_CRYPTO_MASK_PROBE((uint32_t)(p[0] >> 32));
	s0 = p[0];
	s1 = p[1];
	mp_crypto_mask_and64(rng, g, xl, yl);
	for(sh = 1; sh < 64; sh <<= 1) {
		t[0] = g[0] << sh;
		t[1] = g[1] << sh;
		mp_crypto_mask_and64(rng, h, p, t);
		g[0] ^= h[0];
		g[1] ^= h[1];
		if(sh < 32) {
			t[0] = p[0] << sh;
			t[1] = p[1] << sh;
			mp_crypto_mask_and64(rng, p, p, t);
		}
	}
	z[0] = mp_ct_barrier64(s0 ^ (g[0] << 1));
	z[1] = mp_ct_barrier64(s1 ^ (g[1] << 1));
	mp_crypto_wipe(p, sizeof(p));
	mp_crypto_wipe(g, sizeof(g));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
}

static uint32_t _low(unsigned int k) {
	return(k >= 32 ? 0xFFFFFFFFu : (((uint32_t)1 << k) - 1u));
}

/**
 * @brief Arithmetic shares mod 2^k to Boolean shares, in place
 *
 * Each arithmetic share becomes a Boolean sharing of its own, then one
 * masked addition. Goubin's loop is not used: its successive carries share
 * one mask, so a register holding them in turn leaks the carry chain.
 *
 * @param[in,out] rng Generator
 * @param[in,out] x x[0] + x[1] in, x[0] ^ x[1] out
 * @param[in] k Bits, 1 to 32
 */
void mp_crypto_mask_a2b(mp_crypto_mask_rng_t *rng, uint32_t x[2], unsigned int k) {
	uint32_t a[2], b[2];

	a[0] = x[0];
	a[1] = 0;
	mp_crypto_mask_refresh(rng, a);
	b[0] = x[1];
	b[1] = 0;
	mp_crypto_mask_refresh(rng, b);
	mp_crypto_mask_add(rng, x, a, b);
	x[0] &= _low(k);
	x[1] &= _low(k);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

/**
 * @brief Boolean shares to arithmetic shares mod 2^k, in place
 * @param[in,out] rng Generator
 * @param[in,out] x x[0] ^ x[1] in, x[0] + x[1] out
 * @param[in] k Bits, 1 to 32
 */
void mp_crypto_mask_b2a(mp_crypto_mask_rng_t *rng, uint32_t x[2], unsigned int k) {
	uint32_t xp = x[0], r = x[1];
	uint32_t g = mp_crypto_mask_word(rng);
	uint32_t t, a;

	t = mp_ct_barrier(xp ^ g);
	t = mp_ct_barrier(t - g);
	t = mp_ct_barrier(t ^ xp);
	g = mp_ct_barrier(g ^ r);
	a = mp_ct_barrier(xp ^ g);
	a = mp_ct_barrier(a - g);
	a = mp_ct_barrier(a ^ t);
	MP_CRYPTO_MASK_PROBE(t);
	MP_CRYPTO_MASK_PROBE(a);
	x[0] = a & _low(k);
	x[1] = r & _low(k);
}

/* Low 64 bits of a * b. Three 32-bit products; the high*high term sits above bit 63. */
static uint64_t _mul64_lo(uint64_t a, uint64_t b) {
	uint32_t al = (uint32_t)a, ah = (uint32_t)(a >> 32);
	uint32_t bl = (uint32_t)b, bh = (uint32_t)(b >> 32);
	uint64_t p0 = mp_ct_mul(al, bl);
	uint64_t p1 = mp_ct_mul(al, bh);
	uint64_t p2 = mp_ct_mul(ah, bl);

	return(mp_ct_barrier64(p0 + (p1 << 32) + (p2 << 32)));
}

static uint64_t _mask_fresh64(mp_crypto_mask_rng_t *rng) {
	return(((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng));
}

/**
 * @brief Boolean shares to arithmetic shares mod 2^64, in place
 *
 * Same Goubin step as mp_crypto_mask_b2a(), on the full word. The second
 * share is the arithmetic share and is not replaced.
 *
 * @param[in,out] rng Generator
 * @param[in,out] x x[0] ^ x[1] in, x[0] + x[1] out
 */
void mp_crypto_mask_b2a64(mp_crypto_mask_rng_t *rng, uint64_t x[2]) {
	uint64_t xp = x[0], r = x[1];
	uint64_t g = _mask_fresh64(rng);
	uint64_t t, a;

	t = mp_ct_barrier64(xp ^ g);
	t = mp_ct_barrier64(t - g);
	t = mp_ct_barrier64(t ^ xp);
	g = mp_ct_barrier64(g ^ r);
	a = mp_ct_barrier64(xp ^ g);
	a = mp_ct_barrier64(a - g);
	a = mp_ct_barrier64(a ^ t);
	MP_CRYPTO_MASK_PROBE((uint32_t)t);
	MP_CRYPTO_MASK_PROBE((uint32_t)a);
	x[0] = a;
	x[1] = r;
	mp_crypto_wipe(&xp, sizeof(xp));
	mp_crypto_wipe(&g, sizeof(g));
	mp_crypto_wipe(&t, sizeof(t));
	mp_crypto_wipe(&a, sizeof(a));
}

/**
 * @brief Arithmetic shares mod 2^64 to Boolean shares, in place
 * @param[in,out] rng Generator
 * @param[in,out] x x[0] + x[1] in, x[0] ^ x[1] out
 */
void mp_crypto_mask_a2b64(mp_crypto_mask_rng_t *rng, uint64_t x[2]) {
	uint64_t a[2], b[2];

	a[0] = x[0];
	a[1] = 0;
	mp_crypto_mask_refresh64(rng, a);
	b[0] = x[1];
	b[1] = 0;
	mp_crypto_mask_refresh64(rng, b);
	mp_crypto_mask_add64(rng, x, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

/**
 * @brief z = x * y mod 2^64, arithmetic shares
 *
 * z0 = x0*y0 + r, then z1 = x1*y1 + (x0*y1 - r) + x1*y0. The fresh r is
 * applied before any cross term is stored next to its pair, so the two
 * shares of one value are not recombined.
 *
 * @param[in,out] rng Generator
 * @param[out] z Arithmetic shares. Must not alias x or y
 * @param[in] x Arithmetic shares
 * @param[in] y Arithmetic shares
 */
void mp_crypto_mask_mul_a64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], const uint64_t y[2]) {
	uint64_t r = _mask_fresh64(rng);
	uint64_t t, z0, z1;

	z0 = _mul64_lo(x[0], y[0]);
	z0 = mp_ct_barrier64(z0 + r);
	z1 = _mul64_lo(x[1], y[1]);
	t = _mul64_lo(x[0], y[1]);
	t = mp_ct_barrier64(t - r);
	z1 = mp_ct_barrier64(z1 + t);
	t = _mul64_lo(x[1], y[0]);
	z1 = mp_ct_barrier64(z1 + t);
	MP_CRYPTO_MASK_PROBE((uint32_t)z0);
	z[0] = z0;
	z[1] = z1;
	mp_crypto_wipe(&r, sizeof(r));
	mp_crypto_wipe(&t, sizeof(t));
	mp_crypto_wipe(&z0, sizeof(z0));
	mp_crypto_wipe(&z1, sizeof(z1));
}

/* r = x - y mod 2^(32 words), no branch on the values */
static void _sub_wide(uint32_t *r, const uint32_t *x, const uint32_t *y, unsigned int words) {
	uint32_t borrow = 0;
	unsigned int i;

	for(i = 0; i < words; i++) {
		uint64_t d = (uint64_t)x[i] - y[i] - borrow;

		r[i] = mp_ct_barrier((uint32_t)d);
		borrow = (uint32_t)(d >> 63);
	}
}

/* bit mask of the bits below k inside word i */
static uint32_t _below(unsigned int k, unsigned int i) {
	if(k >= 32u * (i + 1u))
		return(0xFFFFFFFFu);
	if(k <= 32u * i)
		return(0);
	return(_low(k - 32u * i));
}

/**
 * @brief Boolean shares of a multi-word integer to integer arithmetic shares
 *
 * Goubin's conversion is affine in the mask over GF(2) for any modulus
 * 2^k, so it runs on whole words with a borrow chain; every intermediate
 * is a function of (x ^ x1, g) or (x ^ x1, x1 ^ g) with g fresh, hence
 * independent of x.
 *
 * A sharing over the integers needs more than that: with x1 below 2^bits,
 * x - x1 is negative with a probability that depends on x, and a share
 * holding that sign leaks. So x1 is first extended with MP_CRYPTO_MASK_WIDE_PAD
 * fresh bits above bits (the same bits enter x0, x is unchanged), and
 * 2^(bits + MP_CRYPTO_MASK_WIDE_PAD) is added to the result. Then
 * x = x0 + x1 - 2^(bits + MP_CRYPTO_MASK_WIDE_PAD) over the integers, both
 * shares are non-negative, and the distribution of each depends on x only
 * up to a statistical distance of 2^-MP_CRYPTO_MASK_WIDE_PAD. Each share
 * can then be reduced modulo n on its own; the offset is public.
 *
 * Bits at and above bits are cleared in both shares first: x must be below
 * 2^bits.
 *
 * @param[in,out] rng Generator
 * @param[in,out] x0 First Boolean share in, first arithmetic share out
 * @param[in,out] x1 Second Boolean share in, second arithmetic share out
 * @param[in] bits Bit length bound of x
 * @param[in] words Words of x0 and x1; 32 words >= bits + MP_CRYPTO_MASK_WIDE_PAD + 1
 * @return FALSE, and nothing written, when words is too small or above MP_CRYPTO_MASK_WIDE_MAX
 */
mp_ret_t mp_crypto_mask_b2a_wide(mp_crypto_mask_rng_t *rng, uint32_t *x0, uint32_t *x1, unsigned int bits, unsigned int words) {
	uint32_t g[MP_CRYPTO_MASK_WIDE_MAX] = { 0 }, t[MP_CRYPTO_MASK_WIDE_MAX] = { 0 }, u[MP_CRYPTO_MASK_WIDE_MAX] = { 0 };
	unsigned int top = bits + MP_CRYPTO_MASK_WIDE_PAD, i;
	uint32_t carry;

	if(!rng || !x0 || !x1 || !bits || words > MP_CRYPTO_MASK_WIDE_MAX || 32u * words < top + 1u)
		return(FALSE);
	for(i = 0; i < words; i++) {
		uint32_t r = mp_crypto_mask_word(rng) & _below(top, i);

		x0[i] = mp_ct_barrier((x0[i] & _below(bits, i)) ^ r);
		x1[i] = mp_ct_barrier((x1[i] & _below(bits, i)) ^ r);
	}
	mp_crypto_mask_fill(rng, g, words * sizeof(uint32_t));
	for(i = 0; i < words; i++)
		t[i] = mp_ct_barrier(x0[i] ^ g[i]);
	_sub_wide(t, t, g, words);
	for(i = 0; i < words; i++) {
		t[i] = mp_ct_barrier(t[i] ^ x0[i]);
		g[i] = mp_ct_barrier(g[i] ^ x1[i]);
		u[i] = mp_ct_barrier(x0[i] ^ g[i]);
	}
	_sub_wide(u, u, g, words);
	for(i = 0; i < words; i++)
		x0[i] = mp_ct_barrier(u[i] ^ t[i]);
	carry = 0;
	for(i = 0; i < words; i++) {
		uint64_t s = (uint64_t)x0[i] + carry + (i == top / 32u ? (uint32_t)1 << (top % 32u) : 0u);

		x0[i] = mp_ct_barrier((uint32_t)s);
		carry = (uint32_t)(s >> 32);
		MP_CRYPTO_MASK_PROBE(x0[i]);
	}
	mp_crypto_wipe(g, sizeof(g));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
	return(TRUE);
}

/**
 * @brief Shares of an all-ones mask when x is 0, without opening it
 *
 * The and-reduction of mp_crypto_mask_is_zero(), stopped before the shares
 * meet, then spread over the word. m[0] ^ m[1] is 0xFFFFFFFF when x is 0,
 * 0 otherwise; select with mp_crypto_mask_and().
 *
 * @param[in,out] rng Generator
 * @param[out] m Boolean shares of the mask
 * @param[in] x Boolean shares
 */
void mp_crypto_mask_zero_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2]) {
	uint32_t y[2], t[2];
	unsigned int sh;

	y[0] = ~x[0];
	y[1] = x[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	/* bit 0 of y[0] ^ y[1] is the result; 0 - b spreads each share's bit,
	 * and the xor of two spread bits is the spread xor */
	m[0] = mp_ct_barrier(0u - (y[0] & 1u));
	m[1] = mp_ct_barrier(0u - (y[1] & 1u));
	mp_crypto_mask_refresh(rng, m);
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
}

/**
 * @brief Uniform random permutation of 0..n-1 (Fisher-Yates)
 *
 * For shuffling the order of independent operations. The permutation
 * comes from the mask generator only, so its timing depends on no secret.
 *
 * @param[in,out] rng Generator
 * @param[out] perm n entries
 * @param[in] n Size, at most 65535 (unsigned int is 16 bits on MSP430)
 */
void mp_crypto_mask_shuffle(mp_crypto_mask_rng_t *rng, uint16_t *perm, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		perm[i] = (uint16_t)i;
	for(i = n; i > 1; i--) {
		uint32_t m = i - 1u, w;
		uint16_t s;

		m |= m >> 1;
		m |= m >> 2;
		m |= m >> 4;
		m |= m >> 8;
		m |= m >> 16;
		do
			w = mp_crypto_mask_word(rng) & m;
		while(w >= i);
		s = perm[i - 1];
		perm[i - 1] = perm[w];
		perm[w] = s;
	}
}

/* s in [0, 2q) as Boolean shares, minus q when s >= q */
static void _reduce_q(mp_crypto_mask_rng_t *rng, uint32_t s[2], uint32_t q) {
	uint32_t d[2], m[2], t[2];
	const uint32_t nq[2] = { 0u - q, 0u };

	mp_crypto_mask_add(rng, d, s, nq);
	/* d is s minus a public q, so the two sharings are correlated */
	mp_crypto_mask_refresh(rng, d);
	/* the sign of s - q, spread over the word: all ones keeps s */
	m[0] = 0u - (d[0] >> 31);
	m[1] = 0u - (d[1] >> 31);
	t[0] = s[0] ^ d[0];
	t[1] = s[1] ^ d[1];
	mp_crypto_mask_and(rng, t, t, m);
	s[0] = mp_ct_barrier(d[0] ^ t[0]);
	s[1] = mp_ct_barrier(d[1] ^ t[1]);
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(t, sizeof(t));
}

/**
 * @brief Arithmetic shares mod q to Boolean shares, in place
 *
 * Each arithmetic share becomes a Boolean sharing of its own; one masked
 * addition and one masked conditional subtraction give x mod q.
 *
 * @param[in,out] rng Generator
 * @param[in,out] x x[0] + x[1] mod q in, each in [0, q); x[0] ^ x[1] out
 * @param[in] q Modulus below 2^30
 */
void mp_crypto_mask_a2b_q(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t q) {
	uint32_t a[2], b[2];

	a[0] = x[0];
	a[1] = 0;
	mp_crypto_mask_refresh(rng, a);
	b[0] = x[1];
	b[1] = 0;
	mp_crypto_mask_refresh(rng, b);
	mp_crypto_mask_add(rng, x, a, b);
	_reduce_q(rng, x, q);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

/* uniform in [0, q), by rejection on fresh randomness only */
static uint32_t _uniform_q(mp_crypto_mask_rng_t *rng, uint32_t q) {
	uint32_t m = q - 1u, w;

	m |= m >> 1;
	m |= m >> 2;
	m |= m >> 4;
	m |= m >> 8;
	m |= m >> 16;
	do
		w = mp_crypto_mask_word(rng) & m;
	while(w >= q);
	return(w);
}

/**
 * @brief Boolean shares of x in [0, q) to arithmetic shares mod q, in place
 *
 * x - R mod q is computed on Boolean shares for a uniform R, then
 * unmasked: it is uniform and independent of x. The shares are that
 * value and R.
 *
 * @param[in,out] rng Generator
 * @param[in,out] x x[0] ^ x[1] in; x[0] + x[1] mod q out
 * @param[in] q Modulus below 2^30
 */
void mp_crypto_mask_b2a_q(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t q) {
	uint32_t r = _uniform_q(rng, q);
	uint32_t n[2], s[2];

	n[0] = mp_ct_select(mp_ct_mask(mp_ct_neq(r, 0)), q - r, 0);
	n[1] = 0;
	mp_crypto_mask_refresh(rng, n);
	mp_crypto_mask_add(rng, s, x, n);
	_reduce_q(rng, s, q);
	x[0] = mp_ct_barrier(s[0] ^ s[1]);
	x[1] = r;
	MP_CRYPTO_MASK_PROBE(x[0]);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(s, sizeof(s));
}

/**
 * @brief 1 when the Boolean-shared word is 0
 *
 * And-reduction of ~x; only the low bit of each share is combined.
 *
 * @param[in,out] rng Generator
 * @param[in] x Boolean shares
 * @return 1 when x is 0, else 0
 */
uint32_t mp_crypto_mask_is_zero(mp_crypto_mask_rng_t *rng, const uint32_t x[2]) {
	uint32_t y[2], t[2];
	unsigned int sh;

	y[0] = ~x[0];
	y[1] = x[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	sh = (unsigned int)((mp_ct_barrier(y[0] & 1u)) ^ (mp_ct_barrier(y[1] & 1u)));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
	return(sh);
}

/**
 * @brief z = x | y
 *
 * y is refreshed before x ^ y, so x and y may come from one sharing.
 *
 * @param[in,out] rng Generator
 * @param[out] z Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t r, xl[2], yl[2], t[2], u0, u1;

	xl[0] = x[0];
	xl[1] = x[1];
	yl[0] = y[0];
	yl[1] = y[1];
	r = mp_crypto_mask_word(rng);
	yl[0] = mp_ct_barrier(yl[0] ^ r);
	yl[1] = mp_ct_barrier(yl[1] ^ r);
	u0 = xl[0] ^ yl[0];
	u1 = xl[1] ^ yl[1];
	mp_crypto_mask_and(rng, t, xl, yl);
	z[0] = u0 ^ t[0];
	z[1] = u1 ^ t[1];
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	mp_crypto_wipe(t, sizeof(t));
}

/**
 * @brief dst = a when mask is all ones, b when mask is 0
 *
 * b is refreshed before a ^ b, so a and b may come from one sharing.
 *
 * @param[in,out] rng Generator
 * @param[out] dst Boolean shares, may alias a, b or mask
 * @param[in] mask Boolean shares of 0 or all ones
 * @param[in] a Boolean shares
 * @param[in] b Boolean shares
 */
void mp_crypto_mask_select(mp_crypto_mask_rng_t *rng, uint32_t dst[2], const uint32_t mask[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t r, al[2], bl[2], ml[2], t[2];

	al[0] = a[0];
	al[1] = a[1];
	bl[0] = b[0];
	bl[1] = b[1];
	ml[0] = mask[0];
	ml[1] = mask[1];
	r = mp_crypto_mask_word(rng);
	bl[0] = mp_ct_barrier(bl[0] ^ r);
	bl[1] = mp_ct_barrier(bl[1] ^ r);
	al[0] ^= bl[0];
	al[1] ^= bl[1];
	mp_crypto_mask_and(rng, t, al, ml);
	dst[0] = bl[0] ^ t[0];
	dst[1] = bl[1] ^ t[1];
	mp_crypto_wipe(al, sizeof(al));
	mp_crypto_wipe(bl, sizeof(bl));
	mp_crypto_wipe(ml, sizeof(ml));
	mp_crypto_wipe(t, sizeof(t));
}

/**
 * @brief Shares of all ones when the low bit is 1, else of 0
 * @param[in,out] rng Generator
 * @param[out] m Boolean shares, may alias bit
 * @param[in] bit Boolean shares; only bit 0 is used
 */
void mp_crypto_mask_bit_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t bit[2]) {
	uint32_t b[2], z[2];

	b[0] = bit[0] & 1u;
	mp_crypto_mask_gap(0, 0);
	b[1] = bit[1] & 1u;
	mp_crypto_mask_refresh(rng, b);
	z[0] = 0;
	z[1] = 0;
	mp_crypto_mask_sub(rng, m, z, b);
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

/**
 * @brief Shares of all ones when bit 31 is 1, else of 0
 * @param[in,out] rng Generator
 * @param[out] m Boolean shares
 * @param[in] v Boolean shares
 */
void mp_crypto_mask_msb(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t v[2]) {
	uint32_t sb[2];

	sb[0] = v[0] >> 31;
	mp_crypto_mask_gap(0, 0);
	sb[1] = v[1] >> 31;
	mp_crypto_mask_bit_mask(rng, m, sb);
	mp_crypto_wipe(sb, sizeof(sb));
}

/**
 * @brief Shares of all ones when x equals y
 *
 * y is refreshed before x ^ y, so x and y may come from one sharing.
 * mp_crypto_mask_zero_mask() on that difference. The mask is all ones
 * exactly when the two words are equal.
 *
 * @param[in,out] rng Generator
 * @param[out] m Boolean shares, may alias x or y
 * @param[in] x Boolean shares
 * @param[in] y Boolean shares
 */
void mp_crypto_mask_eq_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t r, v[2];
	uint32_t x0, x1, y0, y1;

	x0 = x[0];
	x1 = x[1];
	y0 = y[0];
	y1 = y[1];
	r = mp_crypto_mask_word(rng);
	y0 = mp_ct_barrier(y0 ^ r);
	y1 = mp_ct_barrier(y1 ^ r);
	v[0] = x0 ^ y0;
	v[1] = x1 ^ y1;
	mp_crypto_mask_zero_mask(rng, m, v);
	mp_crypto_wipe(v, sizeof(v));
}

/**
 * @brief Shares of all ones when x is not 0
 * @param[in,out] rng Generator
 * @param[out] m Boolean shares
 * @param[in] x Boolean shares
 */
void mp_crypto_mask_nz_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2]) {
	uint32_t z[2];

	mp_crypto_mask_zero_mask(rng, z, x);
	m[0] = ~z[0];
	m[1] = z[1];
	mp_crypto_wipe(z, sizeof(z));
}

/**
 * @brief Refresh Boolean shares of n bytes
 *
 * Share 0 over the whole span, then share 1. The mask words sit on the
 * stack for the whole span: a chunked refresh would touch share 1 of the
 * first bytes before share 0 of the last.
 *
 * @param[in,out] rng Generator
 * @param[in,out] a Share 0
 * @param[in,out] b Share 1
 * @param[in] n Byte count
 */
void mp_crypto_mask_refresh_bytes(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, size_t n) {
	size_t nw = n >> 2;
	size_t tail = n & 3u;
	size_t i;
	uint32_t mask[nw + 1u];
	uint8_t tm[3];

	if(!n)
		return;
	for(i = 0; i < nw; i++) {
		uint32_t m = mp_crypto_mask_word(rng);

		mask[i] = m;
		mp_ct_store32(a + 4u * i, mp_ct_barrier(mp_ct_load32(a + 4u * i) ^ m));
	}
	for(i = 0; i < tail; i++) {
		uint32_t m = mp_crypto_mask_word(rng) & 0xffu;

		tm[i] = (uint8_t)m;
		a[nw * 4u + i] = (uint8_t)mp_ct_barrier((uint32_t)a[nw * 4u + i] ^ m);
	}
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < nw; i++)
		mp_ct_store32(b + 4u * i, mp_ct_barrier(mp_ct_load32(b + 4u * i) ^ mask[i]));
	for(i = 0; i < tail; i++)
		b[nw * 4u + i] = (uint8_t)mp_ct_barrier((uint32_t)b[nw * 4u + i] ^ tm[i]);
	if(nw)
		mp_crypto_mask_gap(mask, nw * sizeof(mask[0]));
	if(tail)
		mp_crypto_mask_gap(tm, tail);
	if(nw)
		MP_CRYPTO_MASK_PROBE(mp_ct_load32(a));
}

/**
 * @brief Low and high halves of a * pub
 *
 * pub is public. Each set bit of pub adds a shifted copy of a, so a core
 * whose long multiply is variable time never sees UMULL.
 *
 * @param[in,out] rng Generator
 * @param[out] lo Low half, or NULL
 * @param[out] hi High half, or NULL
 * @param[in] a Boolean shares
 * @param[in] pub Public multiplier
 */
void mp_crypto_mask_mul_pub(mp_crypto_mask_rng_t *rng, uint32_t lo[2], uint32_t hi[2], const uint32_t a[2], uint32_t pub) {
	uint64_t acc[2];
	uint32_t bit;

	acc[0] = 0;
	acc[1] = 0;
	for(bit = 0; bit < 32u; bit++) {
		if((pub >> bit) & 1u) {
			uint64_t term[2];
			uint32_t k;

			term[0] = a[0];
			term[1] = a[1];
			for(k = 0; k < bit; k++) {
				term[0] <<= 1;
				term[1] <<= 1;
			}
			mp_crypto_mask_add64(rng, acc, acc, term);
		}
	}
	if(lo) {
		lo[0] = (uint32_t)acc[0];
		lo[1] = (uint32_t)acc[1];
	}
	if(hi) {
		hi[0] = (uint32_t)(acc[0] >> 32);
		hi[1] = (uint32_t)(acc[1] >> 32);
	}
	mp_crypto_wipe(acc, sizeof(acc));
}

/**
 * @brief High half of a * pub
 * @param[in,out] rng Generator
 * @param[out] r Boolean shares of the high half
 * @param[in] a Boolean shares
 * @param[in] pub Public multiplier
 */
void mp_crypto_mask_mulhi(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2], uint32_t pub) {
	uint32_t hi[2];

	mp_crypto_mask_mul_pub(rng, 0, hi, a, pub);
	r[0] = hi[0];
	mp_crypto_mask_gap(0, 0);
	r[1] = hi[1];
	mp_crypto_wipe(hi, sizeof(hi));
}

/**
 * @brief a mod n, one Barrett correction
 *
 * mu is floor(2^32 / n). The quotient is the high half of a * mu.
 *
 * @param[in,out] rng Generator
 * @param[out] r Boolean shares, may alias a
 * @param[in] a Boolean shares
 * @param[in] n Public modulus, greater than 1
 * @param[in] mu Public Barrett constant, floor(2^32 / n)
 */
void mp_crypto_mask_barrett(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2], uint32_t n, uint32_t mu) {
	uint32_t q[2], qn[2], diff[2], m[2], nn[2];

	mp_crypto_mask_mul_pub(rng, 0, q, a, mu);
	mp_crypto_mask_mul_pub(rng, qn, 0, q, n);
	mp_crypto_mask_sub(rng, r, a, qn);
	nn[0] = n;
	nn[1] = 0;
	mp_crypto_mask_sub(rng, diff, r, nn);
	mp_crypto_mask_msb(rng, m, diff);
	mp_crypto_mask_select(rng, r, m, r, diff);
	mp_crypto_wipe(q, sizeof(q));
	mp_crypto_wipe(qn, sizeof(qn));
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(nn, sizeof(nn));
}

/**@}*/

#endif
