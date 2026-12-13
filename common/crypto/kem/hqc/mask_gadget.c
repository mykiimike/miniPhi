/* Included from mask.c. Shares, refresh, field arithmetic and selections. */

static uint64_t _sca_acc[_NW];
static uint64_t _sca_rot[_NW];
static uint64_t _sca_s0[_NW];
static uint64_t _sca_s1[_NW];
static uint64_t _sca_hot[2][64];
static uint32_t _rm_a[2][128];
static uint32_t _rm_b[2][128];

#define _OFF_SEED1 32u
#define _OFF_EK 64u
#define _SCA_STREAM (2u * _TRIALS * 3u)
#define _SCA_ENC (4u * (2u * _OMEGA_R + _OMEGA_E))
#define _SCA_PERM ((_VEC_N + 3u) / 4u)

#if _SCA_ENC > _SCA_STREAM
	#error HQC encryption stream exceeds the masked sample buffer
#endif
#if _K > 32u || _T > 29u
	#error HQC masked decoder arrays are sized for these levels
#endif

static uint8_t _sca_rnd[2][_SCA_STREAM];

static uint32_t _bit64(uint64_t w, uint32_t b) {
	uint32_t lo = (uint32_t)w;
	uint32_t hi = (uint32_t)(w >> 32);
	uint32_t use_hi = 0u - (b >> 5);
	uint32_t word = (lo & ~use_hi) | (hi & use_hi);

	return((word >> (b & 31u)) & 1u);
}

static uint8_t _byte_at(const uint64_t *in, unsigned i) {
	uint64_t w = in[i >> 3];
	unsigned s = (i & 7u) * 8u;

	return((uint8_t)(w >> s));
}

/* Same refresh on the n-bit vector. Masks sit in _sca_rot, which the
 * product uses only after sampling has finished. */
static void _sca_refresh_vec(mp_crypto_mask_rng_t *rng, uint64_t *a, uint64_t *b) {
	unsigned w;

	for(w = 0; w < _NW; w++) {
		uint64_t m = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);

		_sca_rot[w] = m;
		a[w] = mp_ct_barrier64(a[w] ^ m);
	}
	mp_crypto_mask_gap(0, 0);
	for(w = 0; w < _NW; w++)
		b[w] = mp_ct_barrier64(b[w] ^ _sca_rot[w]);
	mp_crypto_mask_gap(_sca_rot, sizeof(_sca_rot));
}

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
	mp_crypto_wipe(_sca_s0, sizeof(_sca_s0));
	mp_crypto_wipe(_sca_s1, sizeof(_sca_s1));
	mp_crypto_wipe(_sca_hot, sizeof(_sca_hot));
	mp_crypto_wipe(_rm_a, sizeof(_rm_a));
	mp_crypto_wipe(_rm_b, sizeof(_rm_b));
	mp_crypto_wipe(_sca_rnd, sizeof(_sca_rnd));
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_wipe(_sca_perm, sizeof(_sca_perm));
#endif
}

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

/* Rotate one place toward the high bits. Bit n-1, which is bit _R-1 of the last word, enters bit 0. */
static void _rotl1(uint64_t *a) {
	uint64_t in = (a[_NW - 1] >> (_R - 1u)) & 1ull;
	uint32_t w;

	for(w = 0; w < _NW - 1u; w++) {
		uint64_t next = a[w] >> 63;

		a[w] = (a[w] << 1) | in;
		in = next;
	}
	a[_NW - 1] = ((a[_NW - 1] << 1) | in) & (uint64_t)_RED;
}

static int _sca_mul_probe = 1;

/* Both halves, without a widening multiply: Cortex-M3 UMULL is variable time. */
static void _sca_xor_masked(uint64_t *o, const uint64_t *a, uint32_t m) {
	uint32_t lo = (uint32_t)(*a) & m;
	uint32_t hi = (uint32_t)(*a >> 32) & m;
	uint64_t w;

	memcpy(&w, &lo, 4);
	memcpy((uint8_t *)&w + 4, &hi, 4);
	*o ^= w;
}

static void _sca_store_dup(uint64_t *d, uint32_t m) {
	uint32_t h[2];

	h[0] = m;
	h[1] = m;
	memcpy(d, h, sizeof(h));
}

static void _sca_mul_vec(uint64_t *o, const uint64_t *dense, const uint64_t *y) {
	uint32_t i, w;

	memset(o, 0, _NW * 8u);
	for(w = 0; w < _NW; w++)
		_sca_rot[w] = dense[w];
	_sca_rot[_NW - 1] &= (uint64_t)_RED;
	for(i = 0; i < _N; i++) {
		uint32_t m32 = 0u - _bit64(y[i >> 6], i & 63u);

		for(w = 0; w < _NW; w++)
			_sca_xor_masked(&o[w], &_sca_rot[w], m32);
		_rotl1(_sca_rot);
		if(_sca_mul_probe && (i & 255u) == 0u)
			MP_CRYPTO_MASK_PROBE((uint32_t)o[0]);
	}
	o[_NW - 1] &= (uint64_t)_RED;
	if(_sca_mul_probe)
		MP_CRYPTO_MASK_PROBE((uint32_t)o[0]);
	mp_crypto_mask_gap(_sca_rot, sizeof(_sca_rot));
}

/* Two products by the same public vector. A fresh mask word sits between them so the probe distance is not HD of the two shares. */
static void _sca_mul_pair(mp_crypto_mask_rng_t *rng, uint64_t *o0, uint64_t *o1, const uint64_t *dense, const uint64_t *y0, const uint64_t *y1) {
	_sca_mul_probe = 1;
	_sca_mul_vec(o0, dense, y0);
	_sca_mul_probe = 0;
	_sca_mul_vec(o1, dense, y1);
	_sca_mul_probe = 1;
	MP_CRYPTO_MASK_PROBE(mp_crypto_mask_word(rng));
	(void)rng;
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
	mp_crypto_mask_gap(0, 0);
	z[1] = _gf_mul((uint8_t)(a[1] & 0xffu), (uint8_t)(a[1] & 0xffu));
}

static void _sca_gf_inv(mp_crypto_mask_rng_t *rng, uint32_t r[2], const uint32_t a[2]) {
	uint32_t b[2];
	int i;

	r[0] = 1;
	r[1] = 0;
	b[0] = a[0] & 0xffu;
	mp_crypto_mask_gap(0, 0);
	b[1] = a[1] & 0xffu;
	for(i = 0; i < 7; i++) {
		uint32_t t[2];

		_sca_gf_sqr(t, b);
		b[0] = t[0];
		mp_crypto_mask_gap(0, 0);
		b[1] = t[1];
		_sca_gf_mul(rng, t, r, b);
		r[0] = t[0];
		mp_crypto_mask_gap(0, 0);
		r[1] = t[1];
	}
}

/* The Reed-Solomon symbol is one byte. The full-word nonzero mask would treat the high bits. */
static void _sca_nz_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t v[2]) {
	uint32_t b[2];

	b[0] = v[0] & 0xffu;
	b[1] = v[1] & 0xffu;
	mp_crypto_mask_nz_mask(rng, m, b);
}

static void _sca_zero_ff(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t a[2]) {
	uint32_t v[2];

	v[0] = a[0] & 0xffu;
	mp_crypto_mask_gap(0, 0);
	v[1] = a[1] & 0xffu;
	mp_crypto_mask_zero_mask(rng, m, v);
}

