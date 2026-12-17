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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/mask.h>
#include "weierstrass.h"

/**
@defgroup mpCommonWeierstrass Weierstrass

@ingroup mpCommon

@brief Short Weierstrass arithmetic for NIST P-256, secp256k1, P-384, Brainpool and P-521

a is -3 unless the curve sets a. secp256k1 sets a = 0. Each Brainpool
curve stores its RFC 5639 a. Points are Jacobian. A public scalar multiplication is a fixed
ladder over the field octet string (double, mixed add, cmov) and one
inversion. P-256, P-384 and the Brainpool curves fill that string, so the ladder is curve->bits
steps. P-521 stores 521 bits in 66 octets, so the ladder is 528 steps and
the top seven bits of a canonical encoding are zero. Field and scalar
products are mp_crypto_bn_mul, so the 32x32 product is mp_ct_mul, then
mp_crypto_bn_mod. Brainpool primes use that same division. With MP_CRYPTO_SCA a secret scalar is not sent through
that ladder: it is added to a fresh multiple of n and the base is scaled
by a fresh field element. No mask entropy fails that entry and writes
nothing. Verification points stay on the public ladder.

P-521 is compiled only with ECDSA P-521. That raises the limb cap to 17.
The 34-word product then fills the bignum scratch exactly when RSA is absent.
Brainpool P-512 is compiled only with that ECDSA module and raises the
cap to 16 when P-521 is not built. A 32-word product fits the same scratch.

@{
*/

static const uint32_t _p256_p[8] = {
	0xffffffff, 0xffffffff, 0xffffffff, 0x00000000, 0x00000000, 0x00000000, 0x00000001, 0xffffffff,
};
static const uint32_t _p256_n[8] = {
	0xfc632551, 0xf3b9cac2, 0xa7179e84, 0xbce6faad, 0xffffffff, 0xffffffff, 0x00000000, 0xffffffff,
};
static const uint32_t _p256_b[8] = {
	0x27d2604b, 0x3bce3c3e, 0xcc53b0f6, 0x651d06b0, 0x769886bc, 0xb3ebbd55, 0xaa3a93e7, 0x5ac635d8,
};
static const uint32_t _p256_gx[8] = {
	0xd898c296, 0xf4a13945, 0x2deb33a0, 0x77037d81, 0x63a440f2, 0xf8bce6e5, 0xe12c4247, 0x6b17d1f2,
};
static const uint32_t _p256_gy[8] = {
	0x37bf51f5, 0xcbb64068, 0x6b315ece, 0x2bce3357, 0x7c0f9e16, 0x8ee7eb4a, 0xfe1a7f9b, 0x4fe342e2,
};
static const uint32_t _p384_p[12] = {
	0xffffffff, 0x00000000, 0x00000000, 0xffffffff, 0xfffffffe, 0xffffffff,
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
};
static const uint32_t _p384_n[12] = {
	0xccc52973, 0xecec196a, 0x48b0a77a, 0x581a0db2, 0xf4372ddf, 0xc7634d81,
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
};
static const uint32_t _p384_b[12] = {
	0xd3ec2aef, 0x2a85c8ed, 0x8a2ed19d, 0xc656398d, 0x5013875a, 0x0314088f,
	0xfe814112, 0x181d9c6e, 0xe3f82d19, 0x988e056b, 0xe23ee7e4, 0xb3312fa7,
};
static const uint32_t _p384_gx[12] = {
	0x72760ab7, 0x3a545e38, 0xbf55296c, 0x5502f25d, 0x82542a38, 0x59f741e0,
	0x8ba79b98, 0x6e1d3b62, 0xf320ad74, 0x8eb1c71e, 0xbe8b0537, 0xaa87ca22,
};
static const uint32_t _p384_gy[12] = {
	0x90ea0e5f, 0x7a431d7c, 0x1d7e819d, 0x0a60b1ce, 0xb5f0b8c0, 0xe9da3113,
	0x289a147c, 0xf8f41dbd, 0x9292dc29, 0x5d9e98bf, 0x96262c6f, 0x3617de4a,
};

static const mp_crypto_weierstrass_curve_t _curve_p256 = {
	_p256_p, _p256_n, _p256_b, _p256_gx, _p256_gy, 8, 256, 32, NULL,
};
static const mp_crypto_weierstrass_curve_t _curve_p384 = {
	_p384_p, _p384_n, _p384_b, _p384_gx, _p384_gy, 12, 384, 48, NULL,
};
/* SEC 2 secp256k1. a = 0, b = 7, cofactor 1. Eight limbs, little-endian. */
static const uint32_t _secp256k1_p[8] = {
	0xfffffc2f, 0xfffffffe, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
};
static const uint32_t _secp256k1_n[8] = {
	0xd0364141, 0xbfd25e8c, 0xaf48a03b, 0xbaaedce6, 0xfffffffe, 0xffffffff, 0xffffffff, 0xffffffff,
};
static const uint32_t _secp256k1_b[8] = {
	0x00000007, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
static const uint32_t _secp256k1_gx[8] = {
	0x16f81798, 0x59f2815b, 0x2dce28d9, 0x029bfcdb, 0xce870b07, 0x55a06295, 0xf9dcbbac, 0x79be667e,
};
static const uint32_t _secp256k1_gy[8] = {
	0xfb10d4b8, 0x9c47d08f, 0xa6855419, 0xfd17b448, 0x0e1108a8, 0x5da4fbfc, 0x26a3c465, 0x483ada77,
};
static const uint32_t _secp256k1_a[8] = {
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
static const mp_crypto_weierstrass_curve_t _curve_secp256k1 = {
	_secp256k1_p, _secp256k1_n, _secp256k1_b, _secp256k1_gx, _secp256k1_gy, 8, 256, 32, _secp256k1_a,
};
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
/* RFC 5639 brainpoolP256r1. a is not -3. Eight limbs, little-endian. */
static const uint32_t _brainpoolp256r1_p[8] = {
	0x1f6e5377, 0x2013481d, 0xd5262028, 0x6e3bf623, 0x9d838d72, 0x3e660a90, 0xa1eea9bc, 0xa9fb57db,
};
static const uint32_t _brainpoolp256r1_n[8] = {
	0x974856a7, 0x901e0e82, 0xb561a6f7, 0x8c397aa3, 0x9d838d71, 0x3e660a90, 0xa1eea9bc, 0xa9fb57db,
};
static const uint32_t _brainpoolp256r1_a[8] = {
	0xf330b5d9, 0xe94a4b44, 0x26dc5c6c, 0xfb8055c1, 0x417affe7, 0xeef67530, 0xfc2c3057, 0x7d5a0975,
};
static const uint32_t _brainpoolp256r1_b[8] = {
	0xff8c07b6, 0x6bccdc18, 0x5cf7e1ce, 0x95841629, 0xbbd77cbf, 0xf330b5d9, 0xe94a4b44, 0x26dc5c6c,
};
static const uint32_t _brainpoolp256r1_gx[8] = {
	0x9ace3262, 0x3a4453bd, 0xe3bd23c2, 0xb9de27e1, 0xfc81b7af, 0x2c4b482f, 0xcb7e57cb, 0x8bd2aeb9,
};
static const uint32_t _brainpoolp256r1_gy[8] = {
	0x2f046997, 0x5c1d54c7, 0x2ded8e54, 0xc2774513, 0x14611dc9, 0x97f8461a, 0xc3dac4fd, 0x547ef835,
};
static const mp_crypto_weierstrass_curve_t _curve_brainpoolp256r1 = {
	_brainpoolp256r1_p, _brainpoolp256r1_n, _brainpoolp256r1_b, _brainpoolp256r1_gx, _brainpoolp256r1_gy, 8, 256, 32, _brainpoolp256r1_a,
};
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
/* RFC 5639 brainpoolP384r1. Twelve limbs, little-endian. */
static const uint32_t _brainpoolp384r1_p[12] = {
	0x3107ec53, 0x87470013, 0x901d1a71, 0xacd3a729, 0x7fb71123, 0x12b1da19,
	0xed5456b4, 0x152f7109, 0x50e641df, 0x0f5d6f7e, 0xa3386d28, 0x8cb91e82,
};
static const uint32_t _brainpoolp384r1_n[12] = {
	0xe9046565, 0x3b883202, 0x6b7fc310, 0xcf3ab6af, 0xac0425a7, 0x1f166e6c,
	0xed5456b3, 0x152f7109, 0x50e641df, 0x0f5d6f7e, 0xa3386d28, 0x8cb91e82,
};
static const uint32_t _brainpoolp384r1_a[12] = {
	0x22ce2826, 0x04a8c7dd, 0x503ad4eb, 0x8aa5814a, 0xba91f90f, 0x139165ef,
	0x4fb22787, 0xc2bea28e, 0xce05afa0, 0x3c72080a, 0x3d8c150c, 0x7bc382c6,
};
static const uint32_t _brainpoolp384r1_b[12] = {
	0xfa504c11, 0x3ab78696, 0x95dbc994, 0x7cb43902, 0x3eeb62d5, 0x2e880ea5,
	0x07dcd2a6, 0x2fb77de1, 0x16f0447c, 0x8b39b554, 0x22ce2826, 0x04a8c7dd,
};
static const uint32_t _brainpoolp384r1_gx[12] = {
	0x47d4af1e, 0xef87b2e2, 0x36d646aa, 0xe826e034, 0x0cbd10e8, 0xdb7fcafe,
	0x7ef14fe3, 0x8847a3e7, 0xb7c13f6b, 0xa2a63a81, 0x68cf45ff, 0x1d1c64f0,
};
static const uint32_t _brainpoolp384r1_gy[12] = {
	0x263c5315, 0x42820341, 0x77918111, 0x0e464621, 0xf9912928, 0xe19c054f,
	0xfeec5864, 0x62b70b29, 0x95cfd552, 0x5cb1eb8e, 0x20f9c2a4, 0x8abe1d75,
};
static const mp_crypto_weierstrass_curve_t _curve_brainpoolp384r1 = {
	_brainpoolp384r1_p, _brainpoolp384r1_n, _brainpoolp384r1_b, _brainpoolp384r1_gx, _brainpoolp384r1_gy, 12, 384, 48, _brainpoolp384r1_a,
};
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
/* RFC 5639 brainpoolP512r1. Sixteen limbs, little-endian. */
static const uint32_t _brainpoolp512r1_p[16] = {
	0x583a48f3, 0x28aa6056, 0x2d82c685, 0x2881ff2f, 0xe6a380e6, 0xaecda12a, 0x9bc66842, 0x7d4d9b00,
	0x70330871, 0xd6639cca, 0xb3c9d20e, 0xcb308db3, 0x33c9fc07, 0x3fd4e6ae, 0xdbe9c48b, 0xaadd9db8,
};
static const uint32_t _brainpoolp512r1_n[16] = {
	0x9ca90069, 0xb5879682, 0x085ddadd, 0x1db1d381, 0x7fac1047, 0x41866119, 0x4ca92619, 0x553e5c41,
	0x70330870, 0xd6639cca, 0xb3c9d20e, 0xcb308db3, 0x33c9fc07, 0x3fd4e6ae, 0xdbe9c48b, 0xaadd9db8,
};
static const uint32_t _brainpoolp512r1_a[16] = {
	0x77fc94ca, 0xe7c1ac4d, 0x2bf2c7b9, 0x7f1117a7, 0x8b9ac8b5, 0x0a2ef1c9, 0xa8253aa1, 0x2ded5d5a,
	0xea9863bc, 0xa83441ca, 0x3df91610, 0x94cbdd8d, 0xac234cc5, 0xe2327145, 0x8b603b89, 0x7830a331,
};
static const uint32_t _brainpoolp512r1_b[16] = {
	0x8016f723, 0x2809bd63, 0x5ebae5dd, 0x984050b7, 0xdc083e67, 0x77fc94ca, 0xe7c1ac4d, 0x2bf2c7b9,
	0x7f1117a7, 0x8b9ac8b5, 0x0a2ef1c9, 0xa8253aa1, 0x2ded5d5a, 0xea9863bc, 0xa83441ca, 0x3df91610,
};
static const uint32_t _brainpoolp512r1_gx[16] = {
	0xbcb9f822, 0x8b352209, 0x406a5e68, 0x7c6d5047, 0x93b97d5f, 0x50d1687b, 0xe2d0d48d, 0xff3b1f78,
	0xf4d0098e, 0xb43b62ee, 0xb5d916c1, 0x85ed9f70, 0x9c4c6a93, 0x5a21322e, 0xd82ed964, 0x81aee4bd,
};
static const uint32_t _brainpoolp512r1_gy[16] = {
	0x3ad80892, 0x78cd1e0f, 0xa8f05406, 0xd1ca2b2f, 0x8a2763ae, 0x5bca4bd8, 0x4a5f485e, 0xb2dcde49,
	0x881f8111, 0xa000c55b, 0x24a57b1a, 0xf209f700, 0xcf7822fd, 0xc0eabfa9, 0x566332ec, 0x7dde385d,
};
static const mp_crypto_weierstrass_curve_t _curve_brainpoolp512r1 = {
	_brainpoolp512r1_p, _brainpoolp512r1_n, _brainpoolp512r1_b, _brainpoolp512r1_gx, _brainpoolp512r1_gy, 16, 512, 64, _brainpoolp512r1_a,
};
#endif
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521
static const uint32_t _p521_p[17] = {
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
	0x000001ff,
};
static const uint32_t _p521_n[17] = {
	0x91386409, 0xbb6fb71e, 0x899c47ae, 0x3bb5c9b8,
	0xf709a5d0, 0x7fcc0148, 0xbf2f966b, 0x51868783,
	0xfffffffa, 0xffffffff, 0xffffffff, 0xffffffff,
	0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
	0x000001ff,
};
static const uint32_t _p521_b[17] = {
	0x6b503f00, 0xef451fd4, 0x3d2c34f1, 0x3573df88,
	0x3bb1bf07, 0x1652c0bd, 0xec7e937b, 0x56193951,
	0x8ef109e1, 0xb8b48991, 0x99b315f3, 0xa2da725b,
	0xb68540ee, 0x929a21a0, 0x8e1c9a1f, 0x953eb961,
	0x00000051,
};
static const uint32_t _p521_gx[17] = {
	0xc2e5bd66, 0xf97e7e31, 0x856a429b, 0x3348b3c1,
	0xa2ffa8de, 0xfe1dc127, 0xefe75928, 0xa14b5e77,
	0x6b4d3dba, 0xf828af60, 0x053fb521, 0x9c648139,
	0x2395b442, 0x9e3ecb66, 0x0404e9cd, 0x858e06b7,
	0x000000c6,
};
static const uint32_t _p521_gy[17] = {
	0x9fd16650, 0x88be9476, 0xa272c240, 0x353c7086,
	0x3fad0761, 0xc550b901, 0x5ef42640, 0x97ee7299,
	0x273e662c, 0x17afbd17, 0x579b4468, 0x98f54449,
	0x2c7d1bd9, 0x5c8a5fb4, 0x9a3bc004, 0x39296a78,
	0x00000118,
};
static const mp_crypto_weierstrass_curve_t _curve_p521 = {
	_p521_p, _p521_n, _p521_b, _p521_gx, _p521_gy, 17, 521, 66, NULL,
};
#endif

typedef struct {
	uint32_t x[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t y[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t z[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t inf;
} wv_pt;

struct _weierstrass_ws {
	const mp_crypto_weierstrass_curve_t *cv;
	int n;
	uint32_t f[16][MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t prod[MP_CRYPTO_WEIERSTRASS_LIMBS * 2];
	wv_pt R, T, add, dbl, inf, q, base;
};
static struct _weierstrass_ws _weierstrass_ws[MP_CRYPTO_WEIERSTRASS_SLOTS];
MP_CRYPTO_POOL(_weierstrass_pool, MP_CRYPTO_WEIERSTRASS_SLOTS);

/* The static helpers name their slot ws. */
#define _wv_cv (ws->cv)
#define _wv_n (ws->n)
#define _wv_f (ws->f)
#define _wv_prod (ws->prod)
#define _wv_R (ws->R)
#define _wv_T (ws->T)
#define _wv_add (ws->add)
#define _wv_dbl (ws->dbl)
#define _wv_inf (ws->inf)
#define _wv_q (ws->q)
#define _wv_base (ws->base)

#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
static unsigned int _weierstrass_held_now;
static unsigned int _weierstrass_held_max;

static void _weierstrass_account_up(void) {
	unsigned int n, m;

	n = __atomic_add_fetch(&_weierstrass_held_now, 1u, __ATOMIC_RELAXED);
	m = __atomic_load_n(&_weierstrass_held_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_weierstrass_held_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void _weierstrass_account_down(void) {
	__atomic_sub_fetch(&_weierstrass_held_now, 1u, __ATOMIC_RELAXED);
}
#endif

static void wv_wipe(struct _weierstrass_ws *ws) {
	mp_crypto_wipe(_wv_f, sizeof(_wv_f));
	mp_crypto_wipe(_wv_prod, sizeof(_wv_prod));
	mp_crypto_wipe(&_wv_R, sizeof(_wv_R));
	mp_crypto_wipe(&_wv_T, sizeof(_wv_T));
	mp_crypto_wipe(&_wv_add, sizeof(_wv_add));
	mp_crypto_wipe(&_wv_dbl, sizeof(_wv_dbl));
	mp_crypto_wipe(&_wv_inf, sizeof(_wv_inf));
	mp_crypto_wipe(&_wv_q, sizeof(_wv_q));
	mp_crypto_wipe(&_wv_base, sizeof(_wv_base));
	_wv_cv = NULL;
	_wv_n = 0;
	mp_crypto_bn_clean();
}

static int wv_bind(struct _weierstrass_ws *ws, const mp_crypto_weierstrass_curve_t *c) {
	if(!c || !c->p || !c->n || !c->b || !c->gx || !c->gy)
		return(0);
	if(c->words < 1 || c->words > MP_CRYPTO_WEIERSTRASS_LIMBS)
		return(0);
	if(c->words > MP_CRYPTO_BN_MAX)
		return(0);
	/* The top limb may be short. P-521 is 66 octets and 521 bits in 17 words. */
	if(c->bytes <= ((c->words - 1) << 2) || c->bytes > (c->words << 2))
		return(0);
	if(c->bits <= ((c->bytes - 1) << 3) || c->bits > (c->bytes << 3))
		return(0);
	_wv_cv = c;
	_wv_n = c->words;
	return(1);
}

static int wv_overlap(const void *a, size_t na, const void *b, size_t nb) {
	const uint8_t *pa = a;
	const uint8_t *pb = b;

	if(!na || !nb || !a || !b)
		return(0);
	if(pa <= pb && pb < pa + na)
		return(1);
	if(pb <= pa && pa < pb + nb)
		return(1);
	return(0);
}

static uint32_t wv_is_zero(struct _weierstrass_ws *ws, const uint32_t *a) {
	uint32_t acc = 0;
	int i;

	for(i = 0; i < _wv_n; i++)
		acc |= a[i];
	return(mp_ct_is_zero(acc));
}

static uint32_t wv_eq(struct _weierstrass_ws *ws, const uint32_t *a, const uint32_t *b) {
	uint32_t d = 0;
	int i;

	for(i = 0; i < _wv_n; i++)
		d |= a[i] ^ b[i];
	return(mp_ct_is_zero(d));
}

static void wv_cmov(struct _weierstrass_ws *ws, uint32_t *dst, const uint32_t *src, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < _wv_n; i++)
		dst[i] = mp_ct_select(mask, src[i], dst[i]);
}

static void wv_fe_add(struct _weierstrass_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_add_mod(r, a, b, _wv_cv->p, _wv_n);
}

static void wv_fe_sub(struct _weierstrass_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_sub_mod(r, a, b, _wv_cv->p, _wv_n);
}

static void wv_fe_mul(struct _weierstrass_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_mul(_wv_prod, a, b, _wv_n);
	mp_crypto_bn_mod(r, _wv_prod, _wv_n + _wv_n, _wv_cv->p, _wv_n);
	mp_crypto_wipe(_wv_prod, sizeof(_wv_prod));
}

static void wv_fe_sqr(struct _weierstrass_ws *ws, uint32_t *r, const uint32_t *a) {
	wv_fe_mul(ws, r, a, a);
}

static void wv_pt_cmov(struct _weierstrass_ws *ws, wv_pt *d, const wv_pt *s, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);

	wv_cmov(ws, d->x, s->x, bit);
	wv_cmov(ws, d->y, s->y, bit);
	wv_cmov(ws, d->z, s->z, bit);
	d->inf = mp_ct_select(mask, s->inf, d->inf);
}

static void wv_pt_inf(wv_pt *p) {
	memset(p, 0, sizeof(*p));
	p->inf = 1;
}

static void wv_pt_set(struct _weierstrass_ws *ws, wv_pt *p, const uint32_t *x, const uint32_t *y) {
	memset(p, 0, sizeof(*p));
	mp_crypto_bn_copy(p->x, x, _wv_n);
	mp_crypto_bn_copy(p->y, y, _wv_n);
	p->z[0] = 1;
}

static void wv_pt_G(struct _weierstrass_ws *ws, wv_pt *p) {
	wv_pt_set(ws, p, _wv_cv->gx, _wv_cv->gy);
}

/* a = -3 when curve->a is NULL. Otherwise the slope is 3*X^2 + a*Z^4.
 * Output may alias the input. Infinity stays infinity. */
static void wv_pt_dbl(struct _weierstrass_ws *ws, wv_pt *r, const wv_pt *p) {
	wv_pt src = *p;

	wv_fe_sqr(ws, _wv_f[0], src.z);
	wv_fe_sqr(ws, _wv_f[1], src.y);
	wv_fe_mul(ws, _wv_f[2], src.x, _wv_f[1]);
	if(_wv_cv->a == NULL) {
		wv_fe_sub(ws, _wv_f[3], src.x, _wv_f[0]);
		wv_fe_add(ws, _wv_f[4], src.x, _wv_f[0]);
		wv_fe_mul(ws, _wv_f[3], _wv_f[3], _wv_f[4]);
		wv_fe_add(ws, _wv_f[4], _wv_f[3], _wv_f[3]);
		wv_fe_add(ws, _wv_f[3], _wv_f[4], _wv_f[3]);
	}
	else {
		wv_fe_sqr(ws, _wv_f[3], src.x);
		wv_fe_add(ws, _wv_f[4], _wv_f[3], _wv_f[3]);
		wv_fe_add(ws, _wv_f[3], _wv_f[4], _wv_f[3]);
		wv_fe_sqr(ws, _wv_f[4], _wv_f[0]);
		wv_fe_mul(ws, _wv_f[4], _wv_cv->a, _wv_f[4]);
		wv_fe_add(ws, _wv_f[3], _wv_f[3], _wv_f[4]);
	}
	wv_fe_add(ws, _wv_f[4], _wv_f[2], _wv_f[2]);
	wv_fe_add(ws, _wv_f[4], _wv_f[4], _wv_f[4]);
	wv_fe_add(ws, _wv_f[4], _wv_f[4], _wv_f[4]);
	wv_fe_sqr(ws, _wv_f[5], _wv_f[3]);
	wv_fe_sub(ws, r->x, _wv_f[5], _wv_f[4]);
	wv_fe_sqr(ws, _wv_f[5], _wv_f[1]);
	wv_fe_add(ws, _wv_f[5], _wv_f[5], _wv_f[5]);
	wv_fe_add(ws, _wv_f[5], _wv_f[5], _wv_f[5]);
	wv_fe_add(ws, _wv_f[5], _wv_f[5], _wv_f[5]);
	wv_fe_add(ws, _wv_f[6], _wv_f[2], _wv_f[2]);
	wv_fe_add(ws, _wv_f[6], _wv_f[6], _wv_f[6]);
	wv_fe_sub(ws, _wv_f[6], _wv_f[6], r->x);
	wv_fe_mul(ws, _wv_f[6], _wv_f[3], _wv_f[6]);
	wv_fe_sub(ws, r->y, _wv_f[6], _wv_f[5]);
	wv_fe_add(ws, _wv_f[6], src.y, src.z);
	wv_fe_sqr(ws, _wv_f[6], _wv_f[6]);
	wv_fe_sub(ws, _wv_f[6], _wv_f[6], _wv_f[1]);
	wv_fe_sub(ws, r->z, _wv_f[6], _wv_f[0]);
	r->inf = src.inf;
}

/* Jacobian p plus an affine q. q is never infinity. */
static void wv_pt_add(struct _weierstrass_ws *ws, wv_pt *r, const wv_pt *p, const wv_pt *q) {
	wv_pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero;

	src = *p;
	wv_fe_sqr(ws, _wv_f[0], src.z);
	wv_fe_mul(ws, _wv_f[1], src.z, _wv_f[0]);
	wv_fe_mul(ws, _wv_f[2], q->x, _wv_f[0]);
	wv_fe_mul(ws, _wv_f[3], q->y, _wv_f[1]);
	wv_fe_sub(ws, _wv_f[4], _wv_f[2], src.x);
	wv_fe_sub(ws, _wv_f[5], _wv_f[3], src.y);
	hzero = wv_is_zero(ws, _wv_f[4]);
	rzero = wv_is_zero(ws, _wv_f[5]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	wv_fe_sqr(ws, _wv_f[6], _wv_f[4]);
	wv_fe_add(ws, _wv_f[7], _wv_f[6], _wv_f[6]);
	wv_fe_add(ws, _wv_f[7], _wv_f[7], _wv_f[7]);
	wv_fe_mul(ws, _wv_f[8], _wv_f[4], _wv_f[7]);
	wv_fe_mul(ws, _wv_f[9], src.x, _wv_f[7]);
	wv_fe_add(ws, _wv_f[5], _wv_f[5], _wv_f[5]);
	wv_fe_sqr(ws, _wv_f[10], _wv_f[5]);
	wv_fe_sub(ws, _wv_f[10], _wv_f[10], _wv_f[8]);
	wv_fe_sub(ws, _wv_f[10], _wv_f[10], _wv_f[9]);
	wv_fe_sub(ws, _wv_add.x, _wv_f[10], _wv_f[9]);
	wv_fe_sub(ws, _wv_f[10], _wv_f[9], _wv_add.x);
	wv_fe_mul(ws, _wv_f[10], _wv_f[5], _wv_f[10]);
	wv_fe_mul(ws, _wv_f[11], src.y, _wv_f[8]);
	wv_fe_add(ws, _wv_f[11], _wv_f[11], _wv_f[11]);
	wv_fe_sub(ws, _wv_add.y, _wv_f[10], _wv_f[11]);
	wv_fe_add(ws, _wv_f[10], src.z, _wv_f[4]);
	wv_fe_sqr(ws, _wv_f[10], _wv_f[10]);
	wv_fe_sub(ws, _wv_f[10], _wv_f[10], _wv_f[0]);
	wv_fe_sub(ws, _wv_add.z, _wv_f[10], _wv_f[6]);
	_wv_add.inf = 0;
	wv_pt_dbl(ws, &_wv_dbl, &src);
	wv_pt_inf(&_wv_inf);
	wv_pt_set(ws, &_wv_q, q->x, q->y);
	wv_pt_cmov(ws, &_wv_add, &_wv_inf, inv_case);
	wv_pt_cmov(ws, &_wv_add, &_wv_dbl, dbl_case);
	wv_pt_cmov(ws, &_wv_add, &_wv_q, pzero);
	*r = _wv_add;
}

/* Jacobian plus Jacobian. q is not modified. */
static void wv_pt_add_jj(struct _weierstrass_ws *ws, wv_pt *r, const wv_pt *p, const wv_pt *q) {
	wv_pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero, qzero;

	src = *p;
	wv_fe_sqr(ws, _wv_f[0], src.z);
	wv_fe_sqr(ws, _wv_f[1], q->z);
	wv_fe_mul(ws, _wv_f[2], src.x, _wv_f[1]);
	wv_fe_mul(ws, _wv_f[3], q->x, _wv_f[0]);
	wv_fe_mul(ws, _wv_f[4], q->z, _wv_f[1]);
	wv_fe_mul(ws, _wv_f[4], src.y, _wv_f[4]);
	wv_fe_mul(ws, _wv_f[5], src.z, _wv_f[0]);
	wv_fe_mul(ws, _wv_f[5], q->y, _wv_f[5]);
	wv_fe_sub(ws, _wv_f[6], _wv_f[3], _wv_f[2]);
	wv_fe_sub(ws, _wv_f[7], _wv_f[5], _wv_f[4]);
	hzero = wv_is_zero(ws, _wv_f[6]);
	rzero = wv_is_zero(ws, _wv_f[7]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	qzero = q->inf & 1u;
	wv_fe_sqr(ws, _wv_f[8], _wv_f[6]);
	wv_fe_add(ws, _wv_f[8], _wv_f[8], _wv_f[8]);
	wv_fe_add(ws, _wv_f[8], _wv_f[8], _wv_f[8]);
	wv_fe_mul(ws, _wv_f[9], _wv_f[6], _wv_f[8]);
	wv_fe_mul(ws, _wv_f[11], _wv_f[2], _wv_f[8]);
	wv_fe_add(ws, _wv_f[10], _wv_f[7], _wv_f[7]);
	wv_fe_sqr(ws, _wv_f[12], _wv_f[10]);
	wv_fe_sub(ws, _wv_f[12], _wv_f[12], _wv_f[9]);
	wv_fe_sub(ws, _wv_f[12], _wv_f[12], _wv_f[11]);
	wv_fe_sub(ws, _wv_add.x, _wv_f[12], _wv_f[11]);
	wv_fe_sub(ws, _wv_f[12], _wv_f[11], _wv_add.x);
	wv_fe_mul(ws, _wv_f[12], _wv_f[10], _wv_f[12]);
	wv_fe_mul(ws, _wv_f[13], _wv_f[4], _wv_f[9]);
	wv_fe_add(ws, _wv_f[13], _wv_f[13], _wv_f[13]);
	wv_fe_sub(ws, _wv_add.y, _wv_f[12], _wv_f[13]);
	wv_fe_add(ws, _wv_f[14], src.z, q->z);
	wv_fe_sqr(ws, _wv_f[14], _wv_f[14]);
	wv_fe_sub(ws, _wv_f[14], _wv_f[14], _wv_f[0]);
	wv_fe_sub(ws, _wv_f[14], _wv_f[14], _wv_f[1]);
	wv_fe_mul(ws, _wv_add.z, _wv_f[14], _wv_f[6]);
	_wv_add.inf = 0;
	wv_pt_dbl(ws, &_wv_dbl, &src);
	wv_pt_inf(&_wv_inf);
	_wv_q = *q;
	wv_pt_cmov(ws, &_wv_add, &_wv_inf, inv_case);
	wv_pt_cmov(ws, &_wv_add, &_wv_dbl, dbl_case);
	wv_pt_cmov(ws, &_wv_add, &_wv_q, pzero);
	wv_pt_cmov(ws, &_wv_add, &src, qzero);
	*r = _wv_add;
}

static int wv_to_affine(struct _weierstrass_ws *ws, uint32_t *x, uint32_t *y, const wv_pt *p) {
	uint32_t zi[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t zuse[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t one[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t bad;

	bad = (p->inf & 1u) | wv_is_zero(ws, p->z);
	mp_crypto_bn_zero(one, _wv_n);
	one[0] = 1;
	mp_crypto_bn_copy(zuse, p->z, _wv_n);
	wv_cmov(ws, zuse, one, bad);
	mp_crypto_bn_zero(zi, _wv_n);
	if(mp_crypto_bn_modinv(zi, zuse, _wv_cv->p, _wv_n) != TRUE)
		bad = 1;
	wv_fe_sqr(ws, _wv_f[0], zi);
	wv_fe_mul(ws, x, p->x, _wv_f[0]);
	wv_fe_mul(ws, _wv_f[1], _wv_f[0], zi);
	wv_fe_mul(ws, y, p->y, _wv_f[1]);
	mp_crypto_wipe(zi, sizeof(zi));
	mp_crypto_wipe(zuse, sizeof(zuse));
	mp_crypto_wipe(one, sizeof(one));
	return((int)mp_ct_public(bad ^ 1u));
}

/* Field-sized integer, one subtract. These primes sit above 2^(bits-1). */
static void wv_reduce_once(struct _weierstrass_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *m) {
	uint32_t tmp[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t br = mp_crypto_bn_sub(tmp, a, m, _wv_n);

	mp_crypto_bn_copy(r, a, _wv_n);
	wv_cmov(ws, r, tmp, br ^ 1u);
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void wv_load_scalar(struct _weierstrass_ws *ws, uint32_t *dst, const uint8_t *k, unsigned int klen) {
	uint32_t wide[MP_CRYPTO_WEIERSTRASS_LIMBS * 2];
	unsigned int cap = (unsigned int)_wv_cv->bytes + (unsigned int)_wv_cv->bytes;

	mp_crypto_bn_zero(wide, _wv_n + _wv_n);
	mp_crypto_bn_zero(dst, _wv_n);
	if(klen > cap)
		klen = cap;
	mp_crypto_bn_from_be(wide, _wv_n + _wv_n, k, klen);
	/* One subtract is enough when the octet string is exactly bits long:
	 * the integer is below 2^bits and these orders sit above 2^(bits-1).
	 * P-521's 66 octets reach 2^528, which is more than twice the order. */
	if(klen > (unsigned int)_wv_cv->bytes || (_wv_cv->bytes << 3) != _wv_cv->bits)
		mp_crypto_bn_mod(dst, wide, _wv_n + _wv_n, _wv_cv->n, _wv_n);
	else
		wv_reduce_once(ws, dst, wide, _wv_cv->n);
	mp_crypto_wipe(wide, sizeof(wide));
}

static void wv_ladder(struct _weierstrass_ws *ws, wv_pt *r, const uint8_t *be, int nbits, const wv_pt *base) {
	int i;

	wv_pt_inf(&_wv_R);
	for(i = 0; i < nbits; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		wv_pt_dbl(ws, &_wv_R, &_wv_R);
		wv_pt_add(ws, &_wv_T, &_wv_R, base);
		wv_pt_cmov(ws, &_wv_R, &_wv_T, bit);
	}
	*r = _wv_R;
}

static int wv_export(struct _weierstrass_ws *ws, uint8_t *outx, uint8_t *outy, const wv_pt *p) {
	uint32_t x[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t y[MP_CRYPTO_WEIERSTRASS_LIMBS];
	int ok;

	ok = wv_to_affine(ws, x, y, p);
	if(ok) {
		mp_crypto_bn_to_be(outx, (unsigned int)_wv_cv->bytes, x, _wv_n);
		mp_crypto_bn_to_be(outy, (unsigned int)_wv_cv->bytes, y, _wv_n);
	}
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	return(ok);
}

/* 1 when a < m. One subtraction, every word. */
static uint32_t wv_below(struct _weierstrass_ws *ws, const uint32_t *a, const uint32_t *m) {
	uint32_t tmp[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t br = mp_crypto_bn_sub(tmp, a, m, _wv_n);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br);
}

static uint32_t wv_on_curve(struct _weierstrass_ws *ws, const uint32_t *x, const uint32_t *y) {
	wv_fe_sqr(ws, _wv_f[0], y);
	wv_fe_sqr(ws, _wv_f[1], x);
	wv_fe_mul(ws, _wv_f[1], _wv_f[1], x);
	if(_wv_cv->a == NULL) {
		wv_fe_add(ws, _wv_f[2], x, x);
		wv_fe_add(ws, _wv_f[2], _wv_f[2], x);
		wv_fe_sub(ws, _wv_f[1], _wv_f[1], _wv_f[2]);
	}
	else {
		wv_fe_mul(ws, _wv_f[2], _wv_cv->a, x);
		wv_fe_add(ws, _wv_f[1], _wv_f[1], _wv_f[2]);
	}
	wv_fe_add(ws, _wv_f[1], _wv_f[1], _wv_cv->b);
	return(wv_eq(ws, _wv_f[0], _wv_f[1]));
}

static mp_bool_t wv_affine_ok(struct _weierstrass_ws *ws, const mp_crypto_weierstrass_curve_t *curve, const uint8_t *x, const uint8_t *y) {
	uint32_t xl[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t yl[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t xr[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t yr[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t bad;

	if(!x || !y || !wv_bind(ws, curve))
		return(NO);
	mp_crypto_bn_from_be(xl, _wv_n, x, (unsigned int)curve->bytes);
	mp_crypto_bn_from_be(yl, _wv_n, y, (unsigned int)curve->bytes);
	/* Out of range is rejected even when the residue would lie on the curve. */
	bad = (wv_below(ws, xl, curve->p) ^ 1u) | (wv_below(ws, yl, curve->p) ^ 1u);
	wv_reduce_once(ws, xr, xl, curve->p);
	wv_reduce_once(ws, yr, yl, curve->p);
	bad |= wv_on_curve(ws, xr, yr) ^ 1u;
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	mp_crypto_wipe(xr, sizeof(xr));
	mp_crypto_wipe(yr, sizeof(yr));
	return(mp_ct_public(bad) ? NO : YES);
}

static int wv_load_point(struct _weierstrass_ws *ws, wv_pt *p, const uint8_t *x, const uint8_t *y) {
	uint32_t xl[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t yl[MP_CRYPTO_WEIERSTRASS_LIMBS];
	int ok;

	ok = wv_affine_ok(ws, _wv_cv, x, y) == YES;
	if(ok) {
		mp_crypto_bn_from_be(xl, _wv_n, x, (unsigned int)_wv_cv->bytes);
		mp_crypto_bn_from_be(yl, _wv_n, y, (unsigned int)_wv_cv->bytes);
		wv_pt_set(ws, p, xl, yl);
	}
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	return(ok);
}

/* klen is public. A longer buffer is refused before any limb is read. */
static int wv_klen_ok(struct _weierstrass_ws *ws, unsigned int klen) {
	unsigned int cap = (unsigned int)_wv_cv->bytes + (unsigned int)_wv_cv->bytes;

	return(klen <= cap);
}

static void wv_scalar_bytes(struct _weierstrass_ws *ws, uint8_t *be, const uint32_t *k) {
	mp_crypto_bn_to_be(be, (unsigned int)_wv_cv->bytes, k, _wv_n);
}

static mp_bool_t wv_mul_public(struct _weierstrass_ws *ws, const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k, unsigned int klen, const uint8_t *x, const uint8_t *y, uint8_t *outx, uint8_t *outy) {
	uint32_t sc[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint8_t be[MP_CRYPTO_WEIERSTRASS_LIMBS * 4];
	int ok = 0;

	if(!curve || !k || !x || !y || !outx || !outy || !wv_bind(ws, curve))
		return(NO);
	if(!wv_klen_ok(ws, klen))
		return(NO);
	if(wv_overlap(outx, (size_t)curve->bytes, x, (size_t)curve->bytes) || wv_overlap(outx, (size_t)curve->bytes, y, (size_t)curve->bytes))
		return(NO);
	if(wv_overlap(outy, (size_t)curve->bytes, x, (size_t)curve->bytes) || wv_overlap(outy, (size_t)curve->bytes, y, (size_t)curve->bytes))
		return(NO);
	if(wv_overlap(outx, (size_t)curve->bytes, k, klen) || wv_overlap(outy, (size_t)curve->bytes, k, klen))
		return(NO);
	if(!wv_load_point(ws, &_wv_base, x, y))
		return(NO);
	wv_load_scalar(ws, sc, k, klen);
	wv_scalar_bytes(ws, be, sc);
	wv_ladder(ws, &_wv_R, be, curve->bytes << 3, &_wv_base);
	ok = wv_export(ws, outx, outy, &_wv_R);
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(be, sizeof(be));
	return(ok ? YES : NO);
}

#ifdef MP_CRYPTO_SCA
/* k + m*n fits in bits+32 because k < n and m < 2^32, so the sum is < 2^32 * n. */
static void wv_blind_scalar(struct _weierstrass_ws *ws, uint8_t *be, int nbytes, const uint32_t *k, uint32_t m) {
	uint32_t wide[MP_CRYPTO_WEIERSTRASS_LIMBS + 2];
	uint64_t c = 0;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	mp_crypto_bn_zero(wide, _wv_n + 2);
	for(i = 0; i < _wv_n; i++) {
		uint64_t p = mp_ct_mul(m, _wv_cv->n[i]);

		c += p + k[i];
		wide[i] = (uint32_t)c;
		c >>= 32;
	}
	wide[_wv_n] = (uint32_t)c;
	mp_crypto_bn_to_be(be, (unsigned int)nbytes, wide, _wv_n + 1);
	mp_crypto_wipe(wide, sizeof(wide));
}

static void wv_scale(struct _weierstrass_ws *ws, wv_pt *p, const uint32_t *lam) {
	uint32_t l2[MP_CRYPTO_WEIERSTRASS_LIMBS];

	wv_fe_sqr(ws, l2, lam);
	wv_fe_mul(ws, p->x, p->x, l2);
	wv_fe_mul(ws, p->y, p->y, l2);
	wv_fe_mul(ws, p->y, p->y, lam);
	mp_crypto_bn_copy(p->z, lam, _wv_n);
	p->inf = 0;
	mp_crypto_wipe(l2, sizeof(l2));
}

static void wv_lambda(struct _weierstrass_ws *ws, uint32_t *lam, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[MP_CRYPTO_WEIERSTRASS_LIMBS * 4];
	uint32_t one[MP_CRYPTO_WEIERSTRASS_LIMBS];

	mp_crypto_mask_fill(rng, raw, (size_t)_wv_cv->bytes);
	mp_crypto_bn_from_be(lam, _wv_n, raw, (unsigned int)_wv_cv->bytes);
	if((_wv_cv->bytes << 3) != _wv_cv->bits) {
		uint32_t red[MP_CRYPTO_WEIERSTRASS_LIMBS];

		mp_crypto_bn_mod(red, lam, _wv_n, _wv_cv->p, _wv_n);
		mp_crypto_bn_copy(lam, red, _wv_n);
		mp_crypto_wipe(red, sizeof(red));
	}
	else
		wv_reduce_once(ws, lam, lam, _wv_cv->p);
	mp_crypto_bn_zero(one, _wv_n);
	one[0] = 1;
	wv_cmov(ws, lam, one, wv_is_zero(ws, lam));
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(one, sizeof(one));
}

static mp_bool_t wv_mul_secret(struct _weierstrass_ws *ws, const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k, unsigned int klen, const uint8_t *x, const uint8_t *y, uint8_t *outx, uint8_t *outy) {
	mp_crypto_mask_rng_t rng;
	uint32_t sc[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t lam[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint8_t be[MP_CRYPTO_WEIERSTRASS_LIMBS * 4 + 4];
	int nbytes;
	int ok = 0;
	int started = 0;

	if(!curve || !k || !x || !y || !outx || !outy || !wv_bind(ws, curve))
		return(NO);
	if(!wv_klen_ok(ws, klen))
		return(NO);
	if(wv_overlap(outx, (size_t)curve->bytes, x, (size_t)curve->bytes) || wv_overlap(outy, (size_t)curve->bytes, y, (size_t)curve->bytes))
		return(NO);
	if(wv_overlap(outx, (size_t)curve->bytes, k, klen) || wv_overlap(outy, (size_t)curve->bytes, k, klen))
		return(NO);
	if(!wv_load_point(ws, &_wv_base, x, y))
		return(NO);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	started = 1;
	wv_load_scalar(ws, sc, k, klen);
	wv_lambda(ws, lam, &rng);
	wv_scale(ws, &_wv_base, lam);
	nbytes = curve->bytes + 4;
	wv_blind_scalar(ws, be, nbytes, sc, mp_crypto_mask_word(&rng));
	wv_pt_inf(&_wv_R);
	{
		int i;

		for(i = 0; i < (curve->bytes << 3) + 32; i++) {
			uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

			wv_pt_dbl(ws, &_wv_R, &_wv_R);
			wv_pt_add_jj(ws, &_wv_T, &_wv_R, &_wv_base);
			wv_pt_cmov(ws, &_wv_R, &_wv_T, bit);
			MP_CRYPTO_MASK_PROBE(_wv_R.x[0]);
		}
	}
	ok = wv_export(ws, outx, outy, &_wv_R);
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(lam, sizeof(lam));
	mp_crypto_wipe(be, sizeof(be));
	if(started)
		mp_crypto_mask_stop(&rng);
	return(ok ? YES : NO);
}

/* One share of a scalar, already in 0..n-1. k + m*n on a freshly scaled generator. */
static void wv_share_ladder(struct _weierstrass_ws *ws, wv_pt *r, const uint32_t *k, mp_crypto_mask_rng_t *rng) {
	uint8_t be[MP_CRYPTO_WEIERSTRASS_LIMBS * 4 + 4];
	uint32_t lam[MP_CRYPTO_WEIERSTRASS_LIMBS];
	int nbytes = _wv_cv->bytes + 4;
	int i;

	wv_blind_scalar(ws, be, nbytes, k, mp_crypto_mask_word(rng));
	wv_lambda(ws, lam, rng);
	wv_pt_G(ws, &_wv_base);
	wv_scale(ws, &_wv_base, lam);
	wv_pt_inf(&_wv_R);
	for(i = 0; i < (_wv_cv->bytes << 3) + 32; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		wv_pt_dbl(ws, &_wv_R, &_wv_R);
		wv_pt_add_jj(ws, &_wv_T, &_wv_R, &_wv_base);
		wv_pt_cmov(ws, &_wv_R, &_wv_T, bit);
		MP_CRYPTO_MASK_PROBE(_wv_R.x[0]);
		MP_CRYPTO_MASK_PROBE(_wv_R.z[0]);
	}
	*r = _wv_R;
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(lam, sizeof(lam));
}

/* R = k0*G + k1*G. The ladders commute; the shuffle picks the order. */
static int wv_base_shares(struct _weierstrass_ws *ws, const mp_crypto_weierstrass_curve_t *curve, const uint32_t *k0, const uint32_t *k1, mp_crypto_mask_rng_t *rng, uint8_t *outx, uint8_t *outy) {
	wv_pt a, b, sum;
	const uint32_t *sc[2];
	wv_pt *dst[2];
	unsigned int ord0 = 0, ord1 = 1;
	int ok = 0;

	if(!curve || !k0 || !k1 || !rng || !outx || !outy || !wv_bind(ws, curve))
		return(0);
	sc[0] = k0;
	sc[1] = k1;
	dst[0] = &a;
	dst[1] = &b;
#if MP_CRYPTO_SCA_SHUFFLE
	{
		uint16_t perm[2];

		mp_crypto_mask_shuffle(rng, perm, 2);
		ord0 = perm[0];
		ord1 = perm[1];
	}
#endif
	wv_share_ladder(ws, dst[ord0], sc[ord0], rng);
	wv_share_ladder(ws, dst[ord1], sc[ord1], rng);
	wv_pt_add_jj(ws, &sum, &a, &b);
	ok = wv_export(ws, outx, outy, &sum);
	mp_crypto_wipe(&a, sizeof(a));
	mp_crypto_wipe(&b, sizeof(b));
	mp_crypto_wipe(&sum, sizeof(sum));
	return(ok);
}
#endif

static mp_bool_t wv_lincomb(struct _weierstrass_ws *ws, const mp_crypto_weierstrass_curve_t *curve, const uint8_t *u1, unsigned int u1len, const uint8_t *u2, unsigned int u2len, const uint8_t *qx, const uint8_t *qy, uint8_t *outx, uint8_t *outy) {
	uint32_t s1[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t s2[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint8_t b1[MP_CRYPTO_WEIERSTRASS_LIMBS * 4];
	uint8_t b2[MP_CRYPTO_WEIERSTRASS_LIMBS * 4];
	wv_pt gen, p1, p2;
	int ok = 0;

	if(!curve || !u1 || !u2 || !qx || !qy || !outx || !outy || !wv_bind(ws, curve))
		return(NO);
	if(!wv_klen_ok(ws, u1len) || !wv_klen_ok(ws, u2len))
		return(NO);
	if(!wv_load_point(ws, &_wv_base, qx, qy))
		return(NO);
	wv_load_scalar(ws, s1, u1, u1len);
	wv_load_scalar(ws, s2, u2, u2len);
	wv_scalar_bytes(ws, b1, s1);
	wv_scalar_bytes(ws, b2, s2);
	/* The mixed add keeps a copy in _wv_q, so the base must not be that static. */
	wv_pt_G(ws, &gen);
	wv_ladder(ws, &p1, b1, curve->bytes << 3, &gen);
	wv_ladder(ws, &p2, b2, curve->bytes << 3, &_wv_base);
	wv_pt_add_jj(ws, &_wv_R, &p1, &p2);
	ok = wv_export(ws, outx, outy, &_wv_R);
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(b2, sizeof(b2));
	mp_crypto_wipe(&gen, sizeof(gen));
	mp_crypto_wipe(&p1, sizeof(p1));
	mp_crypto_wipe(&p2, sizeof(p2));
	return(ok ? YES : NO);
}

const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_p256(void) {
	return(&_curve_p256);
}

const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_secp256k1(void) {
	return(&_curve_secp256k1);
}

const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_p384(void) {
	return(&_curve_p384);
}

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521
const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_p521(void) {
	return(&_curve_p521);
}
#endif

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_brainpoolp256r1(void) {
	return(&_curve_brainpoolp256r1);
}
#endif

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_brainpoolp384r1(void) {
	return(&_curve_brainpoolp384r1);
}
#endif

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_brainpoolp512r1(void) {
	return(&_curve_brainpoolp512r1);
}
#endif

void mp_crypto_weierstrass_base(const mp_crypto_weierstrass_curve_t *curve, uint8_t *x, uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	if(curve && x && y && wv_bind(ws, curve)) {
		mp_crypto_bn_to_be(x, (unsigned int)curve->bytes, curve->gx, curve->words);
		mp_crypto_bn_to_be(y, (unsigned int)curve->bytes, curve->gy, curve->words);
	}
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
}

mp_bool_t mp_crypto_weierstrass_affine_ok(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *x, const uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	ret = wv_affine_ok(ws, curve, x, y);
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_weierstrass_sec1_ok(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *buf, unsigned int len, unsigned int flags, uint8_t *x, uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	mp_bool_t ret = NO;
	unsigned int nbytes;
	unsigned int need;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	if(!curve || !buf || flags != MP_CRYPTO_WEIERSTRASS_PUB || !wv_bind(ws, curve))
		goto out;
	nbytes = (unsigned int)curve->bytes;
	need = 1u + nbytes + nbytes;
	/* 0x00 is the point at infinity. A public key is not that point. */
	if(len == 1 && buf[0] == 0x00)
		goto out;
	if(len != need || buf[0] != 0x04)
		goto out;
	ret = wv_affine_ok(ws, curve, buf + 1, buf + 1 + nbytes);
	if(ret == YES) {
		if(x)
			memcpy(x, buf + 1, nbytes);
		if(y)
			memcpy(y, buf + 1 + nbytes, nbytes);
	}
out:
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_weierstrass_scalar_ok(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	uint32_t limbs[MP_CRYPTO_WEIERSTRASS_LIMBS];
	uint32_t bad;
	mp_bool_t ret = NO;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	if(!curve || !k || !wv_bind(ws, curve))
		goto out;
	mp_crypto_bn_from_be(limbs, _wv_n, k, (unsigned int)curve->bytes);
	bad = wv_is_zero(ws, limbs) | (wv_below(ws, limbs, curve->n) ^ 1u);
	mp_crypto_wipe(limbs, sizeof(limbs));
	ret = mp_ct_public(bad) ? NO : YES;
out:
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_weierstrass_mul_public(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k, unsigned int klen, const uint8_t *x, const uint8_t *y, uint8_t *outx, uint8_t *outy) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	ret = wv_mul_public(ws, curve, k, klen, x, y, outx, outy);
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_weierstrass_mul_secret(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k, unsigned int klen, const uint8_t *x, const uint8_t *y, uint8_t *outx, uint8_t *outy) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
#ifdef MP_CRYPTO_SCA
	ret = wv_mul_secret(ws, curve, k, klen, x, y, outx, outy);
#else
	ret = wv_mul_public(ws, curve, k, klen, x, y, outx, outy);
#endif
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}

#ifdef MP_CRYPTO_SCA
mp_bool_t mp_crypto_weierstrass_base_shares(const mp_crypto_weierstrass_curve_t *curve, const uint32_t *k0, const uint32_t *k1, mp_crypto_mask_rng_t *rng, uint8_t *outx, uint8_t *outy) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	ret = wv_base_shares(ws, curve, k0, k1, rng, outx, outy) ? YES : NO;
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}
#endif

mp_bool_t mp_crypto_weierstrass_lincomb(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *u1, unsigned int u1len, const uint8_t *u2, unsigned int u2len, const uint8_t *qx, const uint8_t *qy, uint8_t *outx, uint8_t *outy) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _weierstrass_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_weierstrass_pool, &slot);
	ws = &_weierstrass_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_up();
#endif
	ret = wv_lincomb(ws, curve, u1, u1len, u2, u2len, qx, qy, outx, outy);
	wv_wipe(ws);
#ifdef MP_CRYPTO_WEIERSTRASS_ACCOUNT
	if(_weierstrass_pool_slots[slot].depth == 1)
		_weierstrass_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_weierstrass_pool, slot, key);
	return(ret);
}

/**@}*/

#endif
