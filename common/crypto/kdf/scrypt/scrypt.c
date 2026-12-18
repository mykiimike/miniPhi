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

#ifdef SUPPORT_COMMON_CRYPTO_KDF_SCRYPT

#include <crypto/ct.h>
#include <crypto/pbkdf2.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/**
@defgroup mpCommonScrypt scrypt

@ingroup mpCommon

@brief scrypt (RFC 7914)

PBKDF2-HMAC-SHA-256, ROMix of BlockMix(Salsa20/8), PBKDF2-HMAC-SHA-256.
The caller owns the workspace. Nothing is allocated. V is 128 * r * N
octets and is bounded by MP_CRYPTO_SCRYPT_MEM_MAX.

Salsa20/8 is the RFC 7914 section 3 core, not ChaCha20. PBKDF2 is
mp_crypto_pbkdf2().

With MP_CRYPTO_SCA both PBKDF2 calls keep B in shares:
mp_crypto_pbkdf2_wide_shares() writes the first B, and the second
call takes B as a salt in shares. ROMix stays in shares. Integerify
does not open the V index: every V block is read, and a masked
equality selects the RFC block. Missing entropy writes nothing.

@{
*/

#define _SALSA 64u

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

static uint32_t _le32(const uint8_t *p) {
	return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void _put32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

#ifndef MP_CRYPTO_SCA
static uint32_t _rotl(uint32_t x, unsigned int n) {
	return((x << n) | (x >> (32u - n)));
}
#endif

/* Public N, r, p. 128 * r, V = 128 * r * N, B = 128 * r * p. */
static int _scrypt_layout(uint32_t N, uint32_t r, uint32_t p, uint32_t *mf, uint32_t *blen, uint32_t *vlen, uint32_t *work) {
	uint32_t m, b, v, w, nr;

	if(!mf || !blen || !vlen || !work)
		return(0);
	if(N < 2u || (N & (N - 1u)) != 0)
		return(0);
	if(!r || !p)
		return(0);
	if(r > 0xFFFFFFFFu / 128u)
		return(0);
	m = 128u * r;
	if(N > 0xFFFFFFFFu / m || p > 0xFFFFFFFFu / m)
		return(0);
	v = m * N;
	b = m * p;
	if(v > MP_CRYPTO_SCRYPT_MEM_MAX)
		return(0);
	if(N > 0xFFFFFFFFu / r)
		return(0);
	nr = N * r;
	if(p > 0xFFFFFFFFu / nr)
		return(0);
	w = nr * p;
	if(w > MP_CRYPTO_SCRYPT_WORK_MAX)
		return(0);
	/* RFC 7914: N < 2^(128 * r / 8) = 2^(16 * r). For r >= 2 any uint32 N fits. */
	if(r == 1u && N >= 65536u)
		return(0);
	/* RFC 7914: p <= ((2^32 - 1) * 32) / (128 * r) = (2^32 - 1) / (4 * r) */
	if(r > 0xFFFFFFFFu / 4u)
		return(0);
	if(p > 0xFFFFFFFFu / (4u * r))
		return(0);
	*mf = m;
	*blen = b;
	*vlen = v;
	*work = w;
	return(1);
}

static int _layout_bytes(uint32_t N, uint32_t r, uint32_t p, size_t *bytes) {
	uint32_t mf, blen, vlen, work;
	size_t body, bsz, vsz, ysz;

	if(!_scrypt_layout(N, r, p, &mf, &blen, &vlen, &work))
		return(0);
	if((size_t)blen != blen || (size_t)vlen != vlen || (size_t)mf != mf)
		return(0);
	bsz = (size_t)blen;
	vsz = (size_t)vlen;
	ysz = (size_t)mf;
	{
		size_t shares = 1;
#ifdef MP_CRYPTO_SCA
		shares = 2;
#endif
		if(!_size_mul(bsz, shares, &bsz) || !_size_mul(vsz, shares, &vsz) || !_size_mul(ysz, shares, &ysz))
			return(0);
	}
	if(!_size_add(bsz, vsz, &body) || !_size_add(body, ysz, &body) || !_size_add(body, 7, bytes))
		return(0);
	return(1);
}

mp_ret_t mp_crypto_scrypt_workspace(uint32_t N, uint32_t r, uint32_t p, size_t *bytes, size_t *align) {
	size_t n;

	if(!bytes || !align || !_layout_bytes(N, r, p, &n))
		return(FALSE);
	*bytes = n;
	*align = 8;
	return(TRUE);
}

#ifndef MP_CRYPTO_SCA

/* RFC 7914 section 3. Words, then add the input. */
static void _salsa20_8(const uint8_t in[64], uint8_t out[64]) {
	uint32_t x[16], orig[16];
	unsigned int i;

	for(i = 0; i < 16; i++) {
		orig[i] = _le32(in + 4u * i);
		x[i] = orig[i];
	}
	for(i = 8; i > 0; i -= 2) {
		x[4] ^= _rotl(x[0] + x[12], 7);
		x[8] ^= _rotl(x[4] + x[0], 9);
		x[12] ^= _rotl(x[8] + x[4], 13);
		x[0] ^= _rotl(x[12] + x[8], 18);
		x[9] ^= _rotl(x[5] + x[1], 7);
		x[13] ^= _rotl(x[9] + x[5], 9);
		x[1] ^= _rotl(x[13] + x[9], 13);
		x[5] ^= _rotl(x[1] + x[13], 18);
		x[14] ^= _rotl(x[10] + x[6], 7);
		x[2] ^= _rotl(x[14] + x[10], 9);
		x[6] ^= _rotl(x[2] + x[14], 13);
		x[10] ^= _rotl(x[6] + x[2], 18);
		x[3] ^= _rotl(x[15] + x[11], 7);
		x[7] ^= _rotl(x[3] + x[15], 9);
		x[11] ^= _rotl(x[7] + x[3], 13);
		x[15] ^= _rotl(x[11] + x[7], 18);
		x[1] ^= _rotl(x[0] + x[3], 7);
		x[2] ^= _rotl(x[1] + x[0], 9);
		x[3] ^= _rotl(x[2] + x[1], 13);
		x[0] ^= _rotl(x[3] + x[2], 18);
		x[6] ^= _rotl(x[5] + x[4], 7);
		x[7] ^= _rotl(x[6] + x[5], 9);
		x[4] ^= _rotl(x[7] + x[6], 13);
		x[5] ^= _rotl(x[4] + x[7], 18);
		x[11] ^= _rotl(x[10] + x[9], 7);
		x[8] ^= _rotl(x[11] + x[10], 9);
		x[9] ^= _rotl(x[8] + x[11], 13);
		x[10] ^= _rotl(x[9] + x[8], 18);
		x[12] ^= _rotl(x[15] + x[14], 7);
		x[13] ^= _rotl(x[12] + x[15], 9);
		x[14] ^= _rotl(x[13] + x[12], 13);
		x[15] ^= _rotl(x[14] + x[13], 18);
	}
	for(i = 0; i < 16; i++)
		_put32(out + 4u * i, x[i] + orig[i]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(orig, sizeof(orig));
}

static void _xor64(uint8_t *t, const uint8_t *a, const uint8_t *b) {
	unsigned int i;

	for(i = 0; i < 64; i++)
		t[i] = (uint8_t)(a[i] ^ b[i]);
}

static void _blockmix(uint8_t *B, uint32_t r, uint8_t *Y) {
	uint8_t X[64], T[64];
	uint32_t i, n;

	n = 2u * r;
	memcpy(X, B + (n - 1u) * 64u, 64);
	for(i = 0; i < n; i++) {
		_xor64(T, X, B + i * 64u);
		_salsa20_8(T, X);
		memcpy(Y + i * 64u, X, 64);
	}
	for(i = 0; i < r; i++) {
		memcpy(B + i * 64u, Y + (2u * i) * 64u, 64);
		memcpy(B + (i + r) * 64u, Y + (2u * i + 1u) * 64u, 64);
	}
	mp_crypto_wipe(X, sizeof(X));
	mp_crypto_wipe(T, sizeof(T));
}

static uint32_t _integerify(const uint8_t *B, uint32_t r, uint32_t N) {
	const uint8_t *last = B + (2u * r - 1u) * 64u;

	return(_le32(last) & (N - 1u));
}

static void _xor64_n(uint8_t *B, const uint8_t *V, uint32_t n) {
	uint32_t i;

	for(i = 0; i < n; i++)
		B[i] = (uint8_t)(B[i] ^ V[i]);
}

static void _romix(uint8_t *B, uint32_t r, uint32_t N, uint8_t *V, uint8_t *Y) {
	uint32_t i, j, mf;

	mf = 128u * r;
	for(i = 0; i < N; i++) {
		memcpy(V + (size_t)i * mf, B, mf);
		_blockmix(B, r, Y);
	}
	for(i = 0; i < N; i++) {
		/* RFC Integerify is data-dependent. The address is the residual.
		 * mp_ct_public records that open; the password stays tainted. */
		j = mp_ct_public(_integerify(B, r, N));
		_xor64_n(B, V + (size_t)j * mf, mf);
		_blockmix(B, r, Y);
	}
}

#else /* MP_CRYPTO_SCA */

static void _xor_share(uint32_t x[2], const uint32_t y[2]) {
	x[0] = mp_ct_barrier(x[0] ^ y[0]);
	x[1] = mp_ct_barrier(x[1] ^ y[1]);
}

static void _rotl_share(uint32_t x[2], unsigned int n) {
	uint32_t a = x[0];
	uint32_t b = x[1];

	x[0] = mp_ct_barrier((a << n) | (a >> (32u - n)));
	x[1] = mp_ct_barrier((b << n) | (b >> (32u - n)));
}

static void _salsa_step(mp_crypto_mask_rng_t *rng, uint32_t x[][2], int a, int b, int c, unsigned int n) {
	uint32_t s[2];

	mp_crypto_mask_add(rng, s, x[b], x[c]);
	_rotl_share(s, n);
	_xor_share(x[a], s);
	mp_crypto_wipe(s, sizeof(s));
}

static void _salsa20_8_m(mp_crypto_mask_rng_t *rng, uint8_t in0[64], uint8_t in1[64], uint8_t out0[64], uint8_t out1[64]) {
	uint32_t x[16][2], orig[16][2];
	unsigned int i, k;

	for(i = 0; i < 16; i++) {
		orig[i][0] = _le32(in0 + 4u * i);
		orig[i][1] = _le32(in1 + 4u * i);
		x[i][0] = orig[i][0];
		x[i][1] = orig[i][1];
	}
	for(k = 8; k > 0; k -= 2) {
		_salsa_step(rng, x, 4, 0, 12, 7);
		_salsa_step(rng, x, 8, 4, 0, 9);
		_salsa_step(rng, x, 12, 8, 4, 13);
		_salsa_step(rng, x, 0, 12, 8, 18);
		_salsa_step(rng, x, 9, 5, 1, 7);
		_salsa_step(rng, x, 13, 9, 5, 9);
		_salsa_step(rng, x, 1, 13, 9, 13);
		_salsa_step(rng, x, 5, 1, 13, 18);
		_salsa_step(rng, x, 14, 10, 6, 7);
		_salsa_step(rng, x, 2, 14, 10, 9);
		_salsa_step(rng, x, 6, 2, 14, 13);
		_salsa_step(rng, x, 10, 6, 2, 18);
		_salsa_step(rng, x, 3, 15, 11, 7);
		_salsa_step(rng, x, 7, 3, 15, 9);
		_salsa_step(rng, x, 11, 7, 3, 13);
		_salsa_step(rng, x, 15, 11, 7, 18);
		_salsa_step(rng, x, 1, 0, 3, 7);
		_salsa_step(rng, x, 2, 1, 0, 9);
		_salsa_step(rng, x, 3, 2, 1, 13);
		_salsa_step(rng, x, 0, 3, 2, 18);
		_salsa_step(rng, x, 6, 5, 4, 7);
		_salsa_step(rng, x, 7, 6, 5, 9);
		_salsa_step(rng, x, 4, 7, 6, 13);
		_salsa_step(rng, x, 5, 4, 7, 18);
		_salsa_step(rng, x, 11, 10, 9, 7);
		_salsa_step(rng, x, 8, 11, 10, 9);
		_salsa_step(rng, x, 9, 8, 11, 13);
		_salsa_step(rng, x, 10, 9, 8, 18);
		_salsa_step(rng, x, 12, 15, 14, 7);
		_salsa_step(rng, x, 13, 12, 15, 9);
		_salsa_step(rng, x, 14, 13, 12, 13);
		_salsa_step(rng, x, 15, 14, 13, 18);
		MP_CRYPTO_MASK_PROBE(x[0][0]);
	}
	for(i = 0; i < 16; i++) {
		uint32_t z[2];

		mp_crypto_mask_add(rng, z, x[i], orig[i]);
		_put32(out0 + 4u * i, z[0]);
		_put32(out1 + 4u * i, z[1]);
		mp_crypto_wipe(z, sizeof(z));
	}
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(orig, sizeof(orig));
}

static void _xor64_m(uint8_t *t0, uint8_t *t1, const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1) {
	unsigned int i;

	for(i = 0; i < 64; i++) {
		t0[i] = (uint8_t)(a0[i] ^ b0[i]);
		t1[i] = (uint8_t)(a1[i] ^ b1[i]);
	}
}

static void _blockmix_m(mp_crypto_mask_rng_t *rng, uint8_t *B0, uint8_t *B1, uint32_t r, uint8_t *Y0, uint8_t *Y1) {
	uint8_t X0[64], X1[64], T0[64], T1[64];
	uint32_t i, n;

	n = 2u * r;
	memcpy(X0, B0 + (n - 1u) * 64u, 64);
	memcpy(X1, B1 + (n - 1u) * 64u, 64);
	for(i = 0; i < n; i++) {
		_xor64_m(T0, T1, X0, X1, B0 + i * 64u, B1 + i * 64u);
		_salsa20_8_m(rng, T0, T1, X0, X1);
		memcpy(Y0 + i * 64u, X0, 64);
		memcpy(Y1 + i * 64u, X1, 64);
	}
	for(i = 0; i < r; i++) {
		memcpy(B0 + i * 64u, Y0 + (2u * i) * 64u, 64);
		memcpy(B1 + i * 64u, Y1 + (2u * i) * 64u, 64);
		memcpy(B0 + (i + r) * 64u, Y0 + (2u * i + 1u) * 64u, 64);
		memcpy(B1 + (i + r) * 64u, Y1 + (2u * i + 1u) * 64u, 64);
	}
	mp_crypto_wipe(X0, sizeof(X0));
	mp_crypto_wipe(X1, sizeof(X1));
	mp_crypto_wipe(T0, sizeof(T0));
	mp_crypto_wipe(T1, sizeof(T1));
}

/*
 * RFC 7914 Integerify: last 64-octet block as a little-endian integer,
 * then mod N. N is a public power of 2, so the low bits of the first
 * word suffice. The index stays in shares.
 */
static void _integerify_m(uint32_t j[2], const uint8_t *B0, const uint8_t *B1, uint32_t r, uint32_t N) {
	const uint8_t *last0 = B0 + (2u * r - 1u) * 64u;
	const uint8_t *last1 = B1 + (2u * r - 1u) * 64u;
	uint32_t mask;

	mask = N - 1u;
	j[0] = mp_ct_barrier(_le32(last0) & mask);
	j[1] = mp_ct_barrier(_le32(last1) & mask);
}

/*
 * B ^= V[j] without a secret address. Every block of V is read. The
 * equality mask stays shared, so a cache or a bus sees a full scan,
 * not the RFC index.
 */
static void _xor_v_m(mp_crypto_mask_rng_t *rng, uint8_t *B0, uint8_t *B1, const uint8_t *V0, const uint8_t *V1, uint32_t mf, uint32_t N, const uint32_t j[2]) {
	uint32_t k, off;
	uint32_t pub[2], eq[2], v[2], b[2];

	for(k = 0; k < N; k++) {
		pub[0] = k;
		pub[1] = 0;
		mp_crypto_mask_eq_mask(rng, eq, j, pub);
		for(off = 0; off < mf; off += 4u) {
			v[0] = _le32(V0 + (size_t)k * mf + off);
			v[1] = _le32(V1 + (size_t)k * mf + off);
			mp_crypto_mask_and(rng, v, v, eq);
			b[0] = mp_ct_barrier(_le32(B0 + off) ^ v[0]);
			b[1] = mp_ct_barrier(_le32(B1 + off) ^ v[1]);
			_put32(B0 + off, b[0]);
			_put32(B1 + off, b[1]);
		}
	}
	mp_crypto_wipe(eq, sizeof(eq));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(b, sizeof(b));
}

static void _romix_m(mp_crypto_mask_rng_t *rng, uint8_t *B0, uint8_t *B1, uint32_t r, uint32_t N,
	uint8_t *V0, uint8_t *V1, uint8_t *Y0, uint8_t *Y1) {
	uint32_t i, mf;
	uint32_t j[2];

	mf = 128u * r;
	for(i = 0; i < N; i++) {
		memcpy(V0 + (size_t)i * mf, B0, mf);
		memcpy(V1 + (size_t)i * mf, B1, mf);
		_blockmix_m(rng, B0, B1, r, Y0, Y1);
	}
	for(i = 0; i < N; i++) {
		_integerify_m(j, B0, B1, r, N);
		_xor_v_m(rng, B0, B1, V0, V1, mf, N, j);
		_blockmix_m(rng, B0, B1, r, Y0, Y1);
	}
	mp_crypto_wipe(j, sizeof(j));
}

#endif /* MP_CRYPTO_SCA */

#ifdef MP_CRYPTO_SCA
static unsigned int _pbkdf2_b_shares(const void *password, unsigned int passwordlen,
	const uint8_t *salt0, const uint8_t *salt1, unsigned int saltlen,
	uint8_t *B0, uint8_t *B1, uint32_t blen) {
	if(blen <= 255u * 32u)
		return(mp_crypto_pbkdf2_shares("SHA256", password, passwordlen, salt0, salt1, saltlen, 1, B0, B1, blen));
	return(mp_crypto_pbkdf2_wide_shares("SHA256", password, passwordlen, salt0, salt1, saltlen, 1, B0, B1, blen));
}
#else
static unsigned int _pbkdf2_b(const void *password, unsigned int passwordlen,
	const void *salt, unsigned int saltlen, uint8_t *B, uint32_t blen) {
	if(blen <= 255u * 32u)
		return(mp_crypto_pbkdf2("SHA256", password, passwordlen, salt, saltlen, 1, B, blen));
	return(mp_crypto_pbkdf2_wide("SHA256", password, passwordlen, salt, saltlen, 1, B, blen));
}
#endif

/**
 * @brief Derive dkLen bytes
 * @return dkLen, or 0
 */
unsigned int mp_crypto_scrypt(const void *password, unsigned int passwordlen,
	const void *salt, unsigned int saltlen, uint32_t N, uint32_t r, uint32_t p,
	void *workspace, size_t workspace_len, uint8_t *out, unsigned int dkLen) {
	uint32_t mf, blen, vlen, work, i;
	size_t need, off;
	uint8_t *ws, *B, *V, *Y;
	uintptr_t aligned;
#ifdef MP_CRYPTO_SCA
	uint8_t *B1, *V1, *Y1;
	mp_crypto_mask_rng_t rng;
	int started = 0;
#endif

	if(!dkLen)
		return(0);
	if(dkLen > MP_CRYPTO_SCRYPT_DKLEN_MAX)
		return(0);
	if((passwordlen && !password) || (saltlen && !salt) || !out || !workspace)
		return(0);
	if(!_layout_bytes(N, r, p, &need) || !_scrypt_layout(N, r, p, &mf, &blen, &vlen, &work))
		return(0);
	(void)work;
	if(workspace_len < need)
		return(0);
	if(_overlap(workspace, workspace_len, password, passwordlen)
		|| _overlap(workspace, workspace_len, salt, saltlen)
		|| _overlap(workspace, workspace_len, out, dkLen)
		|| _overlap(out, dkLen, password, passwordlen)
		|| _overlap(out, dkLen, salt, saltlen))
		return(0);

	aligned = ((uintptr_t)workspace + 7u) & ~(uintptr_t)7u;
	off = (size_t)(aligned - (uintptr_t)workspace);
	if(off > workspace_len || workspace_len - off < need - 7u)
		return(0);
	ws = (uint8_t *)aligned;

#ifdef MP_CRYPTO_SCA
	B = ws;
	B1 = B + blen;
	V = B1 + blen;
	V1 = V + vlen;
	Y = V1 + vlen;
	Y1 = Y + mf;

	if(mp_crypto_mask_start(&rng) != TRUE)
		goto fail_sca;
	started = 1;
	if(_pbkdf2_b_shares(password, passwordlen, salt, NULL, saltlen, B, B1, blen) != blen)
		goto fail_sca;
	for(i = 0; i < p; i++)
		_romix_m(&rng, B + (size_t)i * mf, B1 + (size_t)i * mf, r, N, V, V1, Y, Y1);
	if(mp_crypto_pbkdf2_shares("SHA256", password, passwordlen, B, B1, blen, 1, out, NULL, dkLen) != dkLen)
		goto fail_sca;
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(workspace, workspace_len);
	return(dkLen);
fail_sca:
	if(started)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(workspace, workspace_len);
	return(0);
#else
	B = ws;
	V = B + blen;
	Y = V + vlen;
	if(_pbkdf2_b(password, passwordlen, salt, saltlen, B, blen) != blen)
		goto fail;
	for(i = 0; i < p; i++)
		_romix(B + (size_t)i * mf, r, N, V, Y);
	if(mp_crypto_pbkdf2("SHA256", password, passwordlen, B, blen, 1, out, dkLen) != dkLen)
		goto fail;
	mp_crypto_wipe(workspace, workspace_len);
	return(dkLen);
fail:
	mp_crypto_wipe(workspace, workspace_len);
	return(0);
#endif
}

/**@}*/

#endif
