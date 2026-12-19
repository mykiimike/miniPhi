/* miniPhi - RTOS, GPL-3.0-or-later */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_UOV

#include "uov.h"
#include <crypto/shake.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonUov UOV

@ingroup mpCommon

@{
*/

#define UOV_Q MP_CRYPTO_UOV_Q
#define UOV_N MP_CRYPTO_UOV_N
#define UOV_M MP_CRYPTO_UOV_M
#define UOV_V MP_CRYPTO_UOV_V
#define UOV_OM ((uint32_t)UOV_V * (uint32_t)UOV_M)
#define UOV_P3E ((uint32_t)UOV_M * ((uint32_t)UOV_M + 1u) / 2u * (uint32_t)UOV_M)

#if UOV_Q == 256
#define UOV_BITS 8u
#define UOV_REDUCE 0x1bu
#define UOV_OBYTES UOV_OM
#define UOV_NBYTES ((uint32_t)UOV_N)
#define UOV_VBYTES ((uint32_t)UOV_V)
#define UOV_MBYTES ((uint32_t)UOV_M)
#define UOV_P3BYTES UOV_P3E
#define UOV_TRIES 4u
#else
#define UOV_BITS 4u
#define UOV_REDUCE 0x3u
#define UOV_OBYTES (UOV_OM >> 1)
#define UOV_NBYTES ((uint32_t)UOV_N >> 1)
#define UOV_VBYTES ((uint32_t)UOV_V >> 1)
#define UOV_MBYTES ((uint32_t)UOV_M >> 1)
#define UOV_P3BYTES (UOV_P3E >> 1)
#define UOV_TRIES 12u
#endif

#ifdef MP_CRYPTO_SCA
#define UOV_NS 2u
typedef mp_crypto_mask_rng_t uov_rng_t;
#else
#define UOV_NS 1u
typedef struct { int unused; } uov_rng_t;
#endif

typedef char uov_pk_ok[(16u + UOV_P3BYTES) == MP_CRYPTO_UOV_PK ? 1 : -1];
typedef char uov_sig_ok[(UOV_NBYTES + 16u) == MP_CRYPTO_UOV_SIG ? 1 : -1];

#ifndef MP_CRYPTO_UOV_DETERMINISTIC
extern mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size);
#endif

typedef struct {
	uint8_t rk[176];
	uint8_t block[16];
	uint32_t idx;
	uint8_t at;
	uint8_t phase;
	uint8_t nib;
} uov_stream_t;

typedef struct {
	const uint8_t *p;
	uint32_t left;
	uint8_t phase;
	uint8_t nib;
} uov_reader_t;

typedef struct {
	uint8_t O[UOV_NS][UOV_OM];
	uint8_t sk[UOV_NS][32];
	uint8_t salt[UOV_NS][16];
	uint8_t pkseed[16];
	uov_stream_t st;
	union {
		struct {
			uint8_t p3[UOV_NS][UOV_P3E];
			uint8_t brow[UOV_NS][UOV_OM];
		} kg;
		struct {
			uint8_t A[UOV_NS][UOV_M * UOV_M];
			uint8_t p1v[UOV_NS][UOV_OM];
			uint8_t vine[UOV_NS][UOV_V];
			uint8_t x[UOV_NS][UOV_M];
			uint8_t y[UOV_NS][UOV_M];
			uint8_t t[UOV_NS][UOV_M];
			uint8_t s[UOV_NS][UOV_N];
			uint8_t cand[UOV_NS][UOV_N];
		} sg;
	} u;
} uov_ws_t;

MP_CRYPTO_POOL(uov_pool, MP_CRYPTO_UOV_SLOTS);
static uov_ws_t uov_slot[MP_CRYPTO_UOV_SLOTS];

static const uint8_t uov_sbox[256] = {
	0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
	0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
	0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
	0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
	0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
	0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
	0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
	0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
	0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
	0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
	0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
	0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
	0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
	0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
	0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
	0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
};

static uint8_t uov_xtime(uint8_t a) {
	return((uint8_t)((a << 1) ^ (uint8_t)((0u - (uint32_t)(a >> 7)) & 0x1bu)));
}

static void uov_aes_set(uint8_t rk[176], const uint8_t key[16]) {
	static const uint8_t rcon[10] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36 };
	unsigned int i;

	memcpy(rk, key, 16);
	for(i = 4; i < 44; i++) {
		uint8_t t0 = rk[4u * (i - 1u)];
		uint8_t t1 = rk[4u * (i - 1u) + 1u];
		uint8_t t2 = rk[4u * (i - 1u) + 2u];
		uint8_t t3 = rk[4u * (i - 1u) + 3u];

		if((i & 3u) == 0u) {
			uint8_t tmp = t0;

			t0 = (uint8_t)(uov_sbox[t1] ^ rcon[(i >> 2) - 1u]);
			t1 = uov_sbox[t2];
			t2 = uov_sbox[t3];
			t3 = uov_sbox[tmp];
		}
		rk[4u * i] = (uint8_t)(rk[4u * (i - 4u)] ^ t0);
		rk[4u * i + 1u] = (uint8_t)(rk[4u * (i - 4u) + 1u] ^ t1);
		rk[4u * i + 2u] = (uint8_t)(rk[4u * (i - 4u) + 2u] ^ t2);
		rk[4u * i + 3u] = (uint8_t)(rk[4u * (i - 4u) + 3u] ^ t3);
	}
}

static void uov_aes_enc(const uint8_t rk[176], uint8_t s[16]) {
	unsigned int r, c, i;

	for(i = 0; i < 16; i++)
		s[i] ^= rk[i];
	for(r = 1; r <= 10; r++) {
		uint8_t t[16];

		for(i = 0; i < 16; i++)
			t[i] = uov_sbox[s[i]];
		s[0] = t[0]; s[1] = t[5]; s[2] = t[10]; s[3] = t[15];
		s[4] = t[4]; s[5] = t[9]; s[6] = t[14]; s[7] = t[3];
		s[8] = t[8]; s[9] = t[13]; s[10] = t[2]; s[11] = t[7];
		s[12] = t[12]; s[13] = t[1]; s[14] = t[6]; s[15] = t[11];
		if(r < 10) {
			for(c = 0; c < 4; c++) {
				uint8_t a0 = s[4u * c];
				uint8_t a1 = s[4u * c + 1u];
				uint8_t a2 = s[4u * c + 2u];
				uint8_t a3 = s[4u * c + 3u];

				s[4u * c] = (uint8_t)(uov_xtime(a0) ^ uov_xtime(a1) ^ a1 ^ a2 ^ a3);
				s[4u * c + 1u] = (uint8_t)(a0 ^ uov_xtime(a1) ^ uov_xtime(a2) ^ a2 ^ a3);
				s[4u * c + 2u] = (uint8_t)(a0 ^ a1 ^ uov_xtime(a2) ^ uov_xtime(a3) ^ a3);
				s[4u * c + 3u] = (uint8_t)(uov_xtime(a0) ^ a0 ^ a1 ^ a2 ^ uov_xtime(a3));
			}
		}
		for(i = 0; i < 16; i++)
			s[i] ^= rk[16u * r + i];
	}
}

static uint8_t uov_gf_mul(uint8_t a, uint8_t b);

static int uov_primitives(void) {
	static const uint8_t expect[16] = {
		0x66, 0xe9, 0x4b, 0xd4, 0xef, 0x8a, 0x2c, 0x3b,
		0x88, 0x4c, 0xfa, 0x59, 0xca, 0x34, 0x2b, 0x2e
	};
	uint8_t rk[176];
	uint8_t b[16];

	memset(b, 0, 16);
	uov_aes_set(rk, b);
	uov_aes_enc(rk, b);
	mp_crypto_wipe(rk, sizeof(rk));
	if(memcmp(b, expect, 16) != 0)
		return(0);
#if UOV_Q == 256
	return(uov_gf_mul(0x57, 0x83) == 0xc1);
#else
	return(uov_gf_mul(2, 2) == 4 && uov_gf_mul(2, 8) == 3);
#endif
}

/* Field multiply. Arithmetic, no table. The caller passes public or secret values. */
static uint8_t uov_gf_mul(uint8_t a, uint8_t b) {
	uint8_t r = 0;
	unsigned int i;

	for(i = 0; i < UOV_BITS; i++) {
		uint32_t bit = (uint32_t)b & 1u;
		uint32_t hi;

		r = (uint8_t)(r ^ (uint8_t)mp_ct_select(mp_ct_mask(bit), a, 0));
		hi = ((uint32_t)a >> (UOV_BITS - 1u)) & 1u;
		a = (uint8_t)(((uint32_t)a << 1) ^ (uint32_t)mp_ct_select(mp_ct_mask(hi), UOV_REDUCE, 0));
		a = (uint8_t)(a & (uint8_t)((1u << UOV_BITS) - 1u));
		b = (uint8_t)(b >> 1);
	}
	return(r);
}

#ifndef MP_CRYPTO_SCA
static uint8_t uov_gf_inv(uint8_t a) {
	uint8_t p = uov_gf_mul(a, a);
	uint8_t acc = p;
	unsigned int i;

	for(i = 2; i < UOV_BITS; i++) {
		p = uov_gf_mul(p, p);
		acc = uov_gf_mul(acc, p);
	}
	return(acc);
}
#endif

static void uov_stream_init(uov_stream_t *st, const uint8_t key[16]) {
	uov_aes_set(st->rk, key);
	memset(st->block, 0, 16);
	st->idx = 0;
	st->at = 16;
	st->phase = 0;
	st->nib = 0;
}

static uint8_t uov_stream_byte(uov_stream_t *st) {
	if(st->at == 16) {
		uint8_t ctr[16];
		uint32_t n = st->idx;

		memset(ctr, 0, 12);
		ctr[12] = (uint8_t)(n >> 24);
		ctr[13] = (uint8_t)(n >> 16);
		ctr[14] = (uint8_t)(n >> 8);
		ctr[15] = (uint8_t)n;
		uov_aes_enc(st->rk, ctr);
		memcpy(st->block, ctr, 16);
		mp_crypto_wipe(ctr, sizeof(ctr));
		st->idx++;
		st->at = 0;
	}
	return(st->block[st->at++]);
}

static uint8_t uov_stream_fe(uov_stream_t *st) {
#if UOV_Q == 256
	return(uov_stream_byte(st));
#else
	if(st->phase == 0) {
		st->nib = uov_stream_byte(st);
		st->phase = 1;
		return((uint8_t)(st->nib & 0x0fu));
	}
	st->phase = 0;
	return((uint8_t)(st->nib >> 4));
#endif
}

static void uov_reader_init(uov_reader_t *rd, const uint8_t *p, uint32_t n) {
	rd->p = p;
	rd->left = n;
	rd->phase = 0;
	rd->nib = 0;
}

static uint8_t uov_reader_fe(uov_reader_t *rd) {
#if UOV_Q == 256
	if(rd->left == 0)
		return(0);
	rd->left--;
	return(*rd->p++);
#else
	if(rd->phase == 0) {
		if(rd->left == 0)
			return(0);
		rd->nib = *rd->p++;
		rd->left--;
		rd->phase = 1;
		return((uint8_t)(rd->nib & 0x0fu));
	}
	rd->phase = 0;
	return((uint8_t)(rd->nib >> 4));
#endif
}

static void uov_mul_ps(uint8_t z[UOV_NS], uint8_t pub, const uint8_t a[UOV_NS]) {
	unsigned int s;

	for(s = 0; s < UOV_NS; s++)
		z[s] = uov_gf_mul(pub, a[s]);
}

static void uov_mul_ss(uov_rng_t *rng, uint8_t z[UOV_NS], const uint8_t a[UOV_NS], const uint8_t b[UOV_NS]) {
#ifdef MP_CRYPTO_SCA
	uint8_t aa[2], bb[2], rr[2];
	unsigned int i, bit;

	aa[0] = a[0];
	aa[1] = a[1];
	bb[0] = b[0];
	bb[1] = b[1];
	rr[0] = 0;
	rr[1] = 0;
	for(i = 0; i < UOV_BITS; i++) {
		uint32_t yb[2];

		yb[0] = (uint32_t)bb[0] & 1u;
		yb[1] = (uint32_t)bb[1] & 1u;
		for(bit = 0; bit < UOV_BITS; bit++) {
			uint32_t xa[2], p[2];

			xa[0] = ((uint32_t)aa[0] >> bit) & 1u;
			xa[1] = ((uint32_t)aa[1] >> bit) & 1u;
			mp_crypto_mask_and(rng, p, xa, yb);
			rr[0] = (uint8_t)(rr[0] ^ (uint8_t)((p[0] & 1u) << bit));
			rr[1] = (uint8_t)(rr[1] ^ (uint8_t)((p[1] & 1u) << bit));
		}
		{
			uint8_t hi0 = (uint8_t)((aa[0] >> (UOV_BITS - 1u)) & 1u);
			uint8_t hi1 = (uint8_t)((aa[1] >> (UOV_BITS - 1u)) & 1u);
			uint8_t red0 = (uint8_t)((0u - (uint32_t)hi0) & UOV_REDUCE);
			uint8_t red1 = (uint8_t)((0u - (uint32_t)hi1) & UOV_REDUCE);

			aa[0] = (uint8_t)((((uint32_t)aa[0] << 1) ^ red0) & ((1u << UOV_BITS) - 1u));
			aa[1] = (uint8_t)((((uint32_t)aa[1] << 1) ^ red1) & ((1u << UOV_BITS) - 1u));
		}
		bb[0] = (uint8_t)(bb[0] >> 1);
		bb[1] = (uint8_t)(bb[1] >> 1);
	}
	z[0] = rr[0];
	z[1] = rr[1];
	mp_crypto_wipe(aa, sizeof(aa));
	mp_crypto_wipe(bb, sizeof(bb));
	mp_crypto_wipe(rr, sizeof(rr));
#else
	(void)rng;
	z[0] = uov_gf_mul(a[0], b[0]);
#endif
}

#ifdef MP_CRYPTO_SCA
static void uov_inv_ss(uov_rng_t *rng, uint8_t z[UOV_NS], const uint8_t a[UOV_NS]) {
	uint8_t p[UOV_NS], acc[UOV_NS];
	unsigned int i;

	uov_mul_ss(rng, p, a, a);
	memcpy(acc, p, UOV_NS);
	for(i = 2; i < UOV_BITS; i++) {
		uov_mul_ss(rng, p, p, p);
		uov_mul_ss(rng, acc, acc, p);
	}
	memcpy(z, acc, UOV_NS);
	mp_crypto_wipe(p, sizeof(p));
	mp_crypto_wipe(acc, sizeof(acc));
}
#endif

static void uov_xor_ss(uint8_t z[UOV_NS], const uint8_t a[UOV_NS]) {
	unsigned int s;

	for(s = 0; s < UOV_NS; s++)
		z[s] = (uint8_t)(z[s] ^ a[s]);
}

static uint32_t uov_p3_at(uint32_t a, uint32_t c, uint32_t eq) {
	uint32_t lo = a < c ? a : c;
	uint32_t hi = a < c ? c : a;
	uint32_t base = lo * (uint32_t)UOV_M - ((lo * (lo - 1u)) >> 1);

	return((base + (hi - lo)) * (uint32_t)UOV_M + eq);
}

#ifdef MP_CRYPTO_UOV_DETERMINISTIC
/* SHAKE-256 of a public prefix, then a secret, then a public tail.
 * out1 is NULL when the build is unmasked. */
static void uov_shake(uov_rng_t *rng,
		uint8_t *out0, uint8_t *out1, uint32_t outlen,
		const uint8_t *pub, unsigned int publen,
		const uint8_t *sec0, const uint8_t *sec1, unsigned int seclen,
		const uint8_t *tail, unsigned int taillen) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_keccak_t kc;

	(void)rng;
	mp_crypto_mask_keccak_init(&kc, 136, 0x1f);
	if(publen)
		mp_crypto_mask_keccak_absorb(&kc, rng, pub, NULL, publen);
	if(seclen)
		mp_crypto_mask_keccak_absorb(&kc, rng, sec0, sec1, seclen);
	if(taillen)
		mp_crypto_mask_keccak_absorb(&kc, rng, tail, NULL, taillen);
	mp_crypto_mask_keccak_squeeze(&kc, rng, out0, out1, outlen);
	mp_crypto_mask_keccak_wipe(&kc);
#else
	mp_crypto_shake256_t c;

	(void)rng;
	(void)out1;
	(void)sec1;
	mp_crypto_shake256_init(&c);
	if(publen)
		mp_crypto_shake256_absorb(&c, pub, publen);
	if(seclen)
		mp_crypto_shake256_absorb(&c, sec0, seclen);
	if(taillen)
		mp_crypto_shake256_absorb(&c, tail, taillen);
	mp_crypto_shake256_finalize(&c);
	mp_crypto_shake256_squeeze(&c, out0, (unsigned int)outlen);
	mp_crypto_wipe(&c, sizeof(c));
#endif
}
#endif

static void uov_open_pkseed(uov_ws_t *w, const uint8_t seed0[16], const uint8_t seed1[16]) {
	unsigned int i;

	for(i = 0; i < 16; i++)
		w->pkseed[i] = (uint8_t)(seed0[i] ^ seed1[i]);
	mp_ct_public_mem(w->pkseed, 16);
}

/* Expand seed_sk to seed_pk || O. seed_pk is opened. O stays shared. */
static void uov_expand_sk(uov_rng_t *rng, uov_ws_t *w) {
	uint8_t pk0[16], pk1[16];
	uint8_t b0[136], b1[136];
	uint32_t got = 0;
	uint32_t need = 16u + UOV_OBYTES;
	uint32_t opos = 0;

	memset(pk1, 0, 16);
	memset(b1, 0, sizeof(b1));
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_keccak_t kc;

		mp_crypto_mask_keccak_init(&kc, 136, 0x1f);
		mp_crypto_mask_keccak_absorb(&kc, rng, w->sk[0], w->sk[1], 32);
		while(got < need) {
			uint32_t n = need - got;
			uint32_t i;

			if(n > 136u)
				n = 136u;
			mp_crypto_mask_keccak_squeeze(&kc, rng, b0, b1, n);
			for(i = 0; i < n; i++) {
				if(got + i < 16u) {
					pk0[got + i] = b0[i];
					pk1[got + i] = b1[i];
				} else {
#if UOV_Q == 256
					w->O[0][opos] = b0[i];
					w->O[1][opos] = b1[i];
					opos++;
#else
					/* Low nibble is the earlier element. */
					w->O[0][opos] = (uint8_t)(b0[i] & 0x0fu);
					w->O[1][opos] = (uint8_t)(b1[i] & 0x0fu);
					opos++;
					w->O[0][opos] = (uint8_t)(b0[i] >> 4);
					w->O[1][opos] = (uint8_t)(b1[i] >> 4);
					opos++;
#endif
				}
			}
			got += n;
		}
		mp_crypto_mask_keccak_wipe(&kc);
	}
#else
	{
		mp_crypto_shake256_t c;

		(void)rng;
		mp_crypto_shake256_init(&c);
		mp_crypto_shake256_absorb(&c, w->sk[0], 32);
		mp_crypto_shake256_finalize(&c);
		while(got < need) {
			uint32_t n = need - got;
			uint32_t i;

			if(n > 136u)
				n = 136u;
			mp_crypto_shake256_squeeze(&c, b0, (unsigned int)n);
			for(i = 0; i < n; i++) {
				if(got + i < 16u) {
					pk0[got + i] = b0[i];
				} else {
#if UOV_Q == 256
					w->O[0][opos] = b0[i];
					opos++;
#else
					w->O[0][opos] = (uint8_t)(b0[i] & 0x0fu);
					opos++;
					w->O[0][opos] = (uint8_t)(b0[i] >> 4);
					opos++;
#endif
				}
			}
			got += n;
		}
		mp_crypto_wipe(&c, sizeof(c));
	}
#endif
	uov_open_pkseed(w, pk0, pk1);
	mp_crypto_wipe(pk0, sizeof(pk0));
	mp_crypto_wipe(pk1, sizeof(pk1));
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
}

/* P3 = Upper(O^T * (P1_upper * O + P2)), one oil column at a time.
 * P1 and P2 are regenerated from the public seed for each column. */
static void uov_build_p3(uov_rng_t *rng, uov_ws_t *w) {
	uint32_t c, r, k, a, eq;

	memset(w->u.kg.p3, 0, sizeof(w->u.kg.p3));
	for(c = 0; c < (uint32_t)UOV_M; c++) {
		memset(w->u.kg.brow, 0, sizeof(w->u.kg.brow));
		uov_stream_init(&w->st, w->pkseed);
		for(r = 0; r < (uint32_t)UOV_V; r++) {
			for(k = r; k < (uint32_t)UOV_V; k++) {
				uint8_t oc[UOV_NS];
				unsigned int s;

				for(s = 0; s < UOV_NS; s++)
					oc[s] = w->O[s][c * (uint32_t)UOV_V + k];
				for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
					uint8_t coeff = uov_stream_fe(&w->st);
					uint8_t prod[UOV_NS];
					uint8_t cur[UOV_NS];

					uov_mul_ps(prod, coeff, oc);
					for(s = 0; s < UOV_NS; s++)
						cur[s] = w->u.kg.brow[s][r * (uint32_t)UOV_M + eq];
					uov_xor_ss(cur, prod);
					for(s = 0; s < UOV_NS; s++)
						w->u.kg.brow[s][r * (uint32_t)UOV_M + eq] = cur[s];
				}
			}
		}
		for(r = 0; r < (uint32_t)UOV_V; r++) {
			for(k = 0; k < (uint32_t)UOV_M; k++) {
				for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
					uint8_t coeff = uov_stream_fe(&w->st);

					if(k == c)
						w->u.kg.brow[0][r * (uint32_t)UOV_M + eq] ^= coeff;
				}
			}
		}
		for(a = 0; a < (uint32_t)UOV_M; a++) {
			uint8_t acc[UOV_NS][UOV_M];

			memset(acc, 0, sizeof(acc));
			for(r = 0; r < (uint32_t)UOV_V; r++) {
				uint8_t oa[UOV_NS];
				unsigned int s;

				for(s = 0; s < UOV_NS; s++)
					oa[s] = w->O[s][a * (uint32_t)UOV_V + r];
				for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
					uint8_t br[UOV_NS];
					uint8_t prod[UOV_NS];

					for(s = 0; s < UOV_NS; s++)
						br[s] = w->u.kg.brow[s][r * (uint32_t)UOV_M + eq];
					uov_mul_ss(rng, prod, oa, br);
					for(s = 0; s < UOV_NS; s++)
						acc[s][eq] = (uint8_t)(acc[s][eq] ^ prod[s]);
				}
			}
			for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
				uint32_t at = uov_p3_at(a, c, eq);
				unsigned int s;

				for(s = 0; s < UOV_NS; s++)
					w->u.kg.p3[s][at] = (uint8_t)(w->u.kg.p3[s][at] ^ acc[s][eq]);
			}
		}
	}
}

static void uov_pack_p3(uov_ws_t *w, uint8_t *pk) {
	uint32_t i;
	uint8_t *out = pk + 16;

	memcpy(pk, w->pkseed, 16);
#if UOV_Q == 256
	for(i = 0; i < UOV_P3E; i++) {
#ifdef MP_CRYPTO_SCA
		out[i] = (uint8_t)(w->u.kg.p3[0][i] ^ w->u.kg.p3[1][i]);
#else
		out[i] = w->u.kg.p3[0][i];
#endif
	}
#else
	for(i = 0; i < UOV_P3BYTES; i++) {
		uint8_t lo, hi;

#ifdef MP_CRYPTO_SCA
		lo = (uint8_t)((w->u.kg.p3[0][i << 1] ^ w->u.kg.p3[1][i << 1]) & 0x0fu);
		hi = (uint8_t)((w->u.kg.p3[0][(i << 1) + 1u] ^ w->u.kg.p3[1][(i << 1) + 1u]) & 0x0fu);
#else
		lo = (uint8_t)(w->u.kg.p3[0][i << 1] & 0x0fu);
		hi = (uint8_t)(w->u.kg.p3[0][(i << 1) + 1u] & 0x0fu);
#endif
		out[i] = (uint8_t)(lo | (uint8_t)(hi << 4));
	}
#endif
	mp_ct_public_mem(pk, MP_CRYPTO_UOV_PK);
}

static void uov_unpack_elems(uint8_t *dst, const uint8_t *src, uint32_t nelem) {
	uint32_t i;

#if UOV_Q == 256
	memcpy(dst, src, nelem);
#else
	for(i = 0; i < nelem; i++) {
		uint8_t b = src[i >> 1];

		dst[i] = (i & 1u) ? (uint8_t)(b >> 4) : (uint8_t)(b & 0x0fu);
	}
#endif
	(void)i;
}

static void uov_pack_elems(uint8_t *dst, const uint8_t *src, uint32_t nelem) {
	uint32_t i;

#if UOV_Q == 256
	memcpy(dst, src, nelem);
#else
	for(i = 0; i < (nelem >> 1); i++)
		dst[i] = (uint8_t)((src[i << 1] & 0x0fu) | (uint8_t)((src[(i << 1) + 1u] & 0x0fu) << 4));
#endif
	(void)i;
}

/* One linear system from a vinegar vector. y becomes the oil solution.
 * *ok is 1 when every pivot was nonzero (plain), or shares of all ones (SCA). */
static void uov_solve(uov_rng_t *rng, uov_ws_t *w, uint32_t ok[2]) {
	uint32_t k, r, c;
#ifdef MP_CRYPTO_SCA
	uint32_t good[2];

	good[0] = 0xffffffffu;
	good[1] = 0;
	for(k = 0; k < (uint32_t)UOV_M; k++) {
		uint32_t found[2];
		uint8_t piv[2];

		found[0] = 0;
		found[1] = 0;
		piv[0] = 0;
		piv[1] = 0;
		for(r = k; r < (uint32_t)UOV_M; r++) {
			uint32_t elem[2], nz[2], notf[2], take[2];
			uint8_t e0 = w->u.sg.A[0][k * (uint32_t)UOV_M + r];
			uint8_t e1 = w->u.sg.A[1][k * (uint32_t)UOV_M + r];

			elem[0] = e0;
			elem[1] = e1;
			mp_crypto_mask_nz_mask(rng, nz, elem);
			notf[0] = found[0] ^ 0xffffffffu;
			notf[1] = found[1];
			mp_crypto_mask_and(rng, take, notf, nz);
			for(c = 0; c < (uint32_t)UOV_M; c++) {
				uint32_t aa[2], bb[2], na[2], nb[2];
				uint8_t *pa0 = &w->u.sg.A[0][c * (uint32_t)UOV_M + k];
				uint8_t *pa1 = &w->u.sg.A[1][c * (uint32_t)UOV_M + k];
				uint8_t *pb0 = &w->u.sg.A[0][c * (uint32_t)UOV_M + r];
				uint8_t *pb1 = &w->u.sg.A[1][c * (uint32_t)UOV_M + r];

				aa[0] = *pa0; aa[1] = *pa1;
				bb[0] = *pb0; bb[1] = *pb1;
				mp_crypto_mask_select(rng, na, take, bb, aa);
				mp_crypto_mask_select(rng, nb, take, aa, bb);
				*pa0 = (uint8_t)na[0]; *pa1 = (uint8_t)na[1];
				*pb0 = (uint8_t)nb[0]; *pb1 = (uint8_t)nb[1];
			}
			{
				uint32_t aa[2], bb[2], na[2], nb[2];

				aa[0] = w->u.sg.y[0][k]; aa[1] = w->u.sg.y[1][k];
				bb[0] = w->u.sg.y[0][r]; bb[1] = w->u.sg.y[1][r];
				mp_crypto_mask_select(rng, na, take, bb, aa);
				mp_crypto_mask_select(rng, nb, take, aa, bb);
				w->u.sg.y[0][k] = (uint8_t)na[0];
				w->u.sg.y[1][k] = (uint8_t)na[1];
				w->u.sg.y[0][r] = (uint8_t)nb[0];
				w->u.sg.y[1][r] = (uint8_t)nb[1];
			}
			{
				uint32_t pv[2];

				pv[0] = piv[0];
				pv[1] = piv[1];
				mp_crypto_mask_select(rng, pv, take, elem, pv);
				piv[0] = (uint8_t)pv[0];
				piv[1] = (uint8_t)pv[1];
			}
			mp_crypto_mask_or(rng, found, found, take);
		}
		mp_crypto_mask_and(rng, good, good, found);
		{
			uint8_t inv[2];

			uov_inv_ss(rng, inv, piv);
			for(c = 0; c < (uint32_t)UOV_M; c++) {
				uint8_t cur[2], prod[2];

				cur[0] = w->u.sg.A[0][c * (uint32_t)UOV_M + k];
				cur[1] = w->u.sg.A[1][c * (uint32_t)UOV_M + k];
				uov_mul_ss(rng, prod, cur, inv);
				w->u.sg.A[0][c * (uint32_t)UOV_M + k] = prod[0];
				w->u.sg.A[1][c * (uint32_t)UOV_M + k] = prod[1];
			}
			{
				uint8_t cur[2], prod[2];

				cur[0] = w->u.sg.y[0][k];
				cur[1] = w->u.sg.y[1][k];
				uov_mul_ss(rng, prod, cur, inv);
				w->u.sg.y[0][k] = prod[0];
				w->u.sg.y[1][k] = prod[1];
			}
			mp_crypto_wipe(inv, sizeof(inv));
		}
		for(r = 0; r < (uint32_t)UOV_M; r++) {
			uint32_t skip = mp_ct_mask((uint32_t)(r == k));
			uint8_t fac[2];

			fac[0] = w->u.sg.A[0][k * (uint32_t)UOV_M + r];
			fac[1] = w->u.sg.A[1][k * (uint32_t)UOV_M + r];
			for(c = 0; c < (uint32_t)UOV_M; c++) {
				uint8_t pivrow[2], cur[2], prod[2];

				pivrow[0] = w->u.sg.A[0][c * (uint32_t)UOV_M + k];
				pivrow[1] = w->u.sg.A[1][c * (uint32_t)UOV_M + k];
				cur[0] = w->u.sg.A[0][c * (uint32_t)UOV_M + r];
				cur[1] = w->u.sg.A[1][c * (uint32_t)UOV_M + r];
				uov_mul_ss(rng, prod, pivrow, fac);
				cur[0] = (uint8_t)(cur[0] ^ prod[0]);
				cur[1] = (uint8_t)(cur[1] ^ prod[1]);
				w->u.sg.A[0][c * (uint32_t)UOV_M + r] = (uint8_t)mp_ct_select(skip,
					w->u.sg.A[0][c * (uint32_t)UOV_M + r], cur[0]);
				w->u.sg.A[1][c * (uint32_t)UOV_M + r] = (uint8_t)mp_ct_select(skip,
					w->u.sg.A[1][c * (uint32_t)UOV_M + r], cur[1]);
			}
			{
				uint8_t pivy[2], cur[2], prod[2];

				pivy[0] = w->u.sg.y[0][k];
				pivy[1] = w->u.sg.y[1][k];
				cur[0] = w->u.sg.y[0][r];
				cur[1] = w->u.sg.y[1][r];
				uov_mul_ss(rng, prod, pivy, fac);
				cur[0] = (uint8_t)(cur[0] ^ prod[0]);
				cur[1] = (uint8_t)(cur[1] ^ prod[1]);
				w->u.sg.y[0][r] = (uint8_t)mp_ct_select(skip, w->u.sg.y[0][r], cur[0]);
				w->u.sg.y[1][r] = (uint8_t)mp_ct_select(skip, w->u.sg.y[1][r], cur[1]);
			}
		}
		mp_crypto_wipe(piv, sizeof(piv));
	}
	ok[0] = good[0];
	ok[1] = good[1];
#else
	uint32_t good = 1;

	(void)rng;
	for(k = 0; k < (uint32_t)UOV_M; k++) {
		uint32_t found = 0;
		uint8_t piv = 0;

		for(r = k; r < (uint32_t)UOV_M; r++) {
			uint8_t e = w->u.sg.A[0][k * (uint32_t)UOV_M + r];
			uint32_t nz = mp_ct_is_zero(e) ^ 1u;
			uint32_t take = nz & (found ^ 1u);
			uint32_t m = mp_ct_mask(take);

			for(c = 0; c < (uint32_t)UOV_M; c++) {
				uint8_t *pa = &w->u.sg.A[0][c * (uint32_t)UOV_M + k];
				uint8_t *pb = &w->u.sg.A[0][c * (uint32_t)UOV_M + r];
				uint8_t x = *pa, y = *pb;

				*pa = (uint8_t)mp_ct_select(m, y, x);
				*pb = (uint8_t)mp_ct_select(m, x, y);
			}
			{
				uint8_t x = w->u.sg.y[0][k], y = w->u.sg.y[0][r];

				w->u.sg.y[0][k] = (uint8_t)mp_ct_select(m, y, x);
				w->u.sg.y[0][r] = (uint8_t)mp_ct_select(m, x, y);
			}
			piv = (uint8_t)mp_ct_select(m, e, piv);
			found |= take;
		}
		good &= found;
		{
			uint8_t inv = uov_gf_inv(piv);

			for(c = 0; c < (uint32_t)UOV_M; c++)
				w->u.sg.A[0][c * (uint32_t)UOV_M + k] = uov_gf_mul(w->u.sg.A[0][c * (uint32_t)UOV_M + k], inv);
			w->u.sg.y[0][k] = uov_gf_mul(w->u.sg.y[0][k], inv);
		}
		for(r = 0; r < (uint32_t)UOV_M; r++) {
			uint32_t skip = mp_ct_mask((uint32_t)(r == k));
			uint8_t fac = w->u.sg.A[0][k * (uint32_t)UOV_M + r];

			for(c = 0; c < (uint32_t)UOV_M; c++) {
				uint8_t mixed = (uint8_t)(w->u.sg.A[0][c * (uint32_t)UOV_M + r] ^
					uov_gf_mul(w->u.sg.A[0][c * (uint32_t)UOV_M + k], fac));

				w->u.sg.A[0][c * (uint32_t)UOV_M + r] = (uint8_t)mp_ct_select(skip,
					w->u.sg.A[0][c * (uint32_t)UOV_M + r], mixed);
			}
			{
				uint8_t mixed = (uint8_t)(w->u.sg.y[0][r] ^ uov_gf_mul(w->u.sg.y[0][k], fac));

				w->u.sg.y[0][r] = (uint8_t)mp_ct_select(skip, w->u.sg.y[0][r], mixed);
			}
		}
	}
	ok[0] = good;
	ok[1] = 0;
#endif
}

static void uov_form(uov_rng_t *rng, uov_ws_t *w) {
	uint32_t r, k, c, eq;

	memset(w->u.sg.p1v, 0, sizeof(w->u.sg.p1v));
	memset(w->u.sg.y, 0, sizeof(w->u.sg.y));
	uov_stream_init(&w->st, w->pkseed);
	for(r = 0; r < (uint32_t)UOV_V; r++) {
		for(k = r; k < (uint32_t)UOV_V; k++) {
			uint8_t vr[UOV_NS], vk[UOV_NS], vv[UOV_NS];
			unsigned int s;

			for(s = 0; s < UOV_NS; s++) {
				vr[s] = w->u.sg.vine[s][r];
				vk[s] = w->u.sg.vine[s][k];
			}
			uov_mul_ss(rng, vv, vr, vk);
			for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
				uint8_t coeff = uov_stream_fe(&w->st);
				uint8_t prod[UOV_NS];
				uint8_t cur[UOV_NS];

				uov_mul_ps(prod, coeff, vv);
				for(s = 0; s < UOV_NS; s++)
					cur[s] = w->u.sg.y[s][eq];
				uov_xor_ss(cur, prod);
				for(s = 0; s < UOV_NS; s++)
					w->u.sg.y[s][eq] = cur[s];
				if(k == r)
					continue;
				uov_mul_ps(prod, coeff, vk);
				for(s = 0; s < UOV_NS; s++)
					cur[s] = w->u.sg.p1v[s][r * (uint32_t)UOV_M + eq];
				uov_xor_ss(cur, prod);
				for(s = 0; s < UOV_NS; s++)
					w->u.sg.p1v[s][r * (uint32_t)UOV_M + eq] = cur[s];
				uov_mul_ps(prod, coeff, vr);
				for(s = 0; s < UOV_NS; s++)
					cur[s] = w->u.sg.p1v[s][k * (uint32_t)UOV_M + eq];
				uov_xor_ss(cur, prod);
				for(s = 0; s < UOV_NS; s++)
					w->u.sg.p1v[s][k * (uint32_t)UOV_M + eq] = cur[s];
			}
		}
	}
	memset(w->u.sg.A, 0, sizeof(w->u.sg.A));
	for(r = 0; r < (uint32_t)UOV_V; r++) {
		for(c = 0; c < (uint32_t)UOV_M; c++) {
			uint8_t vr[UOV_NS];
			unsigned int s;

			for(s = 0; s < UOV_NS; s++)
				vr[s] = w->u.sg.vine[s][r];
			for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
				uint8_t coeff = uov_stream_fe(&w->st);
				uint8_t prod[UOV_NS];
				uint8_t cur[UOV_NS];

				uov_mul_ps(prod, coeff, vr);
				for(s = 0; s < UOV_NS; s++)
					cur[s] = w->u.sg.A[s][c * (uint32_t)UOV_M + eq];
				uov_xor_ss(cur, prod);
				for(s = 0; s < UOV_NS; s++)
					w->u.sg.A[s][c * (uint32_t)UOV_M + eq] = cur[s];
			}
		}
	}
	for(r = 0; r < (uint32_t)UOV_V; r++) {
		for(c = 0; c < (uint32_t)UOV_M; c++) {
			uint8_t oc[UOV_NS];
			unsigned int s;

			for(s = 0; s < UOV_NS; s++)
				oc[s] = w->O[s][c * (uint32_t)UOV_V + r];
			for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
				uint8_t pv[UOV_NS], prod[UOV_NS], cur[UOV_NS];

				for(s = 0; s < UOV_NS; s++)
					pv[s] = w->u.sg.p1v[s][r * (uint32_t)UOV_M + eq];
				uov_mul_ss(rng, prod, pv, oc);
				for(s = 0; s < UOV_NS; s++)
					cur[s] = w->u.sg.A[s][c * (uint32_t)UOV_M + eq];
				uov_xor_ss(cur, prod);
				for(s = 0; s < UOV_NS; s++)
					w->u.sg.A[s][c * (uint32_t)UOV_M + eq] = cur[s];
			}
		}
	}
	for(eq = 0; eq < (uint32_t)UOV_M; eq++) {
		unsigned int s;

		for(s = 0; s < UOV_NS; s++)
			w->u.sg.y[s][eq] = (uint8_t)(w->u.sg.y[s][eq] ^ w->u.sg.t[s][eq]);
	}
}

static void uov_build_sig(uov_rng_t *rng, uov_ws_t *w) {
	uint16_t perm[UOV_M];
	uint32_t c, r;
	unsigned int s;

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, UOV_M);
#else
	(void)rng;
	for(c = 0; c < (uint32_t)UOV_M; c++)
		perm[c] = (uint16_t)c;
#endif
	for(s = 0; s < UOV_NS; s++) {
		for(r = 0; r < (uint32_t)UOV_V; r++)
			w->u.sg.cand[s][r] = w->u.sg.vine[s][r];
		for(c = 0; c < (uint32_t)UOV_M; c++)
			w->u.sg.cand[s][(uint32_t)UOV_V + c] = w->u.sg.x[s][c];
	}
	for(c = 0; c < (uint32_t)UOV_M; c++) {
		uint32_t col = perm[c];

		for(r = 0; r < (uint32_t)UOV_V; r++) {
			uint8_t oc[UOV_NS], xc[UOV_NS], prod[UOV_NS];

			for(s = 0; s < UOV_NS; s++) {
				oc[s] = w->O[s][col * (uint32_t)UOV_V + r];
				xc[s] = w->u.sg.x[s][col];
			}
			uov_mul_ss(rng, prod, oc, xc);
			for(s = 0; s < UOV_NS; s++)
				w->u.sg.cand[s][r] = (uint8_t)(w->u.sg.cand[s][r] ^ prod[s]);
		}
	}
	mp_crypto_wipe(perm, sizeof(perm));
}

static int uov_overlap(const void *a, unsigned int an, const void *b, unsigned int bn) {
	uintptr_t aa, bb;

	if(!a || !b)
		return(0);
	aa = (uintptr_t)a;
	bb = (uintptr_t)b;
	if(aa + an <= bb || bb + bn <= aa)
		return(0);
	return(1);
}

static void uov_load_sk(uov_ws_t *w, const uint8_t *priv) {
#ifdef MP_CRYPTO_SCA
	memcpy(w->sk[0], priv, 32);
	memcpy(w->sk[1], priv + 32, 32);
#else
	memcpy(w->sk[0], priv, 32);
#endif
}

static void uov_store_sk(uov_ws_t *w, uint8_t *priv) {
#ifdef MP_CRYPTO_SCA
	memcpy(priv, w->sk[0], 32);
	memcpy(priv + 32, w->sk[1], 32);
#else
	memcpy(priv, w->sk[0], 32);
#endif
}

static void uov_split_sk(uov_rng_t *rng, uov_ws_t *w, const uint8_t *seed) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_fill(rng, w->sk[1], 32);
	{
		unsigned int i;

		for(i = 0; i < 32; i++)
			w->sk[0][i] = (uint8_t)(seed[i] ^ w->sk[1][i]);
	}
#else
	(void)rng;
	memcpy(w->sk[0], seed, 32);
#endif
}

static int uov_draw_salt(uov_rng_t *rng, uov_ws_t *w, const uint8_t *msg, unsigned int len) {
#ifdef MP_CRYPTO_UOV_DETERMINISTIC
	uint8_t buf[16];
	uint8_t buf1[16];

	/* SHAKE-256(seed_sk || message), first 16 bytes. */
	uov_shake(rng, buf, buf1, 16, NULL, 0, w->sk[0],
#ifdef MP_CRYPTO_SCA
		w->sk[1],
#else
		NULL,
#endif
		32, msg, len);
#ifdef MP_CRYPTO_SCA
	memcpy(w->salt[0], buf, 16);
	memcpy(w->salt[1], buf1, 16);
#else
	memcpy(w->salt[0], buf, 16);
	(void)buf1;
#endif
	mp_crypto_wipe(buf, sizeof(buf));
	mp_crypto_wipe(buf1, sizeof(buf1));
	return(1);
#else
	uint8_t raw[16];

	(void)msg;
	(void)len;
	if(mp_crypto_rng_bytes(raw, 16) != TRUE) {
		mp_crypto_wipe(raw, sizeof(raw));
		return(0);
	}
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_fill(rng, w->salt[1], 16);
	{
		unsigned int i;

		for(i = 0; i < 16; i++)
			w->salt[0][i] = (uint8_t)(raw[i] ^ w->salt[1][i]);
	}
#else
	(void)rng;
	memcpy(w->salt[0], raw, 16);
#endif
	mp_crypto_wipe(raw, sizeof(raw));
	return(1);
#endif
}

static void uov_hash_target(uov_rng_t *rng, uov_ws_t *w, const uint8_t *msg, unsigned int len) {
	uint8_t packed0[UOV_MBYTES];
	uint8_t packed1[UOV_MBYTES];
#ifndef MP_CRYPTO_SCA
	uint8_t saltpub[16];
#endif

	/* The target hash absorbs the salt. Under SCA the salt is still shared,
	 * so absorb both shares and unpack each share. */
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_keccak_t kc;

		mp_crypto_mask_keccak_init(&kc, 136, 0x1f);
		if(len)
			mp_crypto_mask_keccak_absorb(&kc, rng, msg, NULL, len);
		mp_crypto_mask_keccak_absorb(&kc, rng, w->salt[0], w->salt[1], 16);
		mp_crypto_mask_keccak_squeeze(&kc, rng, packed0, packed1, UOV_MBYTES);
		mp_crypto_mask_keccak_wipe(&kc);
	}
	uov_unpack_elems(w->u.sg.t[0], packed0, UOV_M);
	uov_unpack_elems(w->u.sg.t[1], packed1, UOV_M);
#else
	(void)rng;
	memcpy(saltpub, w->salt[0], 16);
	{
		mp_crypto_shake256_t c;

		mp_crypto_shake256_init(&c);
		if(len)
			mp_crypto_shake256_absorb(&c, msg, len);
		mp_crypto_shake256_absorb(&c, saltpub, 16);
		mp_crypto_shake256_finalize(&c);
		mp_crypto_shake256_squeeze(&c, packed0, (unsigned int)UOV_MBYTES);
		mp_crypto_wipe(&c, sizeof(c));
	}
	uov_unpack_elems(w->u.sg.t[0], packed0, UOV_M);
	(void)packed1;
	(void)saltpub;
#endif
	mp_crypto_wipe(packed0, sizeof(packed0));
	mp_crypto_wipe(packed1, sizeof(packed1));
}

static void uov_expand_v(uov_rng_t *rng, uov_ws_t *w, const uint8_t *msg, unsigned int len, uint8_t ctr) {
	uint8_t packed0[UOV_VBYTES];
	uint8_t packed1[UOV_VBYTES];

#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_keccak_t kc;

		mp_crypto_mask_keccak_init(&kc, 136, 0x1f);
		if(len)
			mp_crypto_mask_keccak_absorb(&kc, rng, msg, NULL, len);
		mp_crypto_mask_keccak_absorb(&kc, rng, w->salt[0], w->salt[1], 16);
		mp_crypto_mask_keccak_absorb(&kc, rng, w->sk[0], w->sk[1], 32);
		mp_crypto_mask_keccak_absorb(&kc, rng, &ctr, NULL, 1);
		mp_crypto_mask_keccak_squeeze(&kc, rng, packed0, packed1, UOV_VBYTES);
		mp_crypto_mask_keccak_wipe(&kc);
	}
	uov_unpack_elems(w->u.sg.vine[0], packed0, UOV_V);
	uov_unpack_elems(w->u.sg.vine[1], packed1, UOV_V);
#else
	mp_crypto_shake256_t c;

	(void)rng;
	mp_crypto_shake256_init(&c);
	if(len)
		mp_crypto_shake256_absorb(&c, msg, len);
	mp_crypto_shake256_absorb(&c, w->salt[0], 16);
	mp_crypto_shake256_absorb(&c, w->sk[0], 32);
	mp_crypto_shake256_absorb(&c, &ctr, 1);
	mp_crypto_shake256_finalize(&c);
	mp_crypto_shake256_squeeze(&c, packed0, (unsigned int)UOV_VBYTES);
	mp_crypto_wipe(&c, sizeof(c));
	uov_unpack_elems(w->u.sg.vine[0], packed0, UOV_V);
	(void)packed1;
#endif
	mp_crypto_wipe(packed0, sizeof(packed0));
	mp_crypto_wipe(packed1, sizeof(packed1));
}

static unsigned int uov_sign_locked(uov_ws_t *w, const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	uov_rng_t rng;
	uint32_t attempt;
	uint8_t open_s[UOV_N];
	uint8_t open_salt[16];
#ifdef MP_CRYPTO_SCA
	unsigned int i;
	uint32_t have[2];
#else
	uint32_t have;
#endif

	memset(&rng, 0, sizeof(rng));
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	have[0] = 0;
	have[1] = 0;
#else
	have = 0;
#endif
	uov_load_sk(w, priv);
	if(!uov_draw_salt(&rng, w, msg, len)) {
#ifdef MP_CRYPTO_SCA
		mp_crypto_mask_stop(&rng);
#endif
		mp_crypto_wipe(w, sizeof(*w));
		return(0);
	}
	uov_expand_sk(&rng, w);
	uov_hash_target(&rng, w, msg, len);
	memset(w->u.sg.s, 0, sizeof(w->u.sg.s));
	for(attempt = 0; attempt < UOV_TRIES; attempt++) {
		uint32_t ok[2];

		uov_expand_v(&rng, w, msg, len, (uint8_t)attempt);
		uov_form(&rng, w);
		uov_solve(&rng, w, ok);
		memcpy(w->u.sg.x, w->u.sg.y, sizeof(w->u.sg.x));
		uov_build_sig(&rng, w);
#ifdef MP_CRYPTO_SCA
		{
			uint32_t nothave[2], take[2];

			nothave[0] = have[0] ^ 0xffffffffu;
			nothave[1] = have[1];
			mp_crypto_mask_and(&rng, take, nothave, ok);
			for(i = 0; i < (unsigned int)UOV_N; i++) {
				uint32_t dst[2], a[2], b[2];

				a[0] = w->u.sg.cand[0][i];
				a[1] = w->u.sg.cand[1][i];
				b[0] = w->u.sg.s[0][i];
				b[1] = w->u.sg.s[1][i];
				mp_crypto_mask_select(&rng, dst, take, a, b);
				w->u.sg.s[0][i] = (uint8_t)dst[0];
				w->u.sg.s[1][i] = (uint8_t)dst[1];
			}
			mp_crypto_mask_or(&rng, have, have, ok);
		}
#else
		{
			uint32_t take = ok[0] & (have ^ 1u);

			mp_ct_cmov(w->u.sg.s[0], w->u.sg.cand[0], UOV_N, take);
			have |= ok[0];
		}
#endif
	}
#ifdef MP_CRYPTO_SCA
	{
		uint32_t failed = mp_crypto_mask_is_zero(&rng, have);
		uint32_t opened = mp_ct_public(failed ^ 1u);

		if(!opened) {
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(w, sizeof(*w));
			return(0);
		}
		for(i = 0; i < (unsigned int)UOV_N; i++)
			open_s[i] = (uint8_t)(w->u.sg.s[0][i] ^ w->u.sg.s[1][i]);
		for(i = 0; i < 16; i++)
			open_salt[i] = (uint8_t)(w->salt[0][i] ^ w->salt[1][i]);
		mp_ct_public_mem(open_s, UOV_N);
		mp_ct_public_mem(open_salt, 16);
		mp_crypto_mask_refresh_bytes(&rng, w->sk[0], w->sk[1], 32);
	}
#else
	have = mp_ct_public(have);
	if(!have) {
		mp_crypto_wipe(w, sizeof(*w));
		return(0);
	}
	memcpy(open_s, w->u.sg.s[0], UOV_N);
	memcpy(open_salt, w->salt[0], 16);
#endif
	uov_pack_elems(sig, open_s, UOV_N);
	memcpy(sig + UOV_NBYTES, open_salt, 16);
	uov_store_sk(w, priv_out);
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_stop(&rng);
#endif
	mp_crypto_wipe(open_s, sizeof(open_s));
	mp_crypto_wipe(open_salt, sizeof(open_salt));
	mp_crypto_wipe(w, sizeof(*w));
	return(MP_CRYPTO_UOV_SIG);
}

mp_ret_t mp_crypto_uov_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	uov_ws_t *w;
	uov_rng_t rng;
	mp_crypto_lock_t key;
	unsigned int slot;

	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_UOV_SK)
		return(FALSE);
	if(!uov_primitives())
		return(FALSE);
	memset(&rng, 0, sizeof(rng));
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
#endif
	key = mp_crypto_pool_take(&uov_pool, &slot);
	w = &uov_slot[slot];
	memset(w, 0, sizeof(*w));
	uov_split_sk(&rng, w, seed);
	uov_expand_sk(&rng, w);
	uov_build_p3(&rng, w);
	uov_pack_p3(w, pub);
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_refresh_bytes(&rng, w->sk[0], w->sk[1], 32);
#endif
	uov_store_sk(w, priv);
	mp_crypto_wipe(w, sizeof(*w));
	mp_crypto_pool_give(&uov_pool, slot, key);
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_stop(&rng);
#endif
	return(TRUE);
}

unsigned int mp_crypto_uov_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	return(mp_crypto_uov_sign_to(priv, (void *)priv, msg, len, sig));
}

unsigned int mp_crypto_uov_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	uov_ws_t *w;
	mp_crypto_lock_t key;
	unsigned int slot;
	unsigned int n;

	if(!priv || !priv_out || !sig)
		return(0);
	if(len && !msg)
		return(0);
	if(priv != priv_out && uov_overlap(priv, MP_CRYPTO_UOV_PRIV, priv_out, MP_CRYPTO_UOV_PRIV))
		return(0);
	if(uov_overlap(priv_out, MP_CRYPTO_UOV_PRIV, sig, MP_CRYPTO_UOV_SIG))
		return(0);
	if(uov_overlap(priv, MP_CRYPTO_UOV_PRIV, sig, MP_CRYPTO_UOV_SIG))
		return(0);
	if(!uov_primitives())
		return(0);
	key = mp_crypto_pool_take(&uov_pool, &slot);
	w = &uov_slot[slot];
	memset(w, 0, sizeof(*w));
	n = uov_sign_locked(w, priv, priv_out, msg, len, sig);
	mp_crypto_wipe(w, sizeof(*w));
	mp_crypto_pool_give(&uov_pool, slot, key);
	return(n);
}

mp_bool_t mp_crypto_uov_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *pk = pub;
	const uint8_t *sg = sig;
	uint8_t s[UOV_N];
	uint8_t y[UOV_M];
	uint8_t t[UOV_M];
	uint8_t packed[UOV_MBYTES];
	uov_stream_t st;
	uov_reader_t rd;
	uint32_t i, j, eq;
	uint32_t bad = 0;
	mp_crypto_shake256_t hc;

	if(!pub || !sig || siglen != MP_CRYPTO_UOV_SIG)
		return(NO);
	if(len && !msg)
		return(NO);
	uov_unpack_elems(s, sg, UOV_N);
	memset(y, 0, sizeof(y));
	uov_stream_init(&st, pk);
	for(i = 0; i < (uint32_t)UOV_V; i++) {
		for(j = i; j < (uint32_t)UOV_V; j++) {
			uint8_t prod = uov_gf_mul(s[i], s[j]);

			for(eq = 0; eq < (uint32_t)UOV_M; eq++)
				y[eq] = (uint8_t)(y[eq] ^ uov_gf_mul(uov_stream_fe(&st), prod));
		}
	}
	for(i = 0; i < (uint32_t)UOV_V; i++) {
		for(j = 0; j < (uint32_t)UOV_M; j++) {
			uint8_t prod = uov_gf_mul(s[i], s[(uint32_t)UOV_V + j]);

			for(eq = 0; eq < (uint32_t)UOV_M; eq++)
				y[eq] = (uint8_t)(y[eq] ^ uov_gf_mul(uov_stream_fe(&st), prod));
		}
	}
	uov_reader_init(&rd, pk + 16, UOV_P3BYTES);
	for(i = 0; i < (uint32_t)UOV_M; i++) {
		for(j = i; j < (uint32_t)UOV_M; j++) {
			uint8_t prod = uov_gf_mul(s[(uint32_t)UOV_V + i], s[(uint32_t)UOV_V + j]);

			for(eq = 0; eq < (uint32_t)UOV_M; eq++)
				y[eq] = (uint8_t)(y[eq] ^ uov_gf_mul(uov_reader_fe(&rd), prod));
		}
	}
	mp_crypto_shake256_init(&hc);
	if(len)
		mp_crypto_shake256_absorb(&hc, msg, len);
	mp_crypto_shake256_absorb(&hc, sg + UOV_NBYTES, 16);
	mp_crypto_shake256_finalize(&hc);
	mp_crypto_shake256_squeeze(&hc, packed, (unsigned int)UOV_MBYTES);
	mp_crypto_wipe(&hc, sizeof(hc));
	uov_unpack_elems(t, packed, UOV_M);
	for(eq = 0; eq < (uint32_t)UOV_M; eq++)
		bad |= (uint32_t)(y[eq] ^ t[eq]);
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(&st, sizeof(st));
	bad = mp_ct_public(bad);
	return(bad ? NO : YES);
}

/** @} */

#endif
