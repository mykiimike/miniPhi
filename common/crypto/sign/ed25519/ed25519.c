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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ED25519

#include <crypto/mask.h>

/**
@defgroup mpCommonEd25519 Ed25519

@ingroup mpCommon

@brief Ed25519 signatures (RFC 8032)

The field is 2^255 - 19, sixteen limbs of 16 bits, and a point is kept in
extended coordinates so addition has no special case. A scalar multiplication
is a fixed 256-step ladder (double, add, cmov). Limb products go through
mp_ct_muls. The scalar, which is a multiple of the group order L, is reduced
with the bignum. The signature stays the RFC 8032 digest when MP_CRYPTO_SCA
is off; nothing is hedged. With MP_CRYPTO_SCA the stored key is a0 || a1 ||
prefix0 || prefix1 || A. Import hashes the seed once on Boolean shares,
clamps on the shares, and turns them into integer shares with
mp_crypto_mask_b2a_wide. Each share is reduced mod L and the public offset
2^(bits+64) mod L is subtracted from one share, so a is never recombined.
A = a0*B + a1*B. Signing refreshes the shares in scratch. sign writes them
back in one pass when the call succeeds; sign_to writes them to a second
buffer and does not write priv. The nonce is SHA-512 of a fresh 32-byte Z,
the prefix shares and the message, Z and the prefix filling the first
128-byte block (the rest of that block is zeros) so no message byte is
compressed with the prefix. That digest stays shared, the same conversion
produces r0, r1, and r is never formed. R = r0*B + r1*B. Each multiplication
uses the share plus a random 32-bit multiple of L, 288 bits, every bit
processed, and a base scaled by a random field element. s is the share sum
mod L and only s is opened. No entropy fails the call. Verification and the
fuse path are unchanged.
MP_CRYPTO_ED25519_VERIFY_SIGNED checks it before return and wipes it on a
mismatch. Nothing is allocated; the limbs below are the scratch, so one
signature runs at a time.

@{
*/

#ifdef MP_CRYPTO_SCA
/* a0, a1 additive mod L; prefix0, prefix1 Boolean; A is the public key. */
#define _OFF_A0 0u
#define _OFF_A1 32u
#define _OFF_P0 64u
#define _OFF_P1 96u
#define _OFF_PK 128u
#endif

typedef int64_t fe[16];

typedef struct {
	fe x, y, z, t;
} ge;

static fe _d, _d2, _sqrtm1;
static ge _base;
static int _ready;
static fe _t[8];
static fe _u[4];
static fe _powb, _powr, _powt;

/* p-2, (p+3)/8 and (p-1)/4, little-endian, for the inverse and the square root */
static const uint8_t _exp_inv[32] = {
	0xeb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f,
};
static const uint8_t _exp_sqrt[32] = {
	0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f,
};
static const uint8_t _exp_m1[32] = {
	0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f,
};
static const uint8_t _pbytes[32] = {
	0xed, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f,
};
static const uint8_t _L[32] = {
	0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
};
static const uint8_t _bx[32] = {
	0x1a, 0xd5, 0x25, 0x8f, 0x60, 0x2d, 0x56, 0xc9, 0xb2, 0xa7, 0x25, 0x95, 0x60, 0xc7, 0x2c, 0x69,
	0x5c, 0xdc, 0xd6, 0xfd, 0x31, 0xe2, 0xa4, 0xc0, 0xfe, 0x53, 0x6e, 0xcd, 0xd3, 0x36, 0x69, 0x21,
};
static const uint8_t _by[32] = {
	0x58, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
	0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
};

static void fe_0(fe o) {
	memset(o, 0, sizeof(fe));
}

static void fe_1(fe o) {
	fe_0(o);
	o[0] = 1;
}

/* Arithmetic right shift by 16. The sign bits are filled from the unsigned
 * pattern, so a negative limb is not shifted as a signed value. */
static int64_t fe_asr16(int64_t x) {
	uint64_t u = (uint64_t)x;
	uint64_t sign = 0ull - (u >> 63);

	return((int64_t)((u >> 16) | (sign << 48)));
}

/* 38*v in two's complement, from shifts. v*38 fits in int64 for a reduced limb. */
static int64_t fe_mul38(int64_t v) {
	uint64_t u = (uint64_t)v;

	return((int64_t)((u << 5) + (u << 2) + (u << 1)));
}

static void fe_carry(fe o) {
	int i;
	int64_t c;

	for(i = 0; i < 16; i++) {
		o[i] += (int64_t)1 << 16;
		c = fe_asr16(o[i]);
		o[i] -= (int64_t)((uint64_t)c << 16);
		if(i < 15)
			o[i + 1] += c - 1;
		else
			o[0] += fe_mul38(c - 1);
	}
}

static void fe_norm(fe o) {
	/* A fixed number of carries, no early return: the count of passes it
	 * took to settle used to leak the magnitude of a secret field element. */
	int k;

	for(k = 0; k < 8; k++)
		fe_carry(o);
}

static void fe_add(fe o, const fe a, const fe b) {
	int i;

	for(i = 0; i < 16; i++)
		o[i] = a[i] + b[i];
	fe_norm(o);
}

static void fe_sub(fe o, const fe a, const fe b) {
	int i;

	for(i = 0; i < 16; i++)
		o[i] = a[i] - b[i];
	fe_norm(o);
}

/* Limbs coming out of fe_norm sit in 16 bits, so each factor fits in int32. */
static void fe_mul(fe o, const fe a, const fe b) {
	int64_t t[31];
	int i, j;

	memset(t, 0, sizeof(t));
	for(i = 0; i < 16; i++)
		for(j = 0; j < 16; j++)
			t[i + j] += mp_ct_muls((int32_t)a[i], (int32_t)b[j]);
	for(i = 0; i < 15; i++)
		t[i] += fe_mul38(t[i + 16]);
	for(i = 0; i < 16; i++)
		o[i] = t[i];
	fe_norm(o);
	mp_crypto_wipe(t, sizeof(t));
}

static void fe_sq(fe o, const fe a) {
	fe_mul(o, a, a);
}

static void fe_cmov(fe d, const fe s, int bit) {
	mp_ct_cmov(d, s, sizeof(fe), (uint32_t)bit);
}

static void fe_pow(fe out, const fe base, const uint8_t exp[32]) {
	int i;

	fe_1(_powr);
	memcpy(_powb, base, sizeof(fe));
	for(i = 255; i >= 0; i--) {
		fe_sq(_powr, _powr);
		fe_mul(_powt, _powr, _powb);
		fe_cmov(_powr, _powt, (exp[i >> 3] >> (i & 7)) & 1);
	}
	memcpy(out, _powr, sizeof(fe));
}

static void fe_inv(fe o, const fe a) {
	fe_pow(o, a, _exp_inv);
}

/* 1 when a >= b, big-endian. Every byte is read. */
static uint32_t _bytes_ge(const uint8_t *a, const uint8_t *b) {
	uint32_t gt = 0;
	uint32_t lt = 0;
	int i;

	for(i = 31; i >= 0; i--) {
		uint32_t open = ~mp_ct_mask(gt | lt);

		gt |= mp_ct_lt((uint32_t)b[i], (uint32_t)a[i]) & open;
		lt |= mp_ct_lt((uint32_t)a[i], (uint32_t)b[i]) & open;
	}
	return(gt | (lt ^ 1u));
}

static void _sub32(uint8_t *a, const uint8_t *b) {
	uint32_t br = 0;
	int i;

	for(i = 0; i < 32; i++) {
		uint32_t d = (uint32_t)a[i] - (uint32_t)b[i] - br;

		a[i] = (uint8_t)d;
		br = (d >> 8) & 1u;
	}
}

static void fe_to_bytes(uint8_t out[32], const fe a) {
	fe t;
	int i, k;

	memcpy(t, a, sizeof(fe));
	fe_norm(t);
	memset(out, 0, 32);
	for(i = 0; i < 16; i++) {
		out[2 * i] = (uint8_t)t[i];
		out[2 * i + 1] = (uint8_t)((uint32_t)t[i] >> 8);
	}
	/* At most two subtractions of p bring a 256-bit value down. Four always run. */
	for(k = 0; k < 4; k++) {
		uint8_t tmp[32];
		uint32_t ge;

		memcpy(tmp, out, 32);
		_sub32(tmp, _pbytes);
		ge = _bytes_ge(out, _pbytes);
		mp_ct_cmov(out, tmp, 32, ge);
	}
}

static void fe_from_bytes(fe o, const uint8_t s[32]) {
	uint8_t t[32];
	int i;

	memcpy(t, s, 32);
	t[31] &= 127;
	for(i = 0; i < 16; i++)
		o[i] = (int64_t)t[2 * i] + ((int64_t)t[2 * i + 1] << 8);
}

static void fe_neg(fe o, const fe a) {
	fe_0(_u[3]);
	fe_sub(o, _u[3], a);
}

static int fe_eq(const fe a, const fe b) {
	uint8_t xa[32], xb[32];

	fe_to_bytes(xa, a);
	fe_to_bytes(xb, b);
	return((int)(mp_ct_memneq(xa, xb, 32) ^ 1u));
}

static int fe_is0(const fe a) {
	uint8_t x[32];
	uint32_t acc = 0;
	int i;

	fe_to_bytes(x, a);
	for(i = 0; i < 32; i++)
		acc |= x[i];
	return((int)mp_ct_is_zero(acc));
}

/* RFC 8032 section 5.1.4. r may alias p or q. */
static void ge_add(ge *r, const ge *p, const ge *q) {
	fe_sub(_u[0], p->y, p->x);
	fe_sub(_u[1], q->y, q->x);
	fe_mul(_t[0], _u[0], _u[1]);
	fe_add(_u[0], p->y, p->x);
	fe_add(_u[1], q->y, q->x);
	fe_mul(_t[1], _u[0], _u[1]);
	fe_mul(_u[0], p->t, q->t);
	fe_mul(_t[2], _u[0], _d2);
	fe_mul(_u[0], p->z, q->z);
	fe_add(_t[3], _u[0], _u[0]);
	fe_sub(_t[4], _t[1], _t[0]);
	fe_sub(_t[5], _t[3], _t[2]);
	fe_add(_t[6], _t[3], _t[2]);
	fe_add(_t[7], _t[1], _t[0]);
	fe_mul(r->x, _t[4], _t[5]);
	fe_mul(r->y, _t[6], _t[7]);
	fe_mul(r->t, _t[4], _t[7]);
	fe_mul(r->z, _t[5], _t[6]);
}

static void ge_double(ge *r, const ge *p) {
	fe_sq(_t[0], p->x);
	fe_sq(_t[1], p->y);
	fe_sq(_u[0], p->z);
	fe_add(_t[2], _u[0], _u[0]);
	fe_add(_t[7], _t[0], _t[1]);
	fe_add(_u[0], p->x, p->y);
	fe_sq(_u[0], _u[0]);
	fe_sub(_t[4], _t[7], _u[0]);
	fe_sub(_t[6], _t[0], _t[1]);
	fe_add(_t[5], _t[2], _t[6]);
	fe_mul(r->x, _t[4], _t[5]);
	fe_mul(r->y, _t[6], _t[7]);
	fe_mul(r->t, _t[4], _t[7]);
	fe_mul(r->z, _t[5], _t[6]);
}

static void ge_cmov(ge *d, const ge *s, int bit) {
	fe_cmov(d->x, s->x, bit);
	fe_cmov(d->y, s->y, bit);
	fe_cmov(d->z, s->z, bit);
	fe_cmov(d->t, s->t, bit);
}

static ge _acc, _sum, _bb, _A, _R;

/* Little-endian bits. Every step doubles, adds base, and cmovs. */
static void ge_scalarmult(ge *r, const uint8_t s[32], const ge *base) {
	int i;

	fe_0(_acc.x);
	fe_1(_acc.y);
	fe_1(_acc.z);
	fe_0(_acc.t);
	memcpy(&_bb, base, sizeof(ge));
	for(i = 255; i >= 0; i--) {
		ge_double(&_acc, &_acc);
		ge_add(&_sum, &_acc, &_bb);
		ge_cmov(&_acc, &_sum, (s[i >> 3] >> (i & 7)) & 1);
	}
	memcpy(r, &_acc, sizeof(ge));
}

static void ge_encode(uint8_t out[32], const ge *p) {
	uint8_t x[32];

	fe_inv(_u[0], p->z);
	fe_mul(_u[1], p->x, _u[0]);
	fe_mul(_u[2], p->y, _u[0]);
	fe_to_bytes(out, _u[2]);
	fe_to_bytes(x, _u[1]);
	out[31] |= (x[0] & 1) << 7;
}

/* x^2 = (y^2 - 1) / (d y^2 + 1). Fails on a non-point or a non-canonical y. */
static int ge_decode(ge *r, const uint8_t in[32]) {
	uint8_t yb[32];
	uint8_t xb[32];
	int x0;

	memcpy(yb, in, 32);
	x0 = yb[31] >> 7;
	yb[31] &= 127;
	if(_bytes_ge(yb, _pbytes))
		return(0);
	fe_from_bytes(r->y, yb);
	fe_1(r->z);
	fe_sq(_t[0], r->y);
	fe_mul(_t[1], _t[0], _d);
	fe_1(_u[0]);
	fe_sub(_t[0], _t[0], _u[0]);
	fe_add(_t[1], _t[1], _u[0]);
	fe_inv(_t[2], _t[1]);
	fe_mul(_t[0], _t[0], _t[2]);
	fe_pow(r->x, _t[0], _exp_sqrt);
	fe_sq(_t[2], r->x);
	if(!fe_eq(_t[2], _t[0])) {
		fe_mul(r->x, r->x, _sqrtm1);
		fe_sq(_t[2], r->x);
		if(!fe_eq(_t[2], _t[0]))
			return(0);
	}
	fe_to_bytes(xb, r->x);
	if(fe_is0(r->x) && x0)
		return(0);
	if((xb[0] & 1) != x0)
		fe_neg(r->x, r->x);
	fe_mul(r->t, r->x, r->y);
	return(1);
}

static void _ready_up(void) {
	fe two;

	if(_ready)
		return;
	fe_0(_u[0]);
	_u[0][0] = 121665;
	fe_0(_u[1]);
	_u[1][0] = 121666;
	fe_inv(_u[1], _u[1]);
	fe_mul(_d, _u[0], _u[1]);
	fe_neg(_d, _d);
	fe_add(_d2, _d, _d);
	fe_0(two);
	two[0] = 2;
	fe_pow(_sqrtm1, two, _exp_m1);
	fe_from_bytes(_base.x, _bx);
	fe_from_bytes(_base.y, _by);
	fe_1(_base.z);
	fe_mul(_base.t, _base.x, _base.y);
	_ready = 1;
}

/* 8x8 schoolbook. mp_ct_mul is the only 32x32->64; the tail always runs. */
static void sc_words_mul(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	int n = 8;
	int i, j, k;

	for(i = 0; i < n * 2; i++)
		r[i] = 0;
	for(i = 0; i < n; i++) {
		uint64_t c = 0;

		for(j = 0; j < n; j++) {
			uint64_t p = mp_ct_mul(a[j], b[i]);
			uint64_t sum = (uint64_t)r[i + j] + (uint32_t)p + (uint32_t)c;

			r[i + j] = (uint32_t)sum;
			c = (p >> 32) + (sum >> 32) + (c >> 32);
		}
		for(k = i + n; k < n * 2; k++) {
			uint64_t sum = (uint64_t)r[k] + (uint32_t)c;

			r[k] = (uint32_t)sum;
			c = (c >> 32) + (sum >> 32);
		}
	}
}

static void sc_reduce(uint8_t out[32], const uint8_t *in, unsigned int len) {
	uint32_t x[16], l[8], r[8];

	mp_crypto_bn_from_le(x, 16, in, len > 64 ? 64 : len);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, x, 16, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
}

static void sc_muladd(uint8_t out[32], const uint8_t *a, const uint8_t *b, const uint8_t *c) {
	uint32_t aa[8], bb[8], cc[8], prod[16], l[8], r[8];
	uint32_t carry;
	int i;

	mp_crypto_bn_from_le(aa, 8, a, 32);
	mp_crypto_bn_from_le(bb, 8, b, 32);
	mp_crypto_bn_from_le(cc, 8, c, 32);
	sc_words_mul(prod, aa, bb);
	carry = mp_crypto_bn_add(prod, prod, cc, 8);
	for(i = 8; i < 16; i++) {
		uint64_t s = (uint64_t)prod[i] + carry;

		prod[i] = (uint32_t)s;
		carry = (uint32_t)(s >> 32);
	}
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, prod, 16, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(aa, sizeof(aa));
	mp_crypto_wipe(bb, sizeof(bb));
	mp_crypto_wipe(cc, sizeof(cc));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
}

static int sc_lt_L(const uint8_t s[32]) {
	uint32_t a[8], l[8];

	mp_crypto_bn_from_le(a, 8, s, 32);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	return(mp_crypto_bn_cmp(a, l, 8) < 0);
}

#ifndef MP_CRYPTO_SCA
static void _clamp(uint8_t s[32]) {
	s[0] &= 248;
	s[31] &= 63;
	s[31] |= 64;
}

static void _public_from(const uint8_t priv[32], uint8_t pub[32], uint8_t prefix[32]) {
	uint8_t h[64];
	uint8_t s[32];

	_ready_up();
	mp_crypto_sha512(priv, 32, h);
	memcpy(s, h, 32);
	if(prefix)
		memcpy(prefix, h + 32, 32);
	_clamp(s);
	ge_scalarmult(&_acc, s, &_base);
	ge_encode(pub, &_acc);
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(s, sizeof(s));
}
#endif

static void _wipe(void) {
	mp_crypto_wipe(_t, sizeof(_t));
	mp_crypto_wipe(_u, sizeof(_u));
	mp_crypto_wipe(_powb, sizeof(_powb));
	mp_crypto_wipe(_powr, sizeof(_powr));
	mp_crypto_wipe(_powt, sizeof(_powt));
	mp_crypto_wipe(&_acc, sizeof(_acc));
	mp_crypto_wipe(&_sum, sizeof(_sum));
	mp_crypto_wipe(&_bb, sizeof(_bb));
	mp_crypto_wipe(&_A, sizeof(_A));
	mp_crypto_wipe(&_R, sizeof(_R));
	mp_crypto_bn_clean();
}

#ifdef MP_CRYPTO_ED25519_TEST_FAULT
/* Set by the host test. Runs after R||S is written and before the fault check. */
void (*mp_crypto_ed25519_test_fault)(uint8_t *sig);
#endif

static mp_bool_t _ed25519_verify_locked(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);
static void _ed25519_public_locked(const void *priv, void *pub);
static mp_ret_t _ed25519_import_locked(const void *seed32, void *priv);

#ifndef MP_CRYPTO_SCA
static mp_ret_t _ed25519_import_locked(const void *seed32, void *priv) {
	if(!seed32 || !priv)
		return(FALSE);
	memcpy(priv, seed32, MP_CRYPTO_ED25519_SEED);
	return(TRUE);
}
#endif

static mp_ret_t _ed25519_keypair_locked(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_ED25519_SEED)
		return(FALSE);
	if(_ed25519_import_locked(seed, priv) != TRUE)
		return(FALSE);
	_ed25519_public_locked(priv, pub);
	return(TRUE);
}


/**
 * @brief Private key and its public key
 *
 * @param[in] seed MP_CRYPTO_ED25519_SEED bytes
 * @param[in] seedlen Must be at least that
 * @param[out] priv MP_CRYPTO_ED25519_PRIV bytes. With MP_CRYPTO_SCA this is the masked layout, not the seed
 * @param[out] pub 32 bytes
 * @return FALSE when the seed is shorter, or when MP_CRYPTO_SCA has no mask entropy
 */
mp_ret_t mp_crypto_ed25519_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key;
	mp_ret_t ret;

	key = mp_crypto_lock();
	ret = _ed25519_keypair_locked(seed, seedlen, priv, pub);
	_wipe();
	mp_crypto_unlock(key);
	return(ret);
}

static void _ed25519_public_locked(const void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	memcpy(pub, (const uint8_t *)priv + _OFF_PK, MP_CRYPTO_ED25519_PUB);
	/* A is the public key. Sign and verify branch on it as public data. */
	mp_ct_public_mem(pub, MP_CRYPTO_ED25519_PUB);
#else
	_public_from(priv, pub, NULL);
#endif
}



/**
 * @brief Public key of a private key
 *
 * @param[in] priv MP_CRYPTO_ED25519_PRIV bytes
 * @param[out] pub 32 bytes
 */
void mp_crypto_ed25519_public(const void *priv, void *pub) {
	mp_crypto_lock_t key;

	key = mp_crypto_lock();
	_ed25519_public_locked(priv, pub);
	_wipe();
	mp_crypto_unlock(key);
}

#ifdef MP_CRYPTO_SCA
/* r + m*L fits in 288 bits: L < 2^253 and m < 2^32, so the sum is < 2^286. */
#define _BLIND_BITS 288

static void ge_scale_base(ge *o, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[32];
	fe lam, one;

	mp_crypto_mask_fill(rng, raw, 32);
	fe_from_bytes(lam, raw);
	fe_1(one);
	fe_cmov(lam, one, fe_is0(lam));
	memcpy(o, &_base, sizeof(ge));
	fe_mul(o->x, o->x, lam);
	fe_mul(o->y, o->y, lam);
	fe_mul(o->z, o->z, lam);
	fe_mul(o->t, o->t, lam);
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(lam, sizeof(lam));
	mp_crypto_wipe(one, sizeof(one));
}

/** Little-endian s + m*L. m == 0 is replaced by 1. */
static void sc_blind_le(uint8_t out[36], const uint8_t s[32], uint32_t m) {
	uint32_t ss[9], ll[8], prod[9];
	uint64_t c = 0;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	mp_crypto_bn_from_le(ss, 9, s, 32);
	mp_crypto_bn_from_le(ll, 8, _L, 32);
	for(i = 0; i < 8; i++) {
		uint64_t p = mp_ct_mul(m, ll[i]);

		c += p + ss[i];
		prod[i] = (uint32_t)c;
		c >>= 32;
	}
	prod[8] = (uint32_t)c;
	mp_crypto_bn_to_le(out, 36, prod, 9);
	mp_crypto_wipe(ss, sizeof(ss));
	mp_crypto_wipe(ll, sizeof(ll));
	mp_crypto_wipe(prod, sizeof(prod));
}

static void ge_scalarmult_bits(ge *r, const uint8_t *s, int bits, const ge *base) {
	int i;

	fe_0(_acc.x);
	fe_1(_acc.y);
	fe_1(_acc.z);
	fe_0(_acc.t);
	memcpy(&_bb, base, sizeof(ge));
	for(i = bits - 1; i >= 0; i--) {
		ge_double(&_acc, &_acc);
		ge_add(&_sum, &_acc, &_bb);
		ge_cmov(&_acc, &_sum, (s[i >> 3] >> (i & 7)) & 1);
		MP_CRYPTO_MASK_PROBE((uint32_t)_acc.x[0]);
		MP_CRYPTO_MASK_PROBE((uint32_t)_acc.z[0]);
	}
	memcpy(r, &_acc, sizeof(ge));
}

static void sc_mul_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b) {
	uint8_t z[32];

	memset(z, 0, sizeof(z));
	sc_muladd(out, a, b, z);
	mp_crypto_wipe(z, sizeof(z));
}

static void sc_add_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b) {
	uint32_t x[8], y[8], z[8], l[8];

	mp_crypto_bn_from_le(x, 8, a, 32);
	mp_crypto_bn_from_le(y, 8, b, 32);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_add_mod(z, x, y, l, 8);
	mp_crypto_bn_to_le(out, 32, z, 8);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(l, sizeof(l));
}

static void sc_sub_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b) {
	uint32_t x[8], y[8], z[8], l[8];

	mp_crypto_bn_from_le(x, 8, a, 32);
	mp_crypto_bn_from_le(y, 8, b, 32);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_sub_mod(z, x, y, l, 8);
	mp_crypto_bn_to_le(out, 32, z, 8);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(l, sizeof(l));
}

static void sc_mod_words(uint8_t out[32], const uint32_t *in, unsigned int words) {
	uint32_t l[8], r[8];

	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, in, (int)words, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
}

/** 2^(bits + MP_CRYPTO_MASK_WIDE_PAD) mod L. Public. */
static void sc_offset(uint8_t out[32], unsigned int bits) {
	uint32_t n[MP_CRYPTO_MASK_WIDE_MAX], l[8], r[8];
	unsigned int bit = bits + MP_CRYPTO_MASK_WIDE_PAD;
	unsigned int words = (bit >> 5) + 1u;

	memset(n, 0, sizeof(n));
	n[bit >> 5] = 1u << (bit & 31);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, n, (int)words, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
}

/**
 * Boolean shares of a value below 2^bits to additive shares mod L.
 * b2a_wide returns x = x0 + x1 - 2^(bits+PAD) over the integers, each share
 * below 2^(bits+PAD+1). 32*words must be at least bits+PAD+1, which the
 * word count here is. x ≡ (x0 mod L) + (x1 mod L) - (2^(bits+PAD) mod L)
 * (mod L). The offset is public and is subtracted from the first share, so
 * r0 + r1 ≡ x (mod L) and x itself is not formed. FALSE leaves r0 and r1
 * unwritten.
 */
static mp_ret_t sc_shares_mod(mp_crypto_mask_rng_t *rng, uint8_t r0[32], uint8_t r1[32], const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int bits) {
	uint32_t x0[MP_CRYPTO_MASK_WIDE_MAX], x1[MP_CRYPTO_MASK_WIDE_MAX];
	const uint32_t *src[2];
	uint8_t *dst[2], off[32];
	uint16_t perm[2];
	unsigned int words = (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) >> 5;
	unsigned int i;
	mp_ret_t ok;

	memset(x0, 0, sizeof(x0));
	memset(x1, 0, sizeof(x1));
	mp_crypto_bn_from_le(x0, (int)words, b0, nbytes);
	mp_crypto_bn_from_le(x1, (int)words, b1, nbytes);
	ok = mp_crypto_mask_b2a_wide(rng, x0, x1, bits, words);
	if(ok == TRUE) {
		src[0] = x0;
		src[1] = x1;
		dst[0] = r0;
		dst[1] = r1;
#if MP_CRYPTO_SCA_SHUFFLE
		mp_crypto_mask_shuffle(rng, perm, 2);
#else
		perm[0] = 0;
		perm[1] = 1;
#endif
		for(i = 0; i < 2; i++)
			sc_mod_words(dst[perm[i]], src[perm[i]], words);
		sc_offset(off, bits);
		sc_sub_mod(r0, r0, off);
		mp_crypto_wipe(off, sizeof(off));
	}
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	return(ok);
}

/** k*a0 and k*a1, in either order. k is public. */
static void sc_mul_shares(mp_crypto_mask_rng_t *rng, uint8_t p0[32], uint8_t p1[32], const uint8_t k[32], const uint8_t a0[32], const uint8_t a1[32]) {
	const uint8_t *a[2];
	uint8_t *p[2];
	uint16_t perm[2];
	unsigned int i;

	a[0] = a0;
	a[1] = a1;
	p[0] = p0;
	p[1] = p1;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, 2);
#else
	perm[0] = 0;
	perm[1] = 1;
	(void)rng;
#endif
	for(i = 0; i < 2; i++)
		sc_mul_mod(p[perm[i]], k, a[perm[i]]);
}

/**
 * s0*B + s1*B. The two ladders commute, so their order may be shuffled.
 * r is not _R or _A: those hold the two results across the second ladder,
 * which reuses _sum.
 */
static void ge_sum_base(ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[32], const uint8_t s1[32]) {
	const uint8_t *s[2];
	ge *slot[2];
	uint16_t perm[2];
	uint8_t blind[36];
	ge base;
	unsigned int i;

	s[0] = s0;
	s[1] = s1;
	slot[0] = &_R;
	slot[1] = &_A;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, 2);
#else
	perm[0] = 0;
	perm[1] = 1;
#endif
	for(i = 0; i < 2; i++) {
		ge_scale_base(&base, rng);
		sc_blind_le(blind, s[perm[i]], mp_crypto_mask_word(rng));
		ge_scalarmult_bits(slot[i], blind, _BLIND_BITS, &base);
	}
	ge_add(r, &_R, &_A);
	mp_crypto_wipe(blind, sizeof(blind));
	mp_crypto_wipe(&base, sizeof(base));
}
#endif

#ifdef MP_CRYPTO_SCA
static void b_refresh(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t s[2];

		s[0] = a[i];
		s[1] = b[i];
		mp_crypto_mask_refresh(rng, s);
		a[i] = (uint8_t)s[0];
		b[i] = (uint8_t)s[1];
	}
}

static void b_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *src, unsigned int n) {
	unsigned int i;

	mp_crypto_mask_fill(rng, b, n);
	for(i = 0; i < n; i++)
		a[i] = (uint8_t)(src[i] ^ b[i]);
	b_refresh(rng, a, b, n);
}

/** Fresh random in a register, and a compiler barrier, between two shares. */
static void _sca_scrub(mp_crypto_mask_rng_t *rng) {
	uint32_t z = mp_ct_barrier(mp_crypto_mask_word(rng));

	__asm__ volatile("" : "+r"(z) : : "memory");
}

/** a0 += r, a1 -= r mod L. r is uniform from 64 random bytes. */
static void _sca_refresh_a(mp_crypto_mask_rng_t *rng, uint8_t a0[32], uint8_t a1[32]) {
	uint8_t wide[64], r[32];

	mp_crypto_mask_fill(rng, wide, 64);
	sc_reduce(r, wide, 64);
	sc_add_mod(a0, a0, r);
	_sca_scrub(rng);
	sc_sub_mod(a1, a1, r);
	mp_crypto_wipe(wide, sizeof(wide));
	mp_crypto_wipe(r, sizeof(r));
}

/** prefix0 ^= m, prefix1 ^= m. */
static void _sca_refresh_p(mp_crypto_mask_rng_t *rng, uint8_t p0[32], uint8_t p1[32]) {
	uint8_t m[32];
	unsigned int i;

	mp_crypto_mask_fill(rng, m, 32);
	for(i = 0; i < 32; i++)
		p0[i] = (uint8_t)(p0[i] ^ m[i]);
	_sca_scrub(rng);
	for(i = 0; i < 32; i++)
		p1[i] = (uint8_t)(p1[i] ^ m[i]);
	mp_crypto_wipe(m, sizeof(m));
}

static void _sca_load(mp_crypto_mask_rng_t *rng, const uint8_t *sk, uint8_t a0[32], uint8_t a1[32], uint8_t p0[32], uint8_t p1[32], uint8_t pub[32]) {
	memcpy(a0, sk + _OFF_A0, 32);
	memcpy(p0, sk + _OFF_P0, 32);
	memcpy(pub, sk + _OFF_PK, MP_CRYPTO_ED25519_PUB);
	mp_ct_public_mem(pub, MP_CRYPTO_ED25519_PUB);
	_sca_scrub(rng);
	memcpy(a1, sk + _OFF_A1, 32);
	memcpy(p1, sk + _OFF_P1, 32);
}

/** One pass: both share 0s, then both share 1s. A is left as stored. */
static void _sca_commit(mp_crypto_mask_rng_t *rng, uint8_t *sk, const uint8_t a0[32], const uint8_t a1[32], const uint8_t p0[32], const uint8_t p1[32]) {
	memcpy(sk + _OFF_A0, a0, 32);
	memcpy(sk + _OFF_P0, p0, 32);
	_sca_scrub(rng);
	memcpy(sk + _OFF_A1, a1, 32);
	memcpy(sk + _OFF_P1, p1, 32);
}

/** Shares, then A. A is the public key. */
static void _sca_store(mp_crypto_mask_rng_t *rng, uint8_t *sk, const uint8_t a0[32], const uint8_t a1[32], const uint8_t p0[32], const uint8_t p1[32], const uint8_t pub[32]) {
	_sca_commit(rng, sk, a0, a1, p0, p1);
	memcpy(sk + _OFF_PK, pub, MP_CRYPTO_ED25519_PUB);
	mp_ct_public_mem(sk + _OFF_PK, MP_CRYPTO_ED25519_PUB);
}

static void _clamp_shares(uint8_t h0[32], uint8_t h1[32]) {
	h0[0] &= 248;
	h1[0] &= 248;
	h0[31] &= 63;
	h1[31] &= 63;
	h0[31] = (uint8_t)(h0[31] ^ 64);
}

static mp_ret_t _ed25519_import_locked(const void *seed32, void *priv) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha512_t msha;
	uint8_t b0[32], b1[32], h0[64], h1[64];
	uint8_t a0[32], a1[32], pub[32];
	mp_ret_t ok = FALSE;

	if(!seed32 || !priv)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	_ready_up();
	b_split(&rng, b0, b1, seed32, MP_CRYPTO_ED25519_SEED);
	mp_crypto_mask_sha512_init(&msha, 64);
	mp_crypto_mask_sha512_update(&msha, &rng, b0, b1, MP_CRYPTO_ED25519_SEED);
	mp_crypto_mask_sha512_final(&msha, &rng, h0, h1);
	_clamp_shares(h0, h1);
	/* Clamped a is below 2^255. B has order L, so (a mod L)*B = a*B. */
	if(sc_shares_mod(&rng, a0, a1, h0, h1, 32, 255) == TRUE) {
		mp_crypto_wipe(h0, 32);
		mp_crypto_wipe(h1, 32);
		_sca_refresh_p(&rng, h0 + 32, h1 + 32);
		ge_sum_base(&_acc, &rng, a0, a1);
		ge_encode(pub, &_acc);
		mp_ct_public_mem(pub, MP_CRYPTO_ED25519_PUB);
		_sca_store(&rng, priv, a0, a1, h0 + 32, h1 + 32, pub);
		ok = TRUE;
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(h0, sizeof(h0));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(&msha, sizeof(msha));
	mp_crypto_mask_stop(&rng);
	return(ok);
}
#endif

/**
 * @brief Seed to the stored private key
 *
 * @param[in] seed32 MP_CRYPTO_ED25519_SEED bytes
 * @param[out] priv MP_CRYPTO_ED25519_PRIV bytes
 * @return FALSE when a pointer is missing or MP_CRYPTO_SCA has no mask entropy. priv is not written on failure
 *
 * With MP_CRYPTO_SCA the seed is not stored. A caller that needs it keeps a copy.
 */
mp_ret_t mp_crypto_ed25519_priv_import(const void *seed32, void *priv) {
	mp_crypto_lock_t key;
	mp_ret_t ret;

	key = mp_crypto_lock();
	ret = _ed25519_import_locked(seed32, priv);
	_wipe();
	mp_crypto_unlock(key);
	return(ret);
}

/** 1 when the two ranges share a byte. n is the key size. */
static int _bytes_overlap(const void *a, const void *b, unsigned int n) {
	const uint8_t *x = a;
	const uint8_t *y = b;

	if(!x || !y)
		return(1);
	return(x < y + n && y < x + n);
}

static unsigned int _ed25519_sign_locked(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	uint8_t pub[32], h[64], k[32];
#ifndef MP_CRYPTO_SCA
	uint8_t prefix[32], s[32], r[32];
#endif
	mp_crypto_sha512_t sha;
	unsigned int ret = 0;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	int rng_on = 0;
	int have = 0;
	uint8_t a0[32], a1[32], p0[32], p1[32], f0[32], f1[32], r0[32], r1[32];
#endif

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	rng_on = 1;
	_ready_up();
	_sca_load(&rng, priv, a0, a1, f0, f1, pub);
	_sca_refresh_a(&rng, a0, a1);
	_sca_refresh_p(&rng, f0, f1);
	{
		uint8_t h0[64], h1[64];
		uint8_t b0[128], b1[128];
		mp_crypto_mask_sha512_t msha;

		/* Z || prefix || 0^64. The prefix shares are not recombined.
		 * The message starts at the next block. */
		mp_crypto_mask_fill(&rng, b0, 32);
		mp_crypto_mask_fill(&rng, b1, 32);
		memcpy(b0 + 32, f0, 32);
		memcpy(b1 + 32, f1, 32);
		mp_crypto_mask_fill(&rng, b0 + 64, 64);
		memcpy(b1 + 64, b0 + 64, 64);
		b_refresh(&rng, b0, b1, 128);
		mp_crypto_mask_sha512_init(&msha, 64);
		mp_crypto_mask_sha512_update(&msha, &rng, b0, b1, 128);
		if(len)
			mp_crypto_mask_sha512_update(&msha, &rng, (const uint8_t *)msg, NULL, len);
		mp_crypto_mask_sha512_final(&msha, &rng, h0, h1);
		/* The digest is 512 bits. r is not formed. */
		if(sc_shares_mod(&rng, r0, r1, h0, h1, 64, 512) == TRUE)
			have = 1;
		mp_crypto_wipe(h0, sizeof(h0));
		mp_crypto_wipe(h1, sizeof(h1));
		mp_crypto_wipe(b0, sizeof(b0));
		mp_crypto_wipe(b1, sizeof(b1));
		mp_crypto_wipe(&msha, sizeof(msha));
	}
	if(have) {
		uint32_t w;

		ge_sum_base(&_acc, &rng, r0, r1);
		ge_encode(sig, &_acc);
		/* R is published. k = H(R || A || M) is public. */
		mp_ct_public_mem(sig, 32);
		mp_crypto_sha512_init(&sha);
		mp_crypto_sha512_update(&sha, sig, 32);
		mp_crypto_sha512_update(&sha, pub, 32);
		if(len)
			mp_crypto_sha512_update(&sha, msg, len);
		mp_crypto_sha512_final(&sha, h);
		sc_reduce(k, h, 64);
		sc_mul_shares(&rng, p0, p1, k, a0, a1);
		w = (uint32_t)p0[0] | ((uint32_t)p0[1] << 8) | ((uint32_t)p0[2] << 16) | ((uint32_t)p0[3] << 24);
		MP_CRYPTO_MASK_PROBE(w);
		(void)w;
		/* r0, k*a0, r1, k*a1: neither r nor k*a is a standalone sum. */
		sc_add_mod(r0, r0, p0);
		sc_add_mod(r0, r0, r1);
		sc_add_mod(sig + 32, r0, p1);
		mp_ct_public_mem(sig + 32, 32);
		ret = MP_CRYPTO_ED25519_SIG;
	}
#else
	_public_from(priv, pub, prefix);
	mp_crypto_sha512(priv, 32, h);
	memcpy(s, h, 32);
	_clamp(s);
	mp_crypto_sha512_init(&sha);
	mp_crypto_sha512_update(&sha, prefix, 32);
	if(len)
		mp_crypto_sha512_update(&sha, msg, len);
	mp_crypto_sha512_final(&sha, h);
	sc_reduce(r, h, 64);
	ge_scalarmult(&_acc, r, &_base);
	ge_encode(sig, &_acc);
	mp_crypto_sha512_init(&sha);
	mp_crypto_sha512_update(&sha, sig, 32);
	mp_crypto_sha512_update(&sha, pub, 32);
	if(len)
		mp_crypto_sha512_update(&sha, msg, len);
	mp_crypto_sha512_final(&sha, h);
	sc_reduce(k, h, 64);
	sc_muladd(sig + 32, k, s, r);
	ret = MP_CRYPTO_ED25519_SIG;
#endif
#ifdef MP_CRYPTO_ED25519_TEST_FAULT
	if(ret == MP_CRYPTO_ED25519_SIG && mp_crypto_ed25519_test_fault)
		mp_crypto_ed25519_test_fault(sig);
#endif
#ifdef MP_CRYPTO_ED25519_VERIFY_SIGNED
	if(ret == MP_CRYPTO_ED25519_SIG && _ed25519_verify_locked(pub, msg, len, sig, MP_CRYPTO_ED25519_SIG) != YES) {
		mp_crypto_wipe(sig, MP_CRYPTO_ED25519_SIG);
		ret = 0;
	}
#endif
#ifdef MP_CRYPTO_SCA
	if(ret == MP_CRYPTO_ED25519_SIG)
		_sca_store(&rng, priv_out, a0, a1, f0, f1, pub);
#else
	if(ret == MP_CRYPTO_ED25519_SIG && priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_ED25519_PRIV);
#endif
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(&sha, sizeof(sha));
#ifndef MP_CRYPTO_SCA
	mp_crypto_wipe(prefix, sizeof(prefix));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(r, sizeof(r));
#else
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(f0, sizeof(f0));
	mp_crypto_wipe(f1, sizeof(f1));
	mp_crypto_wipe(r0, sizeof(r0));
	mp_crypto_wipe(r1, sizeof(r1));
	if(rng_on)
		mp_crypto_mask_stop(&rng);
#endif
	return(ret);
}



/**
 * @brief Sign
 *
 * @param[in,out] priv MP_CRYPTO_ED25519_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are written in one pass when the call succeeds. A caller that persists priv must persist a copy, not this live buffer. No entropy leaves it untouched
 * @param[in] msg The message, may be empty
 * @param[in] len Bytes of msg
 * @param[out] sig 64 bytes
 * @return 64, or 0 when priv or sig is missing, entropy is missing under MP_CRYPTO_SCA, or the fault check rejects it
 *
 * With MP_CRYPTO_SCA the signature is not the RFC 8032 deterministic one.
 * The nonce mixes a fresh 32-byte Z ahead of the prefix shares, in its own
 * block. a and the nonce digest stay in shares: s = r0 + r1 + k*a0 + k*a1,
 * and only s is opened. It still verifies.
 */
unsigned int mp_crypto_ed25519_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int ret;

	key = mp_crypto_lock();
	ret = _ed25519_sign_locked(priv, (void *)priv, msg, len, sig);
	_wipe();
	mp_crypto_unlock(key);
	return(ret);
}

/**
 * @brief Sign into a second key buffer
 *
 * @param[in] priv MP_CRYPTO_ED25519_PRIV bytes, not written
 * @param[out] priv_out Refreshed key. Without MP_CRYPTO_SCA, a copy of priv. Not written when the call returns 0
 * @param[in] msg The message, may be empty
 * @param[in] len Bytes of msg
 * @param[out] sig 64 bytes
 * @return As mp_crypto_ed25519_sign(). 0, and nothing written, when priv_out is missing or overlaps priv
 *
 * With MP_CRYPTO_SCA the refreshed shares go to priv_out. priv stays as it was.
 */
unsigned int mp_crypto_ed25519_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int ret;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_bytes_overlap(priv, priv_out, MP_CRYPTO_ED25519_PRIV))
		return(0);
	key = mp_crypto_lock();
	ret = _ed25519_sign_locked(priv, priv_out, msg, len, sig);
	_wipe();
	mp_crypto_unlock(key);
	return(ret);
}

static mp_bool_t _ed25519_verify_locked(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *in = sig;
	uint8_t h[64], k[32], left[32], right[32];
	mp_crypto_sha512_t sha;

	if(!pub || !sig || siglen != MP_CRYPTO_ED25519_SIG || (len && !msg))
		return(NO);
	if(!sc_lt_L(in + 32))
		return(NO);
	_ready_up();
	if(!ge_decode(&_A, pub) || !ge_decode(&_R, in))
		return(NO);
	mp_crypto_sha512_init(&sha);
	mp_crypto_sha512_update(&sha, in, 32);
	mp_crypto_sha512_update(&sha, pub, 32);
	if(len)
		mp_crypto_sha512_update(&sha, msg, len);
	mp_crypto_sha512_final(&sha, h);
	sc_reduce(k, h, 64);
	ge_scalarmult(&_acc, in + 32, &_base);
	ge_encode(left, &_acc);
	ge_scalarmult(&_acc, k, &_A);
	ge_add(&_acc, &_acc, &_R);
	ge_encode(right, &_acc);
	memset(h, 0, sizeof(h));
	memset(k, 0, sizeof(k));
	return(memcmp(left, right, 32) == 0 ? YES : NO);
}



/**
 * @brief Check a signature
 *
 * @param[in] pub 32 bytes
 * @param[in] msg The message
 * @param[in] len Bytes of msg
 * @param[in] sig 64 bytes
 * @param[in] siglen Must be 64
 * @return YES when it checks
 */
mp_bool_t mp_crypto_ed25519_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key;
	mp_bool_t ret;

	key = mp_crypto_lock();
	ret = _ed25519_verify_locked(pub, msg, len, sig, siglen);
	_wipe();
	mp_crypto_unlock(key);
	return(ret);
}

static unsigned int _ed25519_sign_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	static mp_bool_t said;

	if(!sig || (len && !msg))
		return(0);
#ifdef MP_ARCH_ED25519
	unsigned int n;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_ED25519) != YES)
		return(0);
#endif
	n = mp_arch_ed25519_sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig);
	if(!n && said == NO) {
		mp_printk("Ed25519: the accelerator refused the fuse");
		said = YES;
	}
	return(n);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(said == NO) {
		mp_printk("Ed25519: this build has no fuse");
		said = YES;
	}
	return(0);
#endif
}



/**
 * @brief Sign with a fuse slot
 *
 * A series that declares an Ed25519 accelerator provides
 * mp_arch_ed25519_sign_fuse(). wrapped is the blob that arch defines.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_ED25519
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_ED25519_SIG bytes
 * @return The signature size, or 0 when this series has no such accelerator
 */
unsigned int mp_crypto_ed25519_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int ret;

	key = mp_crypto_lock();
	ret = _ed25519_sign_fuse_locked(fuse, wrapped, wrappedlen, msg, len, sig);
	_wipe();
	mp_crypto_unlock(key);
	return(ret);
}


/**@}*/

#endif
