/* Included from hqc.c. Expander, sampling and the sparse product. */

static void _xof_init(struct _hqc_ws *ws, const uint8_t *seed, unsigned len) {
	mp_crypto_shake256_init(&ws->xof);
	mp_crypto_shake256_absorb(&ws->xof, seed, len);
	mp_crypto_shake256_finalize(&ws->xof);
}

static void _xof_dom(struct _hqc_ws *ws, const uint8_t *seed, unsigned len, uint8_t dom) {
	mp_crypto_shake256_init(&ws->xof);
	mp_crypto_shake256_absorb(&ws->xof, seed, len);
	mp_crypto_shake256_absorb(&ws->xof, &dom, 1);
	mp_crypto_shake256_finalize(&ws->xof);
}

static void _squeeze(struct _hqc_ws *ws, uint8_t *out, unsigned len) {
	mp_crypto_shake256_squeeze(&ws->xof, out, len);
}

static void _hash_h(uint8_t out[32], const uint8_t *ek) {
	mp_crypto_sha3_256_t c;
	uint8_t dom = _DOM_H;

	mp_crypto_sha3_256_init(&c);
	mp_crypto_sha3_256_update(&c, ek, MP_CRYPTO_HQC_PUB);
	mp_crypto_sha3_256_update(&c, &dom, 1);
	mp_crypto_sha3_256_final(&c, out);
	mp_crypto_wipe(&c, sizeof(c));
}

static void _hash_g(uint8_t out[64], const uint8_t h[32], const uint8_t *m, const uint8_t *salt) {
	mp_crypto_sha3_512_t c;
	uint8_t dom = _DOM_G;

	mp_crypto_sha3_512_init(&c);
	mp_crypto_sha3_512_update(&c, h, 32);
	mp_crypto_sha3_512_update(&c, m, _K);
	mp_crypto_sha3_512_update(&c, salt, MP_CRYPTO_HQC_SALT);
	mp_crypto_sha3_512_update(&c, &dom, 1);
	mp_crypto_sha3_512_final(&c, out);
	mp_crypto_wipe(&c, sizeof(c));
}

static void _hash_i(uint8_t out[64], const uint8_t *seed) {
	mp_crypto_sha3_512_t c;
	uint8_t dom = _DOM_I;

	mp_crypto_sha3_512_init(&c);
	mp_crypto_sha3_512_update(&c, seed, 32);
	mp_crypto_sha3_512_update(&c, &dom, 1);
	mp_crypto_sha3_512_final(&c, out);
	mp_crypto_wipe(&c, sizeof(c));
}

static void _hash_j(uint8_t out[32], const uint8_t h[32], const uint8_t *sigma, const uint8_t *u, const uint8_t *v, const uint8_t *salt) {
	mp_crypto_sha3_256_t c;
	uint8_t dom = _DOM_J;

	mp_crypto_sha3_256_init(&c);
	mp_crypto_sha3_256_update(&c, h, 32);
	mp_crypto_sha3_256_update(&c, sigma, _K);
	mp_crypto_sha3_256_update(&c, u, _VEC_N);
	mp_crypto_sha3_256_update(&c, v, _VEC_N1N2);
	mp_crypto_sha3_256_update(&c, salt, MP_CRYPTO_HQC_SALT);
	mp_crypto_sha3_256_update(&c, &dom, 1);
	mp_crypto_sha3_256_final(&c, out);
	mp_crypto_wipe(&c, sizeof(c));
}

static void _load(uint64_t *o, const uint8_t *in, unsigned nbytes) {
	unsigned i;

	memset(o, 0, _NW * 8u);
	for(i = 0; i < nbytes; i++)
		o[i >> 3] |= (uint64_t)in[i] << (8u * (i & 7u));
	o[_NW - 1u] &= _RED;
}

static void _store(uint8_t *out, unsigned nbytes, const uint64_t *in) {
	unsigned i;

	for(i = 0; i < nbytes; i++)
		out[i] = (uint8_t)(in[i >> 3] >> (8u * (i & 7u)));
}

static void _xor(uint64_t *o, const uint64_t *a, const uint64_t *b) {
	unsigned i;

	for(i = 0; i < _NW; i++)
		o[i] = a[i] ^ b[i];
	o[_NW - 1u] &= _RED;
}

static void _xor_words(uint64_t *o, const uint64_t *a, const uint64_t *b, unsigned n) {
	unsigned i;

	for(i = 0; i < n; i++)
		o[i] = a[i] ^ b[i];
}

static void _trunc(uint64_t *v) {
	unsigned i;

	for(i = _N1N2W; i < _NW; i++)
		v[i] = 0;
}

static uint32_t _eq32(uint32_t a, uint32_t b) {
	return(mp_ct_barrier(1u ^ (((a - b) | (b - a)) >> 31)));
}

/* Both halves of a 0 or all-ones word. A uint64_t cast of that word is a long multiply on Cortex-M3. */
static uint64_t _dup32(uint32_t m) {
	uint32_t h[2];
	uint64_t d;

	h[0] = m;
	h[1] = m;
	memcpy(&d, h, sizeof(h));
	return(d);
}

static uint64_t _bitmask(uint32_t pos) {
	uint64_t ret = 0, mask = 1;
	int i;

	for(i = 0; i < 64; i++) {
		uint64_t diff = (uint64_t)pos - (uint64_t)i;
		uint64_t nz = (diff | (0ull - diff)) >> 63;
		uint64_t eq = _dup32(mp_ct_mask(1u ^ (uint32_t)nz));

		ret |= mask & eq;
		mask <<= 1;
	}
	return(ret);
}

static void _xor_support(uint64_t *v, const uint32_t *support, unsigned weight) {
	unsigned i, j;

	for(i = 0; i < _NW; i++) {
		uint64_t val = 0;

		for(j = 0; j < weight; j++) {
			uint32_t index = support[j] >> 6;
			uint32_t diff = (uint32_t)i - index;
			uint32_t eq = 1u ^ ((diff | (0u - diff)) >> 31);
			uint64_t mask = _dup32(mp_ct_mask(eq));

			val |= _bitmask(support[j] & 63u) & mask;
		}
		v[i] ^= val;
	}
	v[_NW - 1u] &= _RED;
}

static uint32_t _barrett(uint32_t x) {
	uint32_t q = (uint32_t)(mp_ct_mul(x, _MU) >> 32);
	uint32_t r = x - (uint32_t)mp_ct_mul(q, _N);
	uint32_t reduce = ((r - _N) >> 31) ^ 1u;

	r -= mp_ct_mask(reduce) & _N;
	return(r);
}

static void _bytes3(uint8_t out[3], const uint8_t *buf, unsigned n, unsigned idx) {
	unsigned k;

	out[0] = 0;
	out[1] = 0;
	out[2] = 0;
	for(k = 0; k < n; k++) {
		uint32_t m0 = mp_ct_mask(_eq32((uint32_t)k, (uint32_t)idx));
		uint32_t m1 = mp_ct_mask(_eq32((uint32_t)k, (uint32_t)idx + 1u));
		uint32_t m2 = mp_ct_mask(_eq32((uint32_t)k, (uint32_t)idx + 2u));

		out[0] |= (uint8_t)(buf[k] & (uint8_t)m0);
		out[1] |= (uint8_t)(buf[k] & (uint8_t)m1);
		out[2] |= (uint8_t)(buf[k] & (uint8_t)m2);
	}
}

static void _accept_one(uint32_t *support, unsigned weight, unsigned *i, uint32_t candidate, uint32_t live) {
	uint32_t accept = (candidate - _THRESH) >> 31;
	uint32_t found = 0;
	unsigned j;

	candidate = _barrett(candidate);
	for(j = 0; j < weight; j++) {
		uint32_t earlier = ((uint32_t)j - (uint32_t)*i) >> 31;

		found |= _eq32(support[j], candidate) & earlier;
	}
	accept &= (found ^ 1u) & live;
	for(j = 0; j < weight; j++) {
		uint32_t m = mp_ct_mask(_eq32((uint32_t)j, (uint32_t)*i) & accept);

		support[j] = (support[j] & ~m) | (candidate & m);
	}
	*i += accept;
}

/** Returns 1 on exhaustion. used_out receives the secret byte offset of x. */
static uint32_t _take1(uint32_t *support, unsigned weight, const uint8_t *buf, unsigned *used_out) {
	unsigned t, i = 0, used = 0;

	memset(support, 0, weight * sizeof(uint32_t));
	for(t = 0; t < _TRIALS; t++) {
		uint32_t live = ((uint32_t)i - (uint32_t)weight) >> 31;
		unsigned off = 3u * t;
		uint32_t candidate = (uint32_t)buf[off]
			| ((uint32_t)buf[off + 1u] << 8)
			| ((uint32_t)buf[off + 2u] << 16);

		_accept_one(support, weight, &i, candidate, live);
		used += live;
	}
	if(used_out)
		*used_out = 3u * used;
	return(1u ^ _eq32(i, weight));
}

static uint32_t _take1_from(uint32_t *support, unsigned weight, const uint8_t *buf, unsigned n, unsigned base) {
	unsigned t, i = 0;

	memset(support, 0, weight * sizeof(uint32_t));
	for(t = 0; t < _TRIALS; t++) {
		uint32_t live = ((uint32_t)i - (uint32_t)weight) >> 31;
		uint8_t rnd[3];
		uint32_t candidate;

		_bytes3(rnd, buf, n, base);
		candidate = (uint32_t)rnd[0]
			| ((uint32_t)rnd[1] << 8)
			| ((uint32_t)rnd[2] << 16);
		_accept_one(support, weight, &i, candidate, live);
		base += 3u & (0u - live);
		mp_crypto_wipe(rnd, sizeof(rnd));
	}
	return(1u ^ _eq32(i, weight));
}

static void _support2(struct _hqc_ws *ws, uint32_t *support, unsigned weight) {
	unsigned i, j;

	_squeeze(ws, ws->samp, 4u * weight);
	for(i = 0; i < weight; i++) {
		uint32_t a = (uint32_t)ws->samp[4u * i]
			| ((uint32_t)ws->samp[4u * i + 1u] << 8)
			| ((uint32_t)ws->samp[4u * i + 2u] << 16)
			| ((uint32_t)ws->samp[4u * i + 3u] << 24);

		support[i] = (uint32_t)i + (uint32_t)(mp_ct_mul(a, _N - (uint32_t)i) >> 32);
	}
	for(i = weight - 1u; i-- > 0;) {
		uint32_t found = 0;

		for(j = i + 1u; j < weight; j++)
			found |= _eq32(support[j], support[i]);
		{
			uint32_t mask = mp_ct_mask(found);

			support[i] = (mask & (uint32_t)i) ^ (~mask & support[i]);
		}
	}
}

static void _sample2(struct _hqc_ws *ws, uint64_t *v, uint32_t *support, unsigned weight) {
	memset(v, 0, _NW * 8u);
	_support2(ws, support, weight);
	_xor_support(v, support, weight);
}

static void _random(struct _hqc_ws *ws, uint64_t *v) {
	uint8_t tmp[8];
	unsigned off = 0;

	memset(v, 0, _NW * 8u);
	while(off < _VEC_N) {
		unsigned n = _VEC_N - off;
		unsigned i;

		if(n > 8u)
			n = 8u;
		_squeeze(ws, tmp, n);
		for(i = 0; i < n; i++)
			v[(off + i) >> 3] |= (uint64_t)tmp[i] << (8u * ((off + i) & 7u));
		off += n;
	}
	v[_NW - 1u] &= _RED;
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static uint64_t _pick(const uint64_t *a, uint32_t idx) {
	uint64_t r = 0;
	uint32_t j;

	for(j = 0; j < _NW + 1u; j++) {
		uint32_t diff = j ^ idx;
		uint32_t nz = (diff | (uint32_t)-diff) >> 31;
		uint64_t mask = _dup32(mp_ct_mask(1u ^ nz));

		r |= a[j] & mask;
	}
	return(r);
}

/** Logical right shift by s in 0..63, in 32-bit operations only. */
static void _shr64(uint32_t *lo, uint32_t *hi, uint32_t s) {
	uint32_t l, nz, cross, ge, lo_s, hi_s;

	s = mp_ct_barrier(s);
	l = s & 31u;
	nz = (l | (0u - l)) >> 31;
	cross = (*hi << ((0u - l) & 31u)) & mp_ct_mask(nz);
	lo_s = (*lo >> l) | cross;
	hi_s = *hi >> l;
	ge = mp_ct_mask(s >> 5);
	*lo = (lo_s & ~ge) | ((*hi >> l) & ge);
	*hi = hi_s & ~ge;
}

/** Logical left shift by s in 0..64. A shift of 64 yields zero. */
static void _shl64(uint32_t *lo, uint32_t *hi, uint32_t s) {
	uint32_t l, nz, cross, ge, hi_s, kill;

	s = mp_ct_barrier(s);
	l = s & 31u;
	nz = (l | (0u - l)) >> 31;
	cross = (*lo >> ((0u - l) & 31u)) & mp_ct_mask(nz);
	hi_s = (*hi << l) | cross;
	ge = mp_ct_mask(s >> 5);
	*hi = (hi_s & ~ge) | ((*lo << l) & ge);
	*lo = (*lo << l) & ~ge;
	kill = mp_ct_mask(s >> 6);
	*lo &= ~kill;
	*hi &= ~kill;
}

/** 64 bits of the n-bit cycle, starting at secret bit s. */
static uint64_t _window(struct _hqc_ws *ws, uint32_t s) {
	uint32_t w = s >> 6;
	uint32_t b = s & 63u;
	uint64_t lo = _pick(ws->ext, w);
	uint64_t hi = _pick(ws->ext, w + 1u);
	uint32_t lo0 = (uint32_t)lo;
	uint32_t lo1 = (uint32_t)(lo >> 32);
	uint32_t hi0 = (uint32_t)hi;
	uint32_t hi1 = (uint32_t)(hi >> 32);

	_shr64(&lo0, &lo1, b);
	_shl64(&hi0, &hi1, 64u - b);
	return((uint64_t)(lo0 | hi0) | ((uint64_t)(lo1 | hi1) << 32));
}

static void _extend(struct _hqc_ws *ws, const uint64_t *a) {
	unsigned i;

	for(i = 0; i < _NW; i++)
		ws->ext[i] = a[i];
	ws->ext[_NW - 1u] = (a[_NW - 1u] & _RED) | (a[0] << _R);
	ws->ext[_NW] = a[0] >> (64u - _R);
}

/** o = dense * x^{support[0]} + ... modulo x^n - 1. o may alias dense. */
static void _mul(struct _hqc_ws *ws, uint64_t *o, const uint64_t *dense, const uint32_t *support, unsigned weight) {
	unsigned i, w;

	_extend(ws, dense);
	for(w = 0; w < _NW; w++)
		o[w] = 0;
	for(i = 0; i < weight; i++) {
		uint32_t pos = support[i];

		for(w = 0; w < _NW; w++) {
			uint32_t src = w * 64u + (_N - pos);
			uint32_t over = 1u ^ (uint32_t)(((uint64_t)src - _N) >> 63);

			src -= _N & (0u - over);
			o[w] ^= _window(ws, src);
		}
	}
	o[_NW - 1u] &= _RED;
}

