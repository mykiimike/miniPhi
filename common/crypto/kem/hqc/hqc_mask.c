/* Included from hqc.c when MP_CRYPTO_SCA is set. Not a translation unit.
 *
 * Key generation splits the secret seed and sigma into Boolean shares
 * before the expander. x and y are the masked SHAKE of those seed shares.
 * s = x + h*y is one product per share with the public h, then s is
 * opened into the public key. The stored seed and sigma are the shares.
 * Key generation does not xor them back together. Export does, because
 * the caller asked for the standard encoding.
 *
 * MP_CRYPTO_SCA_ENCAPS splits the message and runs the same re-encryption
 * as decapsulation. The ciphertext is opened. The shared secret is opened
 * after that. Without the option, encapsulation stays the unmasked path.
 * mp_crypto_hqc_encaps_rng draws the coins. With both options the message
 * is two shares from two draws and those shares are not combined; the salt
 * is public, so it comes from mp_crypto_rng_bytes and not from the mask
 * generator. Otherwise the coins are one draw, then encapsulation, then a wipe.
 *
 * MP_CRYPTO_SCA_SHUFFLE visits independent steps in an order from the mask
 * generator. Each step writes a distinct output or folds with XOR or OR,
 * so the opened value does not depend on that order. The sequential steps
 * stay in order: fixed-weight collision repair, and the Berlekamp chain.
 *
 * Decapsulation keeps the secret seed and sigma as Boolean shares and
 * refreshes them on every call. y is expanded from those seed shares
 * through the masked SHAKE, then turned into two shares of the dense
 * vector. u*y is the pair of products u*y0, u*y1: multiplication by the
 * public u is linear, so each share is rotated on its own and the share
 * bit only masks the XOR. v-u*y stays shared.
 *
 * Reed-Muller: each bit becomes a +/-1 arithmetic share (b2a), the
 * Hadamard transform adds share by share, and the argmax is masked
 * comparisons. The decoded symbols are Boolean shares.
 *
 * Reed-Solomon: syndromes and the public multiplications are linear.
 * The Berlekamp and Chien products of two secrets use an ISW field
 * multiply, the same shape as mp_crypto_mask_and, and no table is
 * indexed by a share. Inversion is Fermat, and squaring is linear.
 *
 * The ciphertext check stays shared: an all-ones or all-zero mask selects
 * the message or sigma, and only the shared secret written for the caller
 * is unmasked. Export unmasks the seed because the caller asked for the
 * standard encoding. Refreshed key shares are written in one copy at the
 * end of a successful decapsulation, into the key or into a second buffer.
 */

static uint64_t _sca_acc[_NW];
static uint64_t _sca_rot[_NW];
static uint64_t _sca_hot[2][64];
static uint32_t _rm_a[2][128];
static uint32_t _rm_b[2][128];
static uint8_t _sca_rnd[2][528];

#define _OFF_S1 MP_CRYPTO_HQC_SEED_BYTES
#define _OFF_G0 (2 * MP_CRYPTO_HQC_SEED_BYTES)
#define _OFF_G1 (2 * MP_CRYPTO_HQC_SEED_BYTES + MP_CRYPTO_HQC_MSG)
#define _OFF_PK (2 * MP_CRYPTO_HQC_SEED_BYTES + 2 * MP_CRYPTO_HQC_MSG)

static uint32_t _bit64(uint64_t w, uint32_t b) {
	uint32_t lo = (uint32_t)w;
	uint32_t hi = (uint32_t)(w >> 32);
	uint32_t use_hi = 0u - (b >> 5);
	uint32_t word = (lo & ~use_hi) | (hi & use_hi);

	return((word >> (b & 31u)) & 1u);
}

static uint32_t _sca_load32(const uint8_t *p) {
	return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void _sca_store32(uint8_t *p, uint32_t w) {
	p[0] = (uint8_t)w;
	p[1] = (uint8_t)(w >> 8);
	p[2] = (uint8_t)(w >> 16);
	p[3] = (uint8_t)(w >> 24);
}

static uint8_t _byte_at(const uint64_t *in, unsigned i) {
	uint64_t w = in[i >> 3];
	unsigned s = (i & 7u) * 8u;

	return((uint8_t)(w >> s));
}

static uint64_t _sca_b64(uint64_t x) {
	uint32_t lo = mp_ct_barrier((uint32_t)x);
	uint32_t hi = mp_ct_barrier((uint32_t)(x >> 32));

	return(((uint64_t)hi << 32) | lo);
}

/* Zero p and a register between the two shares of one value. The asm keeps
 * the clear: the next share must not inherit the register, or the bus
 * records HD(x0, x1), the Hamming weight of the secret. */
static void _sca_gap(void *p, unsigned n) {
	uint32_t z = mp_ct_barrier(0);

	if(p && n)
		mp_crypto_wipe(p, n);
	__asm__ volatile("" : "+r"(z) :: "memory");
}

/* Refresh Boolean shares of n bytes, n a multiple of 4 and at most 40.
 * Share 0 is updated over the whole span, then share 1. */
static void _sca_refresh_bytes(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, unsigned n) {
	uint32_t mask[10];
	unsigned i, nw = n >> 2;

	for(i = 0; i < nw; i++) {
		uint32_t m = mp_crypto_mask_word(rng);

		mask[i] = m;
		_sca_store32(a + 4u * i, mp_ct_barrier(_sca_load32(a + 4u * i) ^ m));
	}
	_sca_gap(0, 0);
	for(i = 0; i < nw; i++)
		_sca_store32(b + 4u * i, mp_ct_barrier(_sca_load32(b + 4u * i) ^ mask[i]));
	_sca_gap(mask, sizeof(mask));
	MP_CRYPTO_MASK_PROBE(_sca_load32(a));
}

/* Same refresh on the n-bit vector. Masks sit in _sca_rot, which the
 * product uses only after sampling has finished. */
static void _sca_refresh_vec(mp_crypto_mask_rng_t *rng, uint64_t *a, uint64_t *b) {
	unsigned w;

	for(w = 0; w < _NW; w++) {
		uint64_t m = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);

		_sca_rot[w] = m;
		a[w] = _sca_b64(a[w] ^ m);
	}
	_sca_gap(0, 0);
	for(w = 0; w < _NW; w++)
		b[w] = _sca_b64(b[w] ^ _sca_rot[w]);
	_sca_gap(_sca_rot, sizeof(_sca_rot));
}

/* 32-bit words of u. Every shuffled loop is at most this long. */
#define _SCA_PERM ((_UBYTES + 3u) / 4u)

#if MP_CRYPTO_SCA_SHUFFLE
static uint16_t _sca_perm[_SCA_PERM];

static void _sca_order(mp_crypto_mask_rng_t *rng, unsigned n) {
	mp_crypto_mask_shuffle(rng, _sca_perm, n);
}

static unsigned _sca_idx(unsigned k) {
	return(_sca_perm[k]);
}
#else
static void _sca_order(mp_crypto_mask_rng_t *rng, unsigned n) {
	(void)rng;
	(void)n;
}

static unsigned _sca_idx(unsigned k) {
	return(k);
}
#endif

static void _sca_wipe_bufs(void) {
	mp_crypto_wipe(_sca_acc, sizeof(_sca_acc));
	mp_crypto_wipe(_sca_rot, sizeof(_sca_rot));
	mp_crypto_wipe(_sca_hot, sizeof(_sca_hot));
	mp_crypto_wipe(_rm_a, sizeof(_rm_a));
	mp_crypto_wipe(_rm_b, sizeof(_rm_b));
	mp_crypto_wipe(_sca_rnd, sizeof(_sca_rnd));
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_wipe(_sca_perm, sizeof(_sca_perm));
#endif
}

/* Up to four bytes, little endian. off and nbytes are public. */
static uint32_t _sca_pack(const uint8_t *p, unsigned off, unsigned nbytes) {
	uint32_t w;
	unsigned left;

	if(off >= nbytes)
		return(0);
	left = nbytes - off;
	w = p[off];
	if(left > 1u)
		w |= (uint32_t)p[off + 1u] << 8;
	if(left > 2u)
		w |= (uint32_t)p[off + 2u] << 16;
	if(left > 3u)
		w |= (uint32_t)p[off + 3u] << 24;
	return(w);
}

/* Rotate the n-bit vector one place toward the high bits. Bit n-1 enters bit 0. */
static void _rotl1(uint64_t *a) {
	uint64_t in = (a[_NW - 1] >> 4) & 1ull;
	uint32_t w;

	for(w = 0; w < _NW - 1u; w++) {
		uint64_t next = a[w] >> 63;

		a[w] = (a[w] << 1) | in;
		in = next;
	}
	a[_NW - 1] = ((a[_NW - 1] << 1) | in) & (uint64_t)_RED;
}

static int _sca_mul_probe = 1;

/**
 * o = dense * y in GF(2)[x]/(x^n-1). y is one share, so this is an ordinary
 * product: the share bit scales a public rotation and is never branched on.
 */
static void _sca_mul_vec(uint64_t *o, const uint64_t *dense, const uint64_t *y) {
	uint32_t i, w;

	memset(o, 0, _NW * 8u);
	for(w = 0; w < _NW; w++)
		_sca_rot[w] = dense[w];
	_sca_rot[_NW - 1] &= (uint64_t)_RED;
	for(i = 0; i < _N; i++) {
		uint32_t yb = _bit64(y[i >> 6], i & 63u);
		uint32_t m32 = 0u - yb;
		uint64_t mask = (uint64_t)m32 | ((uint64_t)m32 << 32);

		for(w = 0; w < _NW; w++)
			o[w] ^= _sca_rot[w] & mask;
		_rotl1(_sca_rot);
		if(_sca_mul_probe && (i & 255u) == 0u)
			MP_CRYPTO_MASK_PROBE((uint32_t)o[0]);
	}
	o[_NW - 1] &= (uint64_t)_RED;
	if(_sca_mul_probe)
		MP_CRYPTO_MASK_PROBE((uint32_t)o[0]);
	_sca_gap(_sca_rot, sizeof(_sca_rot));
}

static void _sca_gf_mul(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t s = mp_crypto_mask_word(rng) & 0xffu;
	uint32_t r = mp_crypto_mask_word(rng) & 0xffu;
	uint32_t x0 = x[0] & 0xffu;
	uint32_t x1 = x[1] & 0xffu;
	uint32_t y0 = (y[0] ^ s) & 0xffu;
	uint32_t y1 = (y[1] ^ s) & 0xffu;
	uint32_t c0 = (uint32_t)_gf_mul((uint8_t)x0, (uint8_t)y1) ^ r;
	uint32_t c1 = (uint32_t)_gf_mul((uint8_t)x1, (uint8_t)y0) ^ r;

	MP_CRYPTO_MASK_PROBE(c0);
	z[0] = (uint32_t)_gf_mul((uint8_t)x0, (uint8_t)y0) ^ c0;
	z[1] = (uint32_t)_gf_mul((uint8_t)x1, (uint8_t)y1) ^ c1;
	z[0] &= 0xffu;
	z[1] &= 0xffu;
	MP_CRYPTO_MASK_PROBE(z[0]);
}

static void _sca_gf_sqr(uint32_t z[2], const uint32_t a[2]) {
	z[0] = _gf_mul((uint8_t)(a[0] & 0xffu), (uint8_t)(a[0] & 0xffu));
	_sca_gap(0, 0);
	z[1] = _gf_mul((uint8_t)(a[1] & 0xffu), (uint8_t)(a[1] & 0xffu));
}

/* a^{254} in GF(2^8), matching _gf_inv, including inv(0) = 0. */
static void _sca_gf_inv(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2]) {
	uint32_t b[2];
	int i;

	r[0] = 1;
	r[1] = 0;
	b[0] = a[0] & 0xffu;
	_sca_gap(0, 0);
	b[1] = a[1] & 0xffu;
	for(i = 0; i < 7; i++) {
		uint32_t t[2];

		_sca_gf_sqr(t, b);
		b[0] = t[0];
		_sca_gap(0, 0);
		b[1] = t[1];
		_sca_gf_mul(rng, t, r, b);
		r[0] = t[0];
		_sca_gap(0, 0);
		r[1] = t[1];
	}
}

static void _sca_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t u[2], a[2];

	u[0] = x[0] ^ y[0];
	u[1] = x[1] ^ y[1];
	mp_crypto_mask_and(rng, a, x, y);
	z[0] = u[0] ^ a[0];
	z[1] = u[1] ^ a[1];
}

/* All-ones when the 0/1 bit share is 1. The bit is widened before the
 * subtraction: a 0/1 share would leave the difference almost unmasked. */
static void _sca_bit_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t bit[2]) {
	uint32_t b[2], z[2];

	b[0] = bit[0] & 1u;
	_sca_gap(0, 0);
	b[1] = bit[1] & 1u;
	mp_crypto_mask_refresh(rng, b);
	z[0] = 0;
	z[1] = 0;
	mp_crypto_mask_sub(rng, m, z, b);
}

/* All-ones when x == y. */
static void _sca_eq_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t v[2];
	unsigned sh;

	v[0] = x[0] ^ y[0];
	v[1] = x[1] ^ y[1];
	for(sh = 1; sh < 32u; sh <<= 1) {
		uint32_t t[2], both[2];

		t[0] = v[0] >> sh;
		t[1] = v[1] >> sh;
		mp_crypto_mask_and(rng, both, v, t);
		v[0] = (v[0] ^ t[0]) ^ both[0];
		v[1] = (v[1] ^ t[1]) ^ both[1];
	}
	v[0] = (v[0] & 1u) ^ 1u;
	_sca_gap(0, 0);
	v[1] &= 1u;
	_sca_bit_mask(rng, m, v);
}

/* out = mask ? a : b. mask is 0 or all-ones. out may alias a or b. */
static void _sca_select(mp_crypto_mask_rng_t *rng, uint32_t dst[2], const uint32_t mask[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t d[2], m[2];

	d[0] = a[0] ^ b[0];
	d[1] = a[1] ^ b[1];
	mp_crypto_mask_and(rng, m, d, mask);
	dst[0] = b[0] ^ m[0];
	dst[1] = b[1] ^ m[1];
}

static void _sca_nz_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t v[2]) {
	uint32_t b[2], z[2], eq[2];

	b[0] = v[0] & 0xffu;
	b[1] = v[1] & 0xffu;
	z[0] = 0;
	z[1] = 0;
	_sca_eq_mask(rng, eq, b, z);
	m[0] = ~eq[0];
	m[1] = eq[1];
}

/* Integer product of a Boolean-shared word by a public word. */
static void _sca_mul_pub(mp_crypto_mask_rng_t *rng, uint32_t lo[2], uint32_t hi[2], const uint32_t a[2], uint32_t pub) {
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

/* Same reduction as _reduce, on Boolean shares of a. */
static void _sca_reduce(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2], unsigned i) {
	uint32_t q[2], qn[2], diff[2], m[2], addn[2];
	uint32_t n = _N - (uint32_t)i;
	uint32_t nn[2];

	_sca_mul_pub(rng, 0, q, a, _mu[i]);
	_sca_mul_pub(rng, qn, 0, q, n);
	mp_crypto_mask_sub(rng, r, a, qn);
	nn[0] = n;
	nn[1] = 0;
	mp_crypto_mask_sub(rng, diff, r, nn);
	{
		uint32_t sb[2];

		sb[0] = diff[0] >> 31;
		_sca_gap(0, 0);
		sb[1] = diff[1] >> 31;
		_sca_bit_mask(rng, m, sb);
		mp_crypto_wipe(sb, sizeof(sb));
	}
	mp_crypto_mask_and(rng, addn, nn, m);
	mp_crypto_mask_add(rng, r, diff, addn);
	mp_crypto_wipe(q, sizeof(q));
	mp_crypto_wipe(qn, sizeof(qn));
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(addn, sizeof(addn));
}

static uint64_t _onehot_pub(unsigned b) {
	uint32_t lo = 0, hi = 0;

	if(b < 32u)
		lo = 1u << b;
	else
		hi = 1u << (b - 32u);
	return((uint64_t)lo | ((uint64_t)hi << 32));
}

/**
 * Dense Boolean shares of the weight-w vector, from the same 4*w random
 * bytes _fixed would squeeze. The bytes are already shared.
 */
static void _sca_sample(mp_crypto_mask_rng_t *rng, const uint8_t *rnd0, const uint8_t *rnd1, uint64_t *y0, uint64_t *y1, unsigned weight) {
	uint32_t sup[75][2];
	unsigned i, j, w, b, k;

	memset(y0, 0, _NW * 8u);
	memset(y1, 0, _NW * 8u);
	for(i = 0; i < weight; i++)
		_sup[i] = _sca_load32(rnd0 + 4u * i);
	_sca_gap(0, 0);
	for(i = 0; i < weight; i++)
		_sup2[i] = _sca_load32(rnd1 + 4u * i);
	_sca_gap(0, 0);
	_sca_order(rng, weight);
	for(k = 0; k < weight; k++) {
		uint32_t a[2], red[2], pub[2];

		i = _sca_idx(k);
		a[0] = _sup[i];
		_sca_gap(0, 0);
		a[1] = _sup2[i];
		_sca_reduce(rng, red, a, i);
		pub[0] = (uint32_t)i;
		pub[1] = 0;
		mp_crypto_mask_add(rng, sup[i], red, pub);
	}
	_sca_gap(_sup, sizeof(_sup));
	_sca_gap(_sup2, sizeof(_sup2));
	for(i = weight - 1u; i-- > 0u;) {
		uint32_t found[2];

		found[0] = 0;
		found[1] = 0;
		for(j = i + 1u; j < weight; j++) {
			uint32_t eq[2], orv[2];

			_sca_eq_mask(rng, eq, sup[j], sup[i]);
			_sca_or(rng, orv, found, eq);
			found[0] = orv[0];
			_sca_gap(0, 0);
			found[1] = orv[1];
		}
		{
			uint32_t pub[2], next[2];

			pub[0] = (uint32_t)i;
			pub[1] = 0;
			_sca_select(rng, next, found, pub, sup[i]);
			sup[i][0] = next[0];
			_sca_gap(0, 0);
			sup[i][1] = next[1];
		}
	}
	_sca_order(rng, weight);
	for(k = 0; k < weight; k++) {
		uint32_t wi[2], bi[2];
		uint64_t hot[2];

		i = _sca_idx(k);
		wi[0] = sup[i][0] >> 6;
		_sca_gap(0, 0);
		wi[1] = sup[i][1] >> 6;
		bi[0] = sup[i][0] & 63u;
		_sca_gap(0, 0);
		bi[1] = sup[i][1] & 63u;
		for(b = 0; b < 64u; b++) {
			uint32_t eq[2], pub[2];

			pub[0] = b;
			pub[1] = 0;
			_sca_eq_mask(rng, eq, bi, pub);
			_sca_hot[0][b] = 0ull - (uint64_t)(eq[0] & 1u);
			_sca_gap(0, 0);
			_sca_hot[1][b] = 0ull - (uint64_t)(eq[1] & 1u);
		}
		_sca_gap(0, 0);
		hot[0] = 0;
		for(b = 0; b < 64u; b++)
			hot[0] |= _onehot_pub(b) & _sca_hot[0][b];
		_sca_gap(0, 0);
		hot[1] = 0;
		for(b = 0; b < 64u; b++)
			hot[1] |= _onehot_pub(b) & _sca_hot[1][b];
		_sca_gap(_sca_hot, sizeof(_sca_hot));
		for(w = 0; w < _NW; w++) {
			uint32_t eq[2], pub[2];
			uint64_t em[2], bit[2];

			pub[0] = w;
			pub[1] = 0;
			_sca_eq_mask(rng, eq, wi, pub);
			em[0] = (uint64_t)eq[0] | ((uint64_t)eq[0] << 32);
			_sca_gap(0, 0);
			em[1] = (uint64_t)eq[1] | ((uint64_t)eq[1] << 32);
			mp_crypto_mask_and64(rng, bit, hot, em);
			_sca_acc[w] = bit[0];
			_sca_gap(0, 0);
			_sca_rot[w] = bit[1];
		}
		_sca_gap(0, 0);
		for(w = 0; w < _NW; w++)
			y0[w] ^= _sca_acc[w];
		_sca_gap(0, 0);
		for(w = 0; w < _NW; w++)
			y1[w] ^= _sca_rot[w];
		_sca_gap(_sca_acc, sizeof(_sca_acc));
		_sca_gap(_sca_rot, sizeof(_sca_rot));
	}
	_sca_refresh_vec(rng, y0, y1);
	y0[_NW - 1] &= (uint64_t)_RED;
	_sca_gap(0, 0);
	y1[_NW - 1] &= (uint64_t)_RED;
	MP_CRYPTO_MASK_PROBE((uint32_t)y0[0]);
	mp_crypto_wipe(sup, sizeof(sup));
}

static void _sca_abs(mp_crypto_mask_rng_t *rng, uint32_t absv[2], uint32_t val[2], const uint32_t arith[2]) {
	uint32_t a[2], neg[2], z[2], sm[2], xorv[2], mand[2];

	a[0] = arith[0];
	_sca_gap(0, 0);
	a[1] = arith[1];
	mp_crypto_mask_a2b(rng, a, 32);
	val[0] = a[0];
	_sca_gap(0, 0);
	val[1] = a[1];
	z[0] = 0;
	z[1] = 0;
	mp_crypto_mask_sub(rng, neg, z, val);
	{
		uint32_t sb[2];

		sb[0] = val[0] >> 31;
		_sca_gap(0, 0);
		sb[1] = val[1] >> 31;
		_sca_bit_mask(rng, sm, sb);
		mp_crypto_wipe(sb, sizeof(sb));
	}
	xorv[0] = val[0] ^ neg[0];
	_sca_gap(0, 0);
	xorv[1] = val[1] ^ neg[1];
	mp_crypto_mask_and(rng, mand, xorv, sm);
	absv[0] = val[0] ^ mand[0];
	_sca_gap(0, 0);
	absv[1] = val[1] ^ mand[1];
}

/* +/-1 Hadamard of one RM(1,7) block. The sign bit matches _peaks: the +/-1
 * transform flips every sign of the 0/1-count transform, and _peaks sets bit
 * 7 when that count-transform peak is positive. */
static void _sca_rm_symbol(mp_crypto_mask_rng_t *rng, uint8_t *b0, uint8_t *b1, const uint64_t *c0, const uint64_t *c1, unsigned sym) {
	uint32_t (*src)[128];
	uint32_t (*dst)[128];
	uint32_t best_abs[2], best_val[2], best_idx[2];
	unsigned k, copy, pass, i;
	uint8_t *bits0 = _sca_rnd[0];
	uint8_t *bits1 = _sca_rnd[1];

	for(k = 0; k < 128u; k++) {
		unsigned part = k >> 6;
		unsigned bit = k & 63u;

		for(copy = 0; copy < 3u; copy++) {
			unsigned word = 6u * sym + 2u * copy + part;

			bits0[3u * k + copy] = (uint8_t)_bit64(c0[word], bit);
		}
	}
	_sca_gap(0, 0);
	for(k = 0; k < 128u; k++) {
		unsigned part = k >> 6;
		unsigned bit = k & 63u;

		for(copy = 0; copy < 3u; copy++) {
			unsigned word = 6u * sym + 2u * copy + part;

			bits1[3u * k + copy] = (uint8_t)_bit64(c1[word], bit);
		}
	}
	_sca_gap(0, 0);
	for(k = 0; k < 128u; k++) {
		uint32_t sum0 = 0, sum1 = 0;

		for(copy = 0; copy < 3u; copy++) {
			uint32_t sh[2];

			sh[0] = bits0[3u * k + copy];
			_sca_gap(0, 0);
			sh[1] = bits1[3u * k + copy];
			/* The extracted bit is a 0/1 share. b2a keeps that mask as the
			 * arithmetic share, so widen it to a full word first. */
			mp_crypto_mask_refresh(rng, sh);
			mp_crypto_mask_b2a(rng, sh, 32);
			sum0 += 1u - 2u * sh[0];
			_sca_gap(0, 0);
			sum1 += 0u - 2u * sh[1];
		}
		_rm_a[0][k] = sum0;
		_sca_gap(0, 0);
		_rm_a[1][k] = sum1;
	}
	_sca_gap(bits0, 128u * 3u);
	_sca_gap(bits1, 128u * 3u);
	src = _rm_a;
	dst = _rm_b;
	for(pass = 0; pass < 7u; pass++) {
		for(i = 0; i < 64u; i++) {
			dst[0][i] = src[0][2u * i] + src[0][2u * i + 1u];
			dst[0][i + 64u] = src[0][2u * i] - src[0][2u * i + 1u];
		}
		_sca_gap(0, 0);
		for(i = 0; i < 64u; i++) {
			dst[1][i] = src[1][2u * i] + src[1][2u * i + 1u];
			dst[1][i + 64u] = src[1][2u * i] - src[1][2u * i + 1u];
		}
		{
			uint32_t (*swap)[128] = src;

			src = dst;
			dst = swap;
		}
	}
	{
		uint32_t coeff[2];

		coeff[0] = src[0][0];
		_sca_gap(0, 0);
		coeff[1] = src[1][0];
		_sca_abs(rng, best_abs, best_val, coeff);
		best_idx[0] = mp_crypto_mask_word(rng);
		best_idx[1] = best_idx[0];
	}
	for(i = 1; i < 128u; i++) {
		uint32_t coeff[2], absv[2], val[2], diff[2], lt[2], idx[2];
		uint32_t nabs[2], nval[2], nidx[2];
		uint32_t r;

		coeff[0] = src[0][i];
		_sca_gap(0, 0);
		coeff[1] = src[1][i];
		_sca_abs(rng, absv, val, coeff);
		mp_crypto_mask_sub(rng, diff, best_abs, absv);
		{
			uint32_t sb[2];

			sb[0] = diff[0] >> 31;
			_sca_gap(0, 0);
			sb[1] = diff[1] >> 31;
			_sca_bit_mask(rng, lt, sb);
			mp_crypto_wipe(sb, sizeof(sb));
		}
		r = mp_crypto_mask_word(rng);
		idx[0] = i ^ r;
		idx[1] = r;
		_sca_select(rng, nabs, lt, absv, best_abs);
		_sca_select(rng, nval, lt, val, best_val);
		_sca_select(rng, nidx, lt, idx, best_idx);
		best_abs[0] = nabs[0];
		_sca_gap(0, 0);
		best_abs[1] = nabs[1];
		best_val[0] = nval[0];
		_sca_gap(0, 0);
		best_val[1] = nval[1];
		best_idx[0] = nidx[0];
		_sca_gap(0, 0);
		best_idx[1] = nidx[1];
	}
	{
		uint32_t b[2];

		b[0] = (best_idx[0] & 127u) | ((best_val[0] >> 31) << 7);
		_sca_gap(0, 0);
		b[1] = (best_idx[1] & 127u) | ((best_val[1] >> 31) << 7);
		mp_crypto_mask_refresh(rng, b);
		*b0 = (uint8_t)b[0];
		_sca_gap(0, 0);
		*b1 = (uint8_t)b[1];
		MP_CRYPTO_MASK_PROBE(b[0]);
		mp_crypto_wipe(b, sizeof(b));
	}
	mp_crypto_wipe(best_abs, sizeof(best_abs));
	mp_crypto_wipe(best_val, sizeof(best_val));
	mp_crypto_wipe(best_idx, sizeof(best_idx));
}

static void _sca_eval(uint32_t y[2], const uint32_t poly[][2], int deg, uint8_t x) {
	int i;
	uint32_t y0 = 0, y1 = 0;

	for(i = deg; i >= 0; i--)
		y0 = _gf_mul((uint8_t)y0, x) ^ (poly[i][0] & 0xffu);
	_sca_gap(0, 0);
	for(i = deg; i >= 0; i--)
		y1 = _gf_mul((uint8_t)y1, x) ^ (poly[i][1] & 0xffu);
	y[0] = y0;
	_sca_gap(0, 0);
	y[1] = y1;
}

static void _sca_rs_syndrome(mp_crypto_mask_rng_t *rng, uint32_t S[30][2], const uint32_t c[][2]) {
	int i, j, k;

	_gf_table();
	_sca_order(rng, 30u);
	for(k = 0; k < 30; k++) {
		uint8_t x;
		uint32_t y0 = 0, y1 = 0;

		i = (int)_sca_idx((unsigned)k);
		x = _exp[i + 1];

		for(j = _N1 - 1; j >= 0; j--)
			y0 = _gf_mul((uint8_t)y0, x) ^ (c[j][0] & 0xffu);
		_sca_gap(0, 0);
		for(j = _N1 - 1; j >= 0; j--)
			y1 = _gf_mul((uint8_t)y1, x) ^ (c[j][1] & 0xffu);
		S[i][0] = y0;
		_sca_gap(0, 0);
		S[i][1] = y1;
	}
}

static void _sca_rs_elp(mp_crypto_mask_rng_t *rng, uint32_t sigma[16][2], const uint32_t S[30][2]) {
	uint32_t sig[16][2], X[16][2], copy[16][2];
	uint32_t deg[2], deg_p[2], pp[2], d_p[2], d[2];
	int mu, i;

	memset(sig, 0, sizeof(sig));
	memset(X, 0, sizeof(X));
	sig[0][0] = 1;
	X[1][0] = 1;
		d[0] = S[0][0];
		_sca_gap(0, 0);
		d[1] = S[0][1];
	deg[0] = 0;
	deg[1] = 0;
	deg_p[0] = 0;
	deg_p[1] = 0;
	pp[0] = 0xffffu;
	pp[1] = 0;
	d_p[0] = 1;
	d_p[1] = 0;
	for(mu = 0; mu < 30; mu++) {
		uint32_t deg_copy[2], dd[2], inv[2], deg_X[2], deg_Xsp[2];
		uint32_t mask1[2], mask2[2], mask12[2], diff[2];
		uint32_t mu_s[2];

		deg_copy[0] = deg[0];
		_sca_gap(0, 0);
		deg_copy[1] = deg[1];
		_sca_gf_inv(rng, inv, d_p);
		_sca_gf_mul(rng, dd, d, inv);
		mu_s[0] = (uint32_t)mu;
		mu_s[1] = 0;
		mp_crypto_mask_sub(rng, diff, mu_s, pp);
		deg_X[0] = diff[0] & 0xffffu;
		_sca_gap(0, 0);
		deg_X[1] = diff[1] & 0xffffu;
		mp_crypto_mask_add(rng, deg_Xsp, deg_X, deg_p);
		deg_Xsp[0] &= 0xffffu;
		_sca_gap(0, 0);
		deg_Xsp[1] &= 0xffffu;
		_sca_nz_mask(rng, mask1, d);
		mp_crypto_mask_sub(rng, diff, deg, deg_Xsp);
		{
			uint32_t sb[2];

			sb[0] = diff[0] >> 31;
			_sca_gap(0, 0);
			sb[1] = diff[1] >> 31;
			_sca_bit_mask(rng, mask2, sb);
			mp_crypto_wipe(sb, sizeof(sb));
		}
		mp_crypto_mask_and(rng, mask12, mask1, mask2);
		memcpy(copy, sig, sizeof(sig));
		for(i = 1; i <= _DELTA; i++) {
			uint32_t prod[2];

			if(i > mu + 1)
				continue;
			_sca_gf_mul(rng, prod, dd, X[i]);
			sig[i][0] ^= prod[0];
			_sca_gap(0, 0);
			sig[i][1] ^= prod[1];
		}
		_sca_select(rng, deg, mask12, deg_Xsp, deg);
		if(mu == 29)
			break;
		_sca_select(rng, pp, mask12, mu_s, pp);
		_sca_select(rng, d_p, mask12, d, d_p);
		for(i = _DELTA; i > 0; i--)
			_sca_select(rng, X[i], mask12, copy[i - 1], X[i - 1]);
		_sca_select(rng, deg_p, mask12, deg_copy, deg_p);
		d[0] = S[mu + 1][0] & 0xffu;
		_sca_gap(0, 0);
		d[1] = S[mu + 1][1] & 0xffu;
		for(i = 1; i <= _DELTA; i++) {
			uint32_t prod[2];

			if(i > mu + 1)
				continue;
			_sca_gf_mul(rng, prod, sig[i], S[mu + 1 - i]);
			d[0] ^= prod[0];
			_sca_gap(0, 0);
			d[1] ^= prod[1];
		}
		d[0] &= 0xffu;
		_sca_gap(0, 0);
		d[1] &= 0xffu;
	}
	for(i = 0; i < 16; i++)
		sigma[i][0] = sig[i][0] & 0xffu;
	_sca_gap(0, 0);
	for(i = 0; i < 16; i++)
		sigma[i][1] = sig[i][1] & 0xffu;
	mp_crypto_wipe(sig, sizeof(sig));
	mp_crypto_wipe(X, sizeof(X));
	mp_crypto_wipe(copy, sizeof(copy));
	mp_crypto_wipe(deg, sizeof(deg));
	mp_crypto_wipe(deg_p, sizeof(deg_p));
	mp_crypto_wipe(pp, sizeof(pp));
	mp_crypto_wipe(d_p, sizeof(d_p));
	mp_crypto_wipe(d, sizeof(d));
}

static void _sca_rs_decode(mp_crypto_mask_rng_t *rng, uint8_t m0[16], uint8_t m1[16], uint32_t cdw[46][2]) {
	uint32_t S[30][2], sigma[16][2], w[30][2];
	int i, k, j;

	_sca_rs_syndrome(rng, S, cdw);
	MP_CRYPTO_MASK_PROBE(S[0][0]);
	_sca_rs_elp(rng, sigma, S);
	memset(w, 0, sizeof(w));
	for(i = 0; i <= _DELTA; i++) {
		for(k = 0; k < 30 - i; k++) {
			uint32_t prod[2];

			_sca_gf_mul(rng, prod, sigma[i], S[k]);
			w[i + k][0] ^= prod[0];
			_sca_gap(0, 0);
			w[i + k][1] ^= prod[1];
		}
	}
	_sca_order(rng, _N1);
	for(k = 0; k < _N1; k++) {
		unsigned ei;
		uint8_t x, xp;
		uint32_t yv[2], num[2], den[2], inv[2], err[2], zm[2], masked[2];
		int t;

		j = (int)_sca_idx((unsigned)k);
		ei = 255u - (unsigned)j;
		if(ei == 255u)
			ei = 0;
		x = _exp[ei];
		_sca_eval(yv, sigma, _DELTA, x);
		_sca_eval(num, w, 29, x);
		den[0] = 0;
		xp = 1;
		for(t = 0; t < _DELTA; t++) {
			if((t + 1) & 1)
				den[0] ^= _gf_mul((uint8_t)(sigma[t + 1][0] & 0xffu), xp);
			xp = _gf_mul(xp, x);
		}
		_sca_gap(0, 0);
		den[1] = 0;
		xp = 1;
		for(t = 0; t < _DELTA; t++) {
			if((t + 1) & 1)
				den[1] ^= _gf_mul((uint8_t)(sigma[t + 1][1] & 0xffu), xp);
			xp = _gf_mul(xp, x);
		}
		_sca_gf_inv(rng, inv, den);
		_sca_gf_mul(rng, err, num, inv);
		_sca_eq_mask(rng, zm, yv, (uint32_t[2]){ 0, 0 });
		mp_crypto_mask_and(rng, masked, err, zm);
		cdw[j][0] ^= masked[0];
		_sca_gap(0, 0);
		cdw[j][1] ^= masked[1];
		cdw[j][0] &= 0xffu;
		_sca_gap(0, 0);
		cdw[j][1] &= 0xffu;
	}
	for(i = 0; i < _MSG; i++)
		m0[i] = (uint8_t)cdw[_N1 - _MSG + i][0];
	_sca_gap(0, 0);
	for(i = 0; i < _MSG; i++)
		m1[i] = (uint8_t)cdw[_N1 - _MSG + i][1];
	MP_CRYPTO_MASK_PROBE(m0[0]);
	mp_crypto_wipe(S, sizeof(S));
	mp_crypto_wipe(sigma, sizeof(sigma));
	mp_crypto_wipe(w, sizeof(w));
}

static void _sca_decode(mp_crypto_mask_rng_t *rng, uint8_t m0[16], uint8_t m1[16], const uint64_t *c0, const uint64_t *c1) {
	uint32_t cdw[46][2];
	unsigned i, k;

	_sca_order(rng, _N1);
	for(k = 0; k < _N1; k++) {
		uint8_t b0, b1;

		i = _sca_idx(k);
		_sca_rm_symbol(rng, &b0, &b1, c0, c1, i);
		cdw[i][0] = b0;
		_sca_gap(0, 0);
		cdw[i][1] = b1;
	}
	_sca_rs_decode(rng, m0, m1, cdw);
	mp_crypto_wipe(cdw, sizeof(cdw));
}

static void _sca_xof(mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, unsigned inlen, const uint8_t *pub, unsigned publen, const uint8_t *pub2, unsigned pub2len, uint8_t dom, uint8_t *out0, uint8_t *out1, unsigned outlen) {
	mp_crypto_mask_keccak_t ctx;
	uint8_t d = dom;

	mp_crypto_mask_keccak_init(&ctx, 136, 0x1fu);
	if(inlen)
		mp_crypto_mask_keccak_absorb(&ctx, rng, in0, in1, inlen);
	if(pub && publen)
		mp_crypto_mask_keccak_absorb(&ctx, rng, pub, 0, publen);
	if(pub2 && pub2len)
		mp_crypto_mask_keccak_absorb(&ctx, rng, pub2, 0, pub2len);
	mp_crypto_mask_keccak_absorb(&ctx, rng, &d, 0, 1);
	mp_crypto_mask_keccak_squeeze(&ctx, rng, out0, out1, outlen);
	mp_crypto_mask_keccak_wipe(&ctx);
}

static void _sca_open(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, unsigned inlen, uint8_t dom) {
	uint8_t d = dom;

	mp_crypto_mask_keccak_init(ctx, 136, 0x1fu);
	mp_crypto_mask_keccak_absorb(ctx, rng, in0, in1, inlen);
	mp_crypto_mask_keccak_absorb(ctx, rng, &d, 0, 1);
}

/* out must hold len rounded up to a multiple of 8: a short tail still consumes the block, as _squeeze does. */
static void _sca_take(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1, unsigned len) {
	unsigned whole = len & ~7u;
	unsigned rem = len & 7u;
	unsigned take = whole + (rem ? 8u : 0u);

	mp_crypto_mask_keccak_squeeze(ctx, rng, out0, out1, take);
}

static void _xor_into(uint64_t *o, const uint64_t *a) {
	uint32_t i;

	for(i = 0; i < _NW; i++)
		o[i] ^= a[i];
}

static void _sca_codeword(uint64_t *out, const uint8_t msg[16]) {
	uint8_t rs[_N1];

	memset(out, 0, _NW * 8u);
	_rs_encode(rs, msg);
	_rm_encode(out, rs);
	out[_NW - 1] = 0;
	_sca_gap(rs, sizeof(rs));
}

static void _sca_absorb_vec(mp_crypto_mask_rng_t *rng, uint32_t diff[2], const uint64_t *s0, const uint64_t *s1, const uint8_t *ct, unsigned nbytes) {
	unsigned i;

	for(i = 0; i < nbytes; i++)
		_bytes[i] = (uint8_t)(_byte_at(s0, i) ^ ct[i]);
	_sca_gap(0, 0);
	for(i = 0; i < nbytes; i++)
		_bytes2[i] = _byte_at(s1, i);
	_sca_gap(0, 0);
	{
		unsigned nwords = nbytes >> 2;
		unsigned n = nwords + ((nbytes & 3u) ? 1u : 0u);
		unsigned k;

		/* OR of the words is zero exactly when every byte matches. */
		_sca_order(rng, n);
		for(k = 0; k < n; k++) {
			unsigned off = _sca_idx(k) << 2;
			uint32_t d[2], o[2];

			d[0] = _sca_pack(_bytes, off, nbytes);
			_sca_gap(0, 0);
			d[1] = _sca_pack(_bytes2, off, nbytes);
			_sca_or(rng, o, diff, d);
			diff[0] = o[0];
			_sca_gap(0, 0);
			diff[1] = o[1];
		}
	}
	_sca_gap(_bytes, nbytes);
	_sca_gap(_bytes2, nbytes);
}

/* All-ones when the Boolean word is nonzero, else zero. The fold is
 * mp_crypto_mask_is_zero up to the step that opens the bit. */
static void _sca_reject_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2]) {
	uint32_t y[2], t[2];
	unsigned sh;

	y[0] = ~x[0];
	y[1] = x[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	y[0] = (y[0] & 1u) ^ 1u;
	_sca_gap(0, 0);
	y[1] &= 1u;
	_sca_bit_mask(rng, m, y);
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
}

/* src becomes the pair (src ^ r, r). The two shares are not combined. */
static void _sca_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *src, unsigned n) {
	uint8_t r[MP_CRYPTO_HQC_SEED_BYTES];
	unsigned i;

	mp_crypto_mask_fill(rng, r, n);
	for(i = 0; i < n; i++)
		a[i] = (uint8_t)(src[i] ^ r[i]);
	_sca_gap(0, 0);
	for(i = 0; i < n; i++)
		b[i] = r[i];
	_sca_gap(r, n);
}

/* Public polynomial: the two shares are combined because the caller is given that value. */
static void _sca_open_poly(uint8_t *out, unsigned nbytes, const uint64_t *a, const uint64_t *b) {
	unsigned w;

	for(w = 0; w < _NW; w++)
		_ext[w] = a[w];
	_sca_gap(0, 0);
	for(w = 0; w < _NW; w++)
		_ext[w] = _sca_b64(_ext[w] ^ b[w]);
	_ext[_NW - 1] &= (uint64_t)_RED;
	_store(out, nbytes, _ext);
	_sca_gap(_ext, _NW * sizeof(uint64_t));
}

/**
 * Re-encrypt the shared message. opened NULL compares with ct: mask is all
 * ones when the ciphertext does not match, else zero. opened non-NULL
 * opens u and v into that buffer (no salt). On return _v0.._v6 are scratch.
 * r1, r2 and e are not kept.
 */
static void _sca_reencrypt(mp_crypto_mask_rng_t *rng, const uint8_t m0[16], const uint8_t m1[16], const uint8_t *pk, const uint8_t *salt, const uint8_t *ct, uint8_t *opened, uint32_t mask[2]) {
	mp_crypto_mask_keccak_t ctx;
	uint8_t theta0[64], theta1[64];
	uint32_t diff[2];

	_sca_xof(rng, m0, m1, _MSG, pk, MP_CRYPTO_HQC_PUB, salt, 16, _DOM_G, theta0, theta1, 64);
	_sca_open(&ctx, rng, theta0, theta1, _SEED, _DOM_XOF);
	mp_crypto_wipe(theta0, sizeof(theta0));
	_sca_gap(0, 0);
	mp_crypto_wipe(theta1, sizeof(theta1));
	_sca_take(&ctx, rng, _sca_rnd[0], _sca_rnd[1], 4u * _OMEGA_R);
	_sca_sample(rng, _sca_rnd[0], _sca_rnd[1], _v0, _v1, _OMEGA_R);
	_sca_take(&ctx, rng, _sca_rnd[0], _sca_rnd[1], 4u * _OMEGA_R);
	_sca_sample(rng, _sca_rnd[0], _sca_rnd[1], _v2, _v3, _OMEGA_R);
	_sca_take(&ctx, rng, _sca_rnd[0], _sca_rnd[1], 4u * _OMEGA_R);
	_sca_sample(rng, _sca_rnd[0], _sca_rnd[1], _v4, _v5, _OMEGA_R);
	mp_crypto_mask_keccak_wipe(&ctx);
	/* h is public, from the public seed */
	_xof_init(pk, _SEED);
	_random(_v6);
	_sca_mul_vec(_sca_acc, _v6, _v2);
	_xor_into(_sca_acc, _v0);
	memcpy(_v0, _sca_acc, _NW * sizeof(uint64_t));
	_sca_mul_vec(_sca_acc, _v6, _v3);
	_xor_into(_sca_acc, _v1);
	if(opened)
		_sca_open_poly(opened, _UBYTES, _v0, _sca_acc);
	else {
		diff[0] = 0;
		diff[1] = 0;
		_sca_absorb_vec(rng, diff, _v0, _sca_acc, ct, _UBYTES);
	}
	_sca_codeword(_v0, m0);
	_sca_codeword(_v1, m1);
	_load(_v6, pk + _SEED, _UBYTES);
	_sca_mul_vec(_sca_acc, _v6, _v2);
	_xor_into(_sca_acc, _v4);
	_xor_into(_sca_acc, _v0);
	memcpy(_v4, _sca_acc, _NW * sizeof(uint64_t));
	_sca_mul_vec(_sca_acc, _v6, _v3);
	_xor_into(_sca_acc, _v5);
	_xor_into(_sca_acc, _v1);
	if(opened)
		_sca_open_poly(opened + _UBYTES, _VBYTES, _v4, _sca_acc);
	else {
		_sca_absorb_vec(rng, diff, _v4, _sca_acc, ct + _UBYTES, _VBYTES);
		MP_CRYPTO_MASK_PROBE(diff[0]);
		_sca_reject_mask(rng, mask, diff);
		mp_crypto_wipe(diff, sizeof(diff));
	}
}

/* priv holds the standard layout in a buffer of the masked size. */
static void _sca_mask_inplace(mp_crypto_mask_rng_t *rng, uint8_t *sk) {
	uint8_t seed[MP_CRYPTO_HQC_SEED_BYTES];
	uint8_t sigma[MP_CRYPTO_HQC_MSG];
	uint8_t r[MP_CRYPTO_HQC_SEED_BYTES];
	unsigned i;

	memcpy(seed, sk, sizeof(seed));
	memcpy(sigma, sk + _SEED, sizeof(sigma));
	memmove(sk + _OFF_PK, sk + _SEED + _MSG, MP_CRYPTO_HQC_PUB);
	mp_crypto_mask_fill(rng, r, sizeof(seed));
	for(i = 0; i < sizeof(seed); i++) {
		sk[i] = (uint8_t)(seed[i] ^ r[i]);
		sk[_OFF_S1 + i] = r[i];
	}
	mp_crypto_mask_fill(rng, r, sizeof(sigma));
	for(i = 0; i < sizeof(sigma); i++) {
		sk[_OFF_G0 + i] = (uint8_t)(sigma[i] ^ r[i]);
		sk[_OFF_G1 + i] = r[i];
	}
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(sigma, sizeof(sigma));
	mp_crypto_wipe(r, sizeof(r));
}

static void _sca_join(uint8_t *plain, const uint8_t *sk) {
	unsigned i;

	for(i = 0; i < MP_CRYPTO_HQC_SEED_BYTES; i++)
		plain[i] = (uint8_t)(sk[i] ^ sk[_OFF_S1 + i]);
	for(i = 0; i < MP_CRYPTO_HQC_MSG; i++)
		plain[_SEED + i] = (uint8_t)(sk[_OFF_G0 + i] ^ sk[_OFF_G1 + i]);
	memcpy(plain + _SEED + _MSG, sk + _OFF_PK, MP_CRYPTO_HQC_PUB);
}

static mp_ret_t _hqc_keypair_sca(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_mask_rng_t rng;
	const uint8_t *in = seed;
	uint8_t *sk = priv;
	uint8_t *pk = pub;
	uint8_t seed0[MP_CRYPTO_HQC_SEED_BYTES], seed1[MP_CRYPTO_HQC_SEED_BYTES];
	uint8_t sig0[MP_CRYPTO_HQC_MSG], sig1[MP_CRYPTO_HQC_MSG];
	uint8_t fresh[_OFF_PK];

	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_HQC_SEED)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	_sca_split(&rng, seed0, seed1, in, _SEED);
	_sca_split(&rng, sig0, sig1, in + _SEED, _MSG);
	_sca_xof(&rng, seed0, seed1, _SEED, 0, 0, 0, 0, _DOM_XOF, _sca_rnd[0], _sca_rnd[1], 2u * 4u * _OMEGA);
	_sca_sample(&rng, _sca_rnd[0], _sca_rnd[1], _v0, _v1, _OMEGA);
	_sca_sample(&rng, _sca_rnd[0] + 4u * _OMEGA, _sca_rnd[1] + 4u * _OMEGA, _v2, _v3, _OMEGA);
	_sca_gap(_sca_rnd, sizeof(_sca_rnd));
	_xof_init(in + _SEED + _MSG, _SEED);
	_random(_v6);
	_sca_mul_vec(_v4, _v6, _v2);
	_xor_into(_v4, _v0);
	/* The second product is the other share of y. A fresh word sits between the two probes. */
	_sca_mul_probe = 0;
	_sca_mul_vec(_v5, _v6, _v3);
	_sca_mul_probe = 1;
	MP_CRYPTO_MASK_PROBE(mp_crypto_mask_word(&rng));
	_xor_into(_v5, _v1);
	memcpy(pk, in + _SEED + _MSG, _SEED);
	_sca_open_poly(pk + _SEED, _UBYTES, _v4, _v5);
	_sca_refresh_bytes(&rng, seed0, seed1, MP_CRYPTO_HQC_SEED_BYTES);
	_sca_refresh_bytes(&rng, sig0, sig1, MP_CRYPTO_HQC_MSG);
	memcpy(fresh, seed0, _SEED);
	_sca_gap(0, 0);
	memcpy(fresh + _OFF_S1, seed1, _SEED);
	_sca_gap(0, 0);
	memcpy(fresh + _OFF_G0, sig0, _MSG);
	_sca_gap(0, 0);
	memcpy(fresh + _OFF_G1, sig1, _MSG);
	memcpy(sk, fresh, _OFF_PK);
	memcpy(sk + _OFF_PK, pk, MP_CRYPTO_HQC_PUB);
	mp_crypto_wipe(fresh, sizeof(fresh));
	mp_crypto_wipe(seed0, sizeof(seed0));
	mp_crypto_wipe(seed1, sizeof(seed1));
	mp_crypto_wipe(sig0, sizeof(sig0));
	mp_crypto_wipe(sig1, sizeof(sig1));
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#if MP_CRYPTO_SCA_ENCAPS
static unsigned int _hqc_encaps_shares(mp_crypto_mask_rng_t *rng, const uint8_t *pub, const uint8_t m0[_MSG], const uint8_t m1[_MSG], const uint8_t salt[16], uint8_t *ss, uint8_t *ct) {
	uint8_t out0[MP_CRYPTO_HQC_SS], out1[MP_CRYPTO_HQC_SS];
	unsigned i;

	_sca_reencrypt(rng, m0, m1, pub, salt, 0, ct, 0);
	memcpy(ct + _UV, salt, 16);
	_sca_xof(rng, m0, m1, _MSG, ct, _UV, 0, 0, _DOM_K, out0, out1, MP_CRYPTO_HQC_SS);
	for(i = 0; i < MP_CRYPTO_HQC_SS; i++)
		ss[i] = out0[i];
	_sca_gap(out0, sizeof(out0));
	for(i = 0; i < MP_CRYPTO_HQC_SS; i++)
		ss[i] ^= out1[i];
	mp_crypto_wipe(out1, sizeof(out1));
	_sca_wipe_bufs();
	_wipe();
	return(MP_CRYPTO_HQC_CT);
}

static unsigned int _hqc_encaps_sca(const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	mp_crypto_mask_rng_t rng;
	const uint8_t *in = coins;
	uint8_t m0[_MSG], m1[_MSG];

	if(!pub || !coins || !ss || !ct || coinslen < MP_CRYPTO_HQC_COINS)
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	_sca_split(&rng, m0, m1, in, _MSG);
	_hqc_encaps_shares(&rng, pub, m0, m1, in + _MSG, ss, ct);
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_mask_stop(&rng);
	return(MP_CRYPTO_HQC_CT);
}

static unsigned int _hqc_encaps_rng_sca(const void *pub, uint8_t *ss, uint8_t *ct) {
	mp_crypto_mask_rng_t rng;
	uint8_t m0[_MSG], m1[_MSG], salt[16];
	unsigned int ret = 0;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	if(mp_crypto_rng_bytes(m0, _MSG) != TRUE)
		goto out;
	mp_crypto_mask_fill(&rng, m1, _MSG);
	if(mp_crypto_rng_bytes(salt, sizeof(salt)) != TRUE)
		goto out;
	ret = _hqc_encaps_shares(&rng, pub, m0, m1, salt, ss, ct);
out:
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(salt, sizeof(salt));
	mp_crypto_mask_stop(&rng);
	return(ret);
}
#endif

/* k = k' ^ (mask & (k' ^ s)), share by share. mask is 0 or all ones. */
static void _sca_select_msg(mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, const uint8_t *s0, const uint8_t *s1, const uint32_t mask[2]) {
	uint32_t d0[4], d1[4], k0[4], k1[4];
	unsigned i;

	for(i = 0; i < 4u; i++) {
		k0[i] = _sca_load32(m0 + 4u * i);
		d0[i] = k0[i] ^ _sca_load32(s0 + 4u * i);
	}
	_sca_gap(0, 0);
	for(i = 0; i < 4u; i++) {
		k1[i] = _sca_load32(m1 + 4u * i);
		d1[i] = k1[i] ^ _sca_load32(s1 + 4u * i);
	}
	_sca_gap(0, 0);
	for(i = 0; i < 4u; i++) {
		uint32_t d[2], t[2];

		d[0] = d0[i];
		_sca_gap(0, 0);
		d[1] = d1[i];
		mp_crypto_mask_and(rng, t, d, mask);
		k0[i] = mp_ct_barrier(k0[i] ^ t[0]);
		_sca_gap(0, 0);
		k1[i] = mp_ct_barrier(k1[i] ^ t[1]);
		mp_crypto_wipe(d, sizeof(d));
		mp_crypto_wipe(t, sizeof(t));
	}
	for(i = 0; i < 4u; i++)
		_sca_store32(m0 + 4u * i, k0[i]);
	_sca_gap(0, 0);
	for(i = 0; i < 4u; i++)
		_sca_store32(m1 + 4u * i, k1[i]);
	_sca_gap(d0, sizeof(d0));
	_sca_gap(d1, sizeof(d1));
	_sca_gap(k0, sizeof(k0));
	_sca_gap(k1, sizeof(k1));
}

/**
 * Masked decapsulation. The shared secret is unmasked only as the 64 bytes
 * written for the caller. Refreshed key shares stay in scratch until that
 * succeeds, then one copy writes them back, or into priv_out when that
 * buffer is a different key. priv_out NULL, or the same buffer as priv,
 * is the in-place refresh. A failure of the mask generator writes nothing
 * and leaves both buffers as they were.
 */
static mp_bool_t _hqc_decaps_sca(void *priv, void *priv_out, const void *ct, unsigned int ctlen, uint8_t *ss) {
	mp_crypto_mask_rng_t rng;
	uint8_t *sk = priv;
	const uint8_t *pk, *in = ct;
	uint8_t fresh[_OFF_PK];
	uint8_t *seed0, *seed1, *sig0, *sig1;
	uint8_t m0[_MSG], m1[_MSG], salt[16];
	uint8_t out0[MP_CRYPTO_HQC_SS], out1[MP_CRYPTO_HQC_SS];
	uint32_t sel[2];
	unsigned i;
	mp_bool_t ok = NO;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_HQC_CT)
		return(NO);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	seed0 = fresh;
	seed1 = fresh + _OFF_S1;
	sig0 = fresh + _OFF_G0;
	sig1 = fresh + _OFF_G1;
	memcpy(seed0, sk, MP_CRYPTO_HQC_SEED_BYTES);
	memcpy(sig0, sk + _OFF_G0, MP_CRYPTO_HQC_MSG);
	_sca_gap(0, 0);
	memcpy(seed1, sk + _OFF_S1, MP_CRYPTO_HQC_SEED_BYTES);
	memcpy(sig1, sk + _OFF_G1, MP_CRYPTO_HQC_MSG);
	_sca_refresh_bytes(&rng, seed0, seed1, MP_CRYPTO_HQC_SEED_BYTES);
	_sca_refresh_bytes(&rng, sig0, sig1, MP_CRYPTO_HQC_MSG);
	pk = sk + _OFF_PK;
	memcpy(salt, in + _UV, 16);
	_sca_xof(&rng, seed0, seed1, _SEED, 0, 0, 0, 0, _DOM_XOF, _sca_rnd[0], _sca_rnd[1], 2u * 4u * _OMEGA);
	_sca_sample(&rng, _sca_rnd[0] + 4u * _OMEGA, _sca_rnd[1] + 4u * _OMEGA, _v1, _v2, _OMEGA);
	_load(_v0, in, _UBYTES);
	_sca_mul_vec(_v3, _v0, _v1);
	_sca_mul_vec(_v4, _v0, _v2);
	_load(_v5, in + _UBYTES, _VBYTES);
	_xor_into(_v3, _v5);
	_sca_decode(&rng, m0, m1, _v3, _v4);
	_sca_reencrypt(&rng, m0, m1, pk, salt, in, 0, sel);
	_sca_select_msg(&rng, m0, m1, sig0, sig1, sel);
	_sca_xof(&rng, m0, m1, _MSG, in, _UV, 0, 0, _DOM_K, out0, out1, MP_CRYPTO_HQC_SS);
	for(i = 0; i < MP_CRYPTO_HQC_SS; i++)
		ss[i] = out0[i];
	_sca_gap(out0, sizeof(out0));
	for(i = 0; i < MP_CRYPTO_HQC_SS; i++)
		ss[i] ^= out1[i];
	if(priv_out && priv_out != sk) {
		memcpy(priv_out, fresh, _OFF_PK);
		memcpy((uint8_t *)priv_out + _OFF_PK, pk, MP_CRYPTO_HQC_PUB);
	} else
		memcpy(sk, fresh, _OFF_PK);
	ok = YES;
	mp_crypto_wipe(fresh, sizeof(fresh));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(salt, sizeof(salt));
	mp_crypto_wipe(out1, sizeof(out1));
	mp_crypto_wipe(sel, sizeof(sel));
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
	return(ok);
}

mp_ret_t mp_crypto_hqc_priv_import(void *priv, unsigned int privsize, const void *plain, unsigned int plainlen) {
	mp_crypto_mask_rng_t rng;

	if(!priv || !plain || privsize < MP_CRYPTO_HQC_PRIV || plainlen != MP_CRYPTO_HQC_PRIV_PLAIN)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	memmove(priv, plain, MP_CRYPTO_HQC_PRIV_PLAIN);
	_sca_mask_inplace(&rng, priv);
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

mp_ret_t mp_crypto_hqc_priv_export(const void *priv, unsigned int privlen, void *plain, unsigned int plainsize) {
	if(!priv || !plain || privlen != MP_CRYPTO_HQC_PRIV || plainsize < MP_CRYPTO_HQC_PRIV_PLAIN)
		return(FALSE);
	_sca_join(plain, priv);
	return(TRUE);
}

#ifdef MP_HOST_TEST

static uint32_t _mix32(uint32_t *s) {
	*s = *s * 1664525u + 1013904223u;
	return(*s);
}

static mp_bool_t _words_eq(const uint64_t *a, const uint64_t *b) {
	return(memcmp(a, b, _NW * sizeof(uint64_t)) == 0 ? YES : NO);
}

static void _set_bit(uint64_t *v, uint32_t bit) {
	memset(v, 0, _NW * sizeof(uint64_t));
	v[bit >> 6] = 1ull << (bit & 63u);
}

static mp_bool_t _sca_algebra_ok(void) {
	mp_crypto_mask_rng_t rng;
	uint8_t seed[40], rnd[300], rnd0[300], rnd1[300];
	uint8_t msg[16], m0[16], m1[16], back0[16], back1[16], ref[46], refm[16];
	uint32_t sup[5];
	uint32_t s = 0xA5A5A5A5u;
	unsigned i;
	mp_bool_t ok = NO;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	for(i = 0; i < 40u; i++)
		seed[i] = (uint8_t)(0x30u + i);
	_xof_init(seed, 40);
	_fixed(_sup, _v0, _OMEGA);
	_xof_init(seed, 40);
	_squeeze(rnd, 4u * _OMEGA);
	memset(rnd1, 0, 4u * _OMEGA);
	_sca_sample(&rng, rnd, rnd1, _v1, _v2, _OMEGA);
	for(i = 0; i < _NW; i++) {
		if((_v1[i] ^ _v2[i]) != _v0[i]) {
			mp_printk("HQC SCA algebra: sampler\n");
			goto done;
		}
	}
	for(i = 0; i < 4u * _OMEGA; i++) {
		uint8_t m = (uint8_t)_mix32(&s);

		rnd0[i] = (uint8_t)(rnd[i] ^ m);
		rnd1[i] = m;
	}
	_sca_sample(&rng, rnd0, rnd1, _v1, _v2, _OMEGA);
	for(i = 0; i < _NW; i++) {
		if((_v1[i] ^ _v2[i]) != _v0[i]) {
			mp_printk("HQC SCA algebra: sampler shares\n");
			goto done;
		}
	}
	for(i = 0; i < 40u; i++)
		seed[i] = (uint8_t)(0x90u + i);
	_xof_init(seed, 40);
	_fixed(_sup, _v0, _OMEGA_R);
	_xof_init(seed, 40);
	_squeeze(rnd, 4u * _OMEGA_R);
	memset(rnd1, 0, 4u * _OMEGA_R);
	_sca_sample(&rng, rnd, rnd1, _v1, _v2, _OMEGA_R);
	for(i = 0; i < _NW; i++) {
		if((_v1[i] ^ _v2[i]) != _v0[i]) {
			mp_printk("HQC SCA algebra: sampler 75\n");
			goto done;
		}
	}
	for(i = 0; i < 16u; i++) {
		msg[i] = (uint8_t)(0x10u + i);
		m0[i] = (uint8_t)(msg[i] ^ (uint8_t)(i * 3u));
		m1[i] = (uint8_t)(i * 3u);
	}
	memset(_v0, 0, sizeof(_v0));
	memset(_v1, 0, sizeof(_v1));
	memset(_v2, 0, sizeof(_v2));
	_code_encode(_v0, msg);
	_sca_codeword(_v1, m0);
	_sca_codeword(_v2, m1);
	for(i = 0; i < _NW; i++) {
		if((_v1[i] ^ _v2[i]) != _v0[i]) {
			mp_printk("HQC SCA algebra: codeword\n");
			goto done;
		}
	}
	memset(_v5, 0, sizeof(_v5));
	_rm_decode(ref, _v0);
	_sca_rm_symbol(&rng, &back0[0], &back1[0], _v0, _v5, 0);
	if((uint8_t)(back0[0] ^ back1[0]) != ref[0]) {
		mp_printk("HQC SCA algebra: rm symbol %02x %02x\n", (unsigned)(back0[0] ^ back1[0]), (unsigned)ref[0]);
		goto done;
	}
	_set_bit(_v4, 0);
	for(i = 0; i < _NW; i++)
		_v5[i] = 0x123456789abcdef0ull ^ ((uint64_t)i * 0x0101010101010101ull);
	_v5[_NW - 1] &= (uint64_t)_RED;
	sup[0] = 0;
	_mul(_v6, _v5, sup, 1);
	_sca_mul_vec(_sca_acc, _v5, _v4);
	if(_words_eq(_sca_acc, _v6) != YES) {
		mp_printk("HQC SCA algebra: mul bit0\n");
		goto done;
	}
	_set_bit(_v4, _N - 1u);
	sup[0] = _N - 1u;
	_mul(_v6, _v5, sup, 1);
	_sca_mul_vec(_sca_acc, _v5, _v4);
	if(_words_eq(_sca_acc, _v6) != YES) {
		mp_printk("HQC SCA algebra: mul last\n");
		goto done;
	}
	_set_bit(_v4, 0);
	_v4[0] |= 2ull;
	_v4[1] |= 1ull << 16;
	sup[0] = 0;
	sup[1] = 1;
	sup[2] = 80;
	_mul(_v6, _v5, sup, 3);
	for(i = 0; i < _NW; i++) {
		uint64_t r = ((uint64_t)_mix32(&s) << 32) | _mix32(&s);

		_v1[i] = _v4[i] ^ r;
		_v2[i] = r;
	}
	_v1[_NW - 1] &= (uint64_t)_RED;
	_v2[_NW - 1] &= (uint64_t)_RED;
	_sca_mul_vec(_v0, _v5, _v1);
	_sca_mul_vec(_sca_acc, _v5, _v2);
	for(i = 0; i < _NW; i++)
		_v0[i] ^= _sca_acc[i];
	if(_words_eq(_v0, _v6) != YES) {
		mp_printk("HQC SCA algebra: mul shares\n");
		goto done;
	}
	for(i = 0; i < 16u; i++)
		msg[i] = (uint8_t)(0x40u + i);
	memset(_v0, 0, sizeof(_v0));
	_code_encode(_v0, msg);
	_code_decode(refm, _v0);
	memset(_v5, 0, sizeof(_v5));
	_sca_decode(&rng, back0, back1, _v0, _v5);
	for(i = 0; i < 16u; i++) {
		if((uint8_t)(back0[i] ^ back1[i]) != refm[i]) {
			mp_printk("HQC SCA algebra: decode trivial\n");
			goto done;
		}
	}
	for(i = 0; i < _NW; i++) {
		uint64_t r = ((uint64_t)_mix32(&s) << 32) | _mix32(&s);

		_v1[i] = _v0[i] ^ r;
		_v2[i] = r;
	}
	_sca_decode(&rng, back0, back1, _v1, _v2);
	for(i = 0; i < 16u; i++) {
		if((uint8_t)(back0[i] ^ back1[i]) != refm[i]) {
			mp_printk("HQC SCA algebra: decode shares\n");
			goto done;
		}
	}
	ok = YES;
done:
	mp_crypto_mask_stop(&rng);
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(rnd, sizeof(rnd));
	mp_crypto_wipe(rnd0, sizeof(rnd0));
	mp_crypto_wipe(rnd1, sizeof(rnd1));
	mp_crypto_wipe(msg, sizeof(msg));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(back0, sizeof(back0));
	mp_crypto_wipe(back1, sizeof(back1));
	mp_crypto_wipe(ref, sizeof(ref));
	mp_crypto_wipe(refm, sizeof(refm));
	return(ok);
}

#endif

#ifdef MP_CRYPTO_MASK_TVLA

static void _sca_leak_step(const uint64_t *u, const uint64_t *y0, const uint64_t *y1) {
	mp_crypto_mask_rng_t rng;
	uint8_t b0, b1;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	_sca_mul_vec(_v3, u, y0);
	/* The second product is the other share. Probing it next would record
	 * the distance between the two shares. A fresh word sits between them. */
	_sca_mul_probe = 0;
	_sca_mul_vec(_v4, u, y1);
	_sca_mul_probe = 1;
	MP_CRYPTO_MASK_PROBE(mp_crypto_mask_word(&rng));
	_xor_into(_v3, u);
	_sca_rm_symbol(&rng, &b0, &b1, _v3, _v4, 0);
	mp_crypto_wipe(&b0, 1);
	mp_crypto_wipe(&b1, 1);
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
}

#endif
