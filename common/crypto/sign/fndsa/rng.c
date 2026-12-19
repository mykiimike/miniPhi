/* miniPhi FN-DSA. Integer Falcon (round-3 reference algorithm, MIT).
 * Copyright (c) 2017-2019 Falcon Project. See the license notice below.
 * Adapted for miniPhi: SHAKE-256, mp_ct_mul limb products, no floating point.
 */
/*
 * PRNG and interface to the system RNG.
 *
 * ==========================(LICENSE BEGIN)============================
 *
 * Copyright (c) 2017-2019  Falcon Project
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * ===========================(LICENSE END)=============================
 *
 * @author   Thomas Pornin <thomas.pornin@nccgroup.com>
 */

#include <assert.h>

#include <mp.h>
#ifdef SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
#include "inner.h"

void
fndsa_xof_init_plain(fndsa_xof_t *x, const void *in, unsigned int len) {
#ifdef MP_CRYPTO_SCA
	x->masked = 0;
	x->mrng = NULL;
#endif
	inner_shake256_init(&x->plain);
	if(len)
		inner_shake256_inject(&x->plain, in, len);
	inner_shake256_flip(&x->plain);
}

#ifdef MP_CRYPTO_SCA
void
fndsa_xof_init_masked(fndsa_xof_t *x, mp_crypto_mask_rng_t *mrng, const void *in, unsigned int len) {
	uint8_t s0[64], s1[64];
	unsigned int i;
	const uint8_t *p = in;

	x->masked = 1;
	x->mrng = mrng;
	mp_crypto_mask_keccak_init(&x->mk, 136, 0x1F);
	if(len > sizeof(s0))
		len = sizeof(s0);
	mp_crypto_mask_fill(mrng, s1, len);
	for(i = 0; i < len; i++)
		s0[i] = (uint8_t)(p[i] ^ s1[i]);
	mp_crypto_mask_keccak_absorb(&x->mk, mrng, s0, s1, len);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
}
#endif

void
fndsa_xof_extract(fndsa_xof_t *x, void *out, size_t len) {
#ifdef MP_CRYPTO_SCA
	if(x->masked) {
		uint8_t s0[64], s1[64];
		uint8_t *dst = out;
		size_t n;

		while(len) {
			n = len > sizeof(s0) ? sizeof(s0) : len;
			mp_crypto_mask_keccak_squeeze(&x->mk, x->mrng, s0, s1, n);
			for(size_t i = 0; i < n; i++)
				dst[i] = (uint8_t)(s0[i] ^ s1[i]);
			dst += n;
			len -= n;
		}
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		return;
	}
#endif
	inner_shake256_extract(&x->plain, out, len);
}

void
fndsa_xof_wipe(fndsa_xof_t *x) {
#ifdef MP_CRYPTO_SCA
	if(x->masked)
		mp_crypto_mask_keccak_wipe(&x->mk);
#endif
	inner_shake256_ctx_release(&x->plain);
	mp_crypto_wipe(x, sizeof(*x));
}

/* see inner.h */
void
fndsa_prng_init(prng *p, fndsa_xof_t *src) {
    /*
     * To ensure reproducibility for a given seed, we
     * must enforce little-endian interpretation of
     * the state words.
     */
    uint8_t tmp[56];
    uint64_t th, tl;
    int i;

    p->ptr = 0;
    p->type = 0;

    uint32_t *d32 = (uint32_t *) p->state.d;
    uint64_t *d64 = (uint64_t *) p->state.d;

    fndsa_xof_extract(src, tmp, 56);
    for (i = 0; i < 14; i ++) {
        uint32_t w;

        w = (uint32_t)tmp[(i << 2) + 0]
            | ((uint32_t)tmp[(i << 2) + 1] << 8)
            | ((uint32_t)tmp[(i << 2) + 2] << 16)
            | ((uint32_t)tmp[(i << 2) + 3] << 24);
        d32[i] = w;
    }
    tl = d32[48 / sizeof(uint32_t)];
    th = d32[52 / sizeof(uint32_t)];
    d64[48 / sizeof(uint64_t)] = tl + (th << 32);
    fndsa_prng_refill(p);
}

/*
 * PRNG based on ChaCha20.
 *
 * State consists in key (32 bytes) then IV (16 bytes) and block counter
 * (8 bytes). Normally, we should not care about local endianness (this
 * is for a PRNG), but for the NIST competition we need reproducible KAT
 * vectors that work across architectures, so we enforce little-endian
 * interpretation where applicable. Moreover, output words are "spread
 * out" over the output buffer with the interleaving pattern that is
 * naturally obtained from the AVX2 implementation that runs eight
 * ChaCha20 instances in parallel.
 *
 * The block counter is XORed into the first 8 bytes of the IV.
 */
void
fndsa_prng_refill(prng *p) {

    static const uint32_t CW[] = {
        0x61707865, 0x3320646e, 0x79622d32, 0x6b206574
    };

    uint64_t cc;
    size_t u;

    /*
     * State uses local endianness. Only the output bytes must be
     * converted to little endian (if used on a big-endian machine).
     */
    cc = *(uint64_t *)(p->state.d + 48);
    for (u = 0; u < 8; u ++) {
        uint32_t state[16];
        size_t v;
        int i;

        memcpy(&state[0], CW, sizeof CW);
        memcpy(&state[4], p->state.d, 48);
        state[14] ^= (uint32_t)cc;
        state[15] ^= (uint32_t)(cc >> 32);
        for (i = 0; i < 10; i ++) {

#define QROUND(a, b, c, d)   do { \
        state[a] += state[b]; \
        state[d] ^= state[a]; \
        state[d] = (state[d] << 16) | (state[d] >> 16); \
        state[c] += state[d]; \
        state[b] ^= state[c]; \
        state[b] = (state[b] << 12) | (state[b] >> 20); \
        state[a] += state[b]; \
        state[d] ^= state[a]; \
        state[d] = (state[d] <<  8) | (state[d] >> 24); \
        state[c] += state[d]; \
        state[b] ^= state[c]; \
        state[b] = (state[b] <<  7) | (state[b] >> 25); \
    } while (0)

            QROUND( 0,  4,  8, 12);
            QROUND( 1,  5,  9, 13);
            QROUND( 2,  6, 10, 14);
            QROUND( 3,  7, 11, 15);
            QROUND( 0,  5, 10, 15);
            QROUND( 1,  6, 11, 12);
            QROUND( 2,  7,  8, 13);
            QROUND( 3,  4,  9, 14);

#undef QROUND

        }

        for (v = 0; v < 4; v ++) {
            state[v] += CW[v];
        }
        for (v = 4; v < 14; v ++) {
            state[v] += ((uint32_t *)p->state.d)[v - 4];
        }
        state[14] += ((uint32_t *)p->state.d)[10]
                     ^ (uint32_t)cc;
        state[15] += ((uint32_t *)p->state.d)[11]
                     ^ (uint32_t)(cc >> 32);
        cc ++;

        /*
         * We mimic the interleaving that is used in the AVX2
         * implementation.
         */
        for (v = 0; v < 16; v ++) {
            p->buf.d[(u << 2) + (v << 5) + 0] =
                (uint8_t)state[v];
            p->buf.d[(u << 2) + (v << 5) + 1] =
                (uint8_t)(state[v] >> 8);
            p->buf.d[(u << 2) + (v << 5) + 2] =
                (uint8_t)(state[v] >> 16);
            p->buf.d[(u << 2) + (v << 5) + 3] =
                (uint8_t)(state[v] >> 24);
        }
    }
    *(uint64_t *)(p->state.d + 48) = cc;

    p->ptr = 0;
}

static uint8_t
prng_at(const uint8_t *d, uint32_t idx) {
    uint8_t a;
    uint32_t i;

    a = 0;
    for (i = 0; i < 512; i ++)
        a |= d[i] & (uint8_t)mp_ct_mask(mp_ct_eq(i, idx));
    return a;
}

static void
prng_blend(uint8_t *dst, const uint8_t *src, size_t n, uint32_t take) {
    uint32_t m;
    size_t i;

    m = mp_ct_mask(take);
    for (i = 0; i < n; i ++)
        dst[i] = (uint8_t)((dst[i] & (uint8_t)~m) | (src[i] & (uint8_t)m));
}

/*
 * One ChaCha refill into a copy, then a masked replace of the live
 * buffer. take is 0 or 1 and may be secret. The pointer is updated
 * by the caller.
 */
static void
prng_maybe_refill(prng *p, uint32_t take) {
    prng copy;

    copy = *p;
    fndsa_prng_refill(&copy);
    prng_blend(p->buf.d, copy.buf.d, sizeof p->buf.d, take);
    prng_blend(p->state.d, copy.state.d, sizeof p->state.d, take);
}

unsigned
prng_get_u8(prng *p) {
    uint32_t idx, next, wrap;
    unsigned v;

    idx = (uint32_t)p->ptr;
    v = prng_at(p->buf.d, idx);
    next = idx + 1u;
    wrap = mp_ct_eq(next, 512u);
    prng_maybe_refill(p, wrap);
    p->ptr = next & 511u;
    return v;
}

uint64_t
prng_get_u64(prng *p) {
    uint32_t idx, need, u, i;
    uint64_t r;

    idx = (uint32_t)p->ptr;
    need = mp_ct_ge(idx, 512u - 9u);
    prng_maybe_refill(p, need);
    u = idx & mp_ct_mask(need ^ 1u);
    r = 0;
    for (i = 0; i < 8; i ++)
        r |= (uint64_t)prng_at(p->buf.d, u + i) << (8u * i);
    p->ptr = (size_t)u + 8u;
    return r;
}

/* see inner.h */
void
fndsa_prng_get_bytes(prng *p, void *dst, size_t len) {
    uint8_t *buf;

    buf = dst;
    while (len > 0) {
        *buf ++ = (uint8_t)prng_get_u8(p);
        len --;
    }
}
#endif
