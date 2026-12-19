/* First-order masked MAYO. Included by mayo.c when MP_CRYPTO_SCA is set.
 * Shares are Boolean. A packed buffer keeps share 1 immediately after share 0.
 * An unpacked nibble array does the same. Nothing secret is opened except
 * seed_pk, P3, the salt and the signature. */

static void _andb(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	mp_crypto_mask_and(rng, z, a, b);
	z[0] &= 1u;
	z[1] &= 1u;
}

static void _notb(uint32_t z[2], const uint32_t a[2]) {
	z[0] = a[0] ^ 1u;
	z[1] = a[1];
}

static void _orb(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t na[2], nb[2], t[2];

	_notb(na, a);
	_notb(nb, b);
	_andb(rng, t, na, nb);
	z[0] = t[0] ^ 1u;
	z[1] = t[1];
}

static void _nz(mp_crypto_mask_rng_t *rng, uint32_t z[2], uint8_t a0, uint8_t a1) {
	uint32_t b[2], t[2];
	unsigned i;

	z[0] = a0 & 1u;
	z[1] = a1 & 1u;
	for(i = 1; i < 4u; i++) {
		b[0] = (a0 >> i) & 1u;
		b[1] = (a1 >> i) & 1u;
		_orb(rng, t, z, b);
		z[0] = t[0];
		z[1] = t[1];
	}
}

/* Shared nibble AND shared bit. */
static void _nand(mp_crypto_mask_rng_t *rng, uint8_t z[2], uint8_t a0, uint8_t a1, const uint32_t bit[2]) {
	unsigned i;
	uint8_t r0 = 0, r1 = 0;

	for(i = 0; i < 4u; i++) {
		uint32_t x[2], y[2];

		x[0] = (a0 >> i) & 1u;
		x[1] = (a1 >> i) & 1u;
		_andb(rng, y, x, bit);
		r0 |= (uint8_t)(y[0] << i);
		r1 |= (uint8_t)(y[1] << i);
	}
	z[0] = r0;
	z[1] = r1;
}

static void _seln(mp_crypto_mask_rng_t *rng, uint8_t z[2], const uint32_t bit[2], uint8_t a0, uint8_t a1, uint8_t b0, uint8_t b1) {
	uint32_t m[2], x[2], y[2], o[2];

	mp_crypto_mask_bit_mask(rng, m, bit);
	x[0] = a0;
	x[1] = a1;
	y[0] = b0;
	y[1] = b1;
	mp_crypto_mask_select(rng, o, m, x, y);
	z[0] = (uint8_t)o[0];
	z[1] = (uint8_t)o[1];
}

static void _mulm(mp_crypto_mask_rng_t *rng, uint8_t z[2], uint8_t a0, uint8_t a1, uint8_t b0, uint8_t b1) {
	_gf_mul_m(rng, z, a0, a1, b0, b1);
}

/* Eight independent masked products. The AND gadget works on the whole word. */
static void _mul8(mp_crypto_mask_rng_t *rng, uint8_t z0[8], uint8_t z1[8],
		const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1, unsigned n) {
	uint32_t A[4][2], B[4][2], C[7][2], T[2];
	unsigned bit, i;

	for(bit = 0; bit < 4u; bit++) {
		A[bit][0] = A[bit][1] = 0;
		B[bit][0] = B[bit][1] = 0;
		for(i = 0; i < n; i++) {
			A[bit][0] |= (uint32_t)((a0[i] >> bit) & 1u) << i;
			A[bit][1] |= (uint32_t)((a1[i] >> bit) & 1u) << i;
			B[bit][0] |= (uint32_t)((b0[i] >> bit) & 1u) << i;
			B[bit][1] |= (uint32_t)((b1[i] >> bit) & 1u) << i;
		}
	}
	mp_crypto_mask_and(rng, C[0], A[0], B[0]);
	mp_crypto_mask_and(rng, C[1], A[0], B[1]);
	mp_crypto_mask_and(rng, T, A[1], B[0]);
	C[1][0] ^= T[0];
	C[1][1] ^= T[1];
	mp_crypto_mask_and(rng, C[2], A[0], B[2]);
	mp_crypto_mask_and(rng, T, A[1], B[1]);
	C[2][0] ^= T[0];
	C[2][1] ^= T[1];
	mp_crypto_mask_and(rng, T, A[2], B[0]);
	C[2][0] ^= T[0];
	C[2][1] ^= T[1];
	mp_crypto_mask_and(rng, C[3], A[0], B[3]);
	mp_crypto_mask_and(rng, T, A[1], B[2]);
	C[3][0] ^= T[0];
	C[3][1] ^= T[1];
	mp_crypto_mask_and(rng, T, A[2], B[1]);
	C[3][0] ^= T[0];
	C[3][1] ^= T[1];
	mp_crypto_mask_and(rng, T, A[3], B[0]);
	C[3][0] ^= T[0];
	C[3][1] ^= T[1];
	mp_crypto_mask_and(rng, C[4], A[1], B[3]);
	mp_crypto_mask_and(rng, T, A[2], B[2]);
	C[4][0] ^= T[0];
	C[4][1] ^= T[1];
	mp_crypto_mask_and(rng, T, A[3], B[1]);
	C[4][0] ^= T[0];
	C[4][1] ^= T[1];
	mp_crypto_mask_and(rng, C[5], A[2], B[3]);
	mp_crypto_mask_and(rng, T, A[3], B[2]);
	C[5][0] ^= T[0];
	C[5][1] ^= T[1];
	mp_crypto_mask_and(rng, C[6], A[3], B[3]);
	for(i = 0; i < n; i++) {
		uint32_t r0 = ((C[0][0] ^ C[4][0]) >> i) & 1u;
		uint32_t r1 = ((C[1][0] ^ C[4][0] ^ C[5][0]) >> i) & 1u;
		uint32_t r2 = ((C[2][0] ^ C[5][0] ^ C[6][0]) >> i) & 1u;
		uint32_t r3 = ((C[3][0] ^ C[6][0]) >> i) & 1u;
		uint32_t s0 = ((C[0][1] ^ C[4][1]) >> i) & 1u;
		uint32_t s1 = ((C[1][1] ^ C[4][1] ^ C[5][1]) >> i) & 1u;
		uint32_t s2 = ((C[2][1] ^ C[5][1] ^ C[6][1]) >> i) & 1u;
		uint32_t s3 = ((C[3][1] ^ C[6][1]) >> i) & 1u;

		z0[i] = (uint8_t)(r0 | (r1 << 1) | (r2 << 2) | (r3 << 3));
		z1[i] = (uint8_t)(s0 | (s1 << 1) | (s2 << 2) | (s3 << 3));
	}
	mp_crypto_wipe(A, sizeof(A));
	mp_crypto_wipe(B, sizeof(B));
	mp_crypto_wipe(C, sizeof(C));
	mp_crypto_wipe(T, sizeof(T));
}

static uint32_t _packn(const uint8_t *n, unsigned count) {
	uint32_t w = 0;
	unsigned i;

	for(i = 0; i < count; i++)
		w |= (uint32_t)(n[i] & 15u) << (4u * i);
	return(w);
}

static void _unpackn(uint8_t *n, uint32_t w, unsigned count) {
	unsigned i;

	for(i = 0; i < count; i++)
		n[i] = (uint8_t)((w >> (4u * i)) & 15u);
}

static uint32_t _spread(const uint8_t *bit, unsigned count) {
	uint32_t w = 0;
	unsigned i;

	for(i = 0; i < count; i++)
		w |= (uint32_t)(0u - (bit[i] & 1u)) & (0xfu << (4u * i));
	return(w);
}

/* Eight shared nibbles AND eight shared bits, one AND per bit plane. */
static void _nand8(mp_crypto_mask_rng_t *rng, uint8_t z0[8], uint8_t z1[8],
		const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1, unsigned n) {
	uint32_t bit[2], out0 = 0, out1 = 0;
	unsigned i, k;

	bit[0] = bit[1] = 0;
	for(i = 0; i < n; i++) {
		bit[0] |= (uint32_t)(b0[i] & 1u) << i;
		bit[1] |= (uint32_t)(b1[i] & 1u) << i;
	}
	for(k = 0; k < 4u; k++) {
		uint32_t a[2], t[2];

		a[0] = a[1] = 0;
		for(i = 0; i < n; i++) {
			a[0] |= (uint32_t)((a0[i] >> k) & 1u) << i;
			a[1] |= (uint32_t)((a1[i] >> k) & 1u) << i;
		}
		mp_crypto_mask_and(rng, t, a, bit);
		for(i = 0; i < n; i++) {
			out0 |= ((t[0] >> i) & 1u) << (4u * i + k);
			out1 |= ((t[1] >> i) & 1u) << (4u * i + k);
		}
	}
	_unpackn(z0, out0, n);
	_unpackn(z1, out1, n);
}

static void _sel8p(mp_crypto_mask_rng_t *rng, uint8_t z0[8], uint8_t z1[8],
		const uint8_t *bit0, const uint8_t *bit1,
		const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1, unsigned n) {
	uint32_t m[2], x[2], y[2], o[2];

	m[0] = _spread(bit0, n);
	m[1] = _spread(bit1, n);
	x[0] = _packn(a0, n);
	x[1] = _packn(a1, n);
	y[0] = _packn(b0, n);
	y[1] = _packn(b1, n);
	mp_crypto_mask_select(rng, o, m, x, y);
	_unpackn(z0, o[0], n);
	_unpackn(z1, o[1], n);
}

static void _dotm(mp_crypto_mask_rng_t *rng, uint8_t z[2],
		const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1, unsigned n) {
	unsigned off = 0;

	z[0] = 0;
	z[1] = 0;
	while(off < n) {
		uint8_t p0[8], p1[8];
		unsigned take = n - off;
		unsigned i;

		if(take > 8u)
			take = 8u;
		_mul8(rng, p0, p1, a0 + off, a1 + off, b0 + off, b1 + off, take);
		for(i = 0; i < take; i++) {
			z[0] ^= p0[i];
			z[1] ^= p1[i];
		}
		off += take;
	}
}

static void _invm(mp_crypto_mask_rng_t *rng, uint8_t z[2], uint8_t a0, uint8_t a1) {
	uint8_t a2[2], a4[2], a8[2], t[2];

	_mulm(rng, a2, a0, a1, a0, a1);
	_mulm(rng, a4, a2[0], a2[1], a2[0], a2[1]);
	_mulm(rng, a8, a4[0], a4[1], a4[0], a4[1]);
	_mulm(rng, t, a8[0], a8[1], a4[0], a4[1]);
	_mulm(rng, z, t[0], t[1], a2[0], a2[1]);
}

static void _openb(uint8_t *dst, const uint8_t *a, const uint8_t *b, unsigned n) {
	unsigned i;

	for(i = 0; i < n; i++)
		dst[i] = (uint8_t)(a[i] ^ b[i]);
	mp_ct_public_mem(dst, n);
}

static void _shake_m(mp_crypto_mask_rng_t *rng, uint8_t *o0, uint8_t *o1, unsigned n,
		const uint8_t *p0, const uint8_t *p1, unsigned pn,
		const uint8_t *s0, const uint8_t *s1, unsigned sn,
		const uint8_t *tail, unsigned tn) {
	mp_crypto_mask_keccak_t ctx;

	mp_crypto_mask_keccak_init(&ctx, 136, 0x1f);
	if(pn)
		mp_crypto_mask_keccak_absorb(&ctx, rng, p0, p1, pn);
	if(sn)
		mp_crypto_mask_keccak_absorb(&ctx, rng, s0, s1, sn);
	if(tn)
		mp_crypto_mask_keccak_absorb(&ctx, rng, tail, NULL, tn);
	mp_crypto_mask_keccak_squeeze(&ctx, rng, o0, o1, n);
	mp_crypto_mask_keccak_wipe(&ctx);
}

static void _dec_sh(uint8_t *d0, uint8_t *d1, unsigned n, const uint8_t *s0, const uint8_t *s1) {
	unsigned i;

	for(i = 0; i < n; i++) {
		d0[i] = _nib(s0, i);
		d1[i] = _nib(s1, i);
	}
}

static uint8_t *_L0(_mayo_work_t *w) { return(w->L); }
static uint8_t *_L1(_mayo_work_t *w) { return(w->L + _P2B); }
static uint8_t *_O0(_mayo_work_t *w) { return(w->O); }
static uint8_t *_O1(_mayo_work_t *w) { return(w->O + _V * _O); }

static void _expand_m(mp_crypto_mask_rng_t *rng, _mayo_work_t *w, int want_p3) {
	uint8_t zero[16];
	unsigned r, c, t, poly, i, j;

	memset(zero, 0, 16);
	_shake_m(rng, w->S0, w->S1, 16u + _OB, NULL, NULL, 0, w->sk0, w->sk1, MP_CRYPTO_MAYO_SK_SIZE, NULL, 0);
	_openb(w->seedpk, w->S0, w->S1, 16);
	_dec_sh(_O0(w), _O1(w), _V * _O, w->S0 + 16, w->S1 + 16);
	_aes_ctr(w->seedpk, zero, w->p1, _P1B + _P2B);

	memset(w->L, 0, _P2B * 2u);
	for(poly = 0; poly < _M; poly++) {
		for(r = 0; r < _V; r++) {
			for(c = 0; c < _O; c++) {
				uint8_t p2 = _nib(_fullat(w->p2, r, c, _O), poly);
				uint8_t a0 = p2, a1 = 0;

				for(t = 0; t < _V; t++) {
					uint8_t p, lo, hi;

					if(t == r)
						continue;
					p = _nib(_p1at(w->p1, r < t ? r : t, r < t ? t : r), poly);
					lo = _O0(w)[t * _O + c];
					hi = _O1(w)[t * _O + c];
					a0 ^= _gf_mul(p, lo);
					a1 ^= _gf_mul(p, hi);
				}
				_setnib(_L0(w), (r * _O + c) * _M + poly, a0);
				_setnib(_L1(w), (r * _O + c) * _M + poly, a1);
			}
		}
	}
	if(!want_p3) {
		mp_crypto_wipe(zero, sizeof(zero));
		return;
	}
	memset(w->p3, 0, _P3B);
	for(poly = 0; poly < _M; poly++) {
		uint8_t Q0[_O * _O], Q1[_O * _O];
		uint8_t *W0 = w->W;
		uint8_t *W1 = w->W + _V * _O;

		for(r = 0; r < _V; r++) {
			for(c = 0; c < _O; c++) {
				uint8_t a0 = 0, a1 = 0;

				for(t = r; t < _V; t++) {
					uint8_t p = _nib(_p1at(w->p1, r, t), poly);

					a0 ^= _gf_mul(p, _O0(w)[t * _O + c]);
					a1 ^= _gf_mul(p, _O1(w)[t * _O + c]);
				}
				W0[r * _O + c] = a0;
				W1[r * _O + c] = a1;
			}
		}
		for(i = 0; i < _O; i++) {
			for(j = 0; j < _O; j++) {
				uint8_t a0 = 0, a1 = 0;

				for(t = 0; t < _V; t++) {
					uint8_t z[2];
					uint8_t p2 = _nib(_fullat(w->p2, t, j, _O), poly);

					_mulm(rng, z, _O0(w)[t * _O + i], _O1(w)[t * _O + i], W0[t * _O + j], W1[t * _O + j]);
					a0 ^= z[0];
					a1 ^= z[1];
					a0 ^= _gf_mul(p2, _O0(w)[t * _O + i]);
					a1 ^= _gf_mul(p2, _O1(w)[t * _O + i]);
				}
				Q0[i * _O + j] = a0;
				Q1[i * _O + j] = a1;
			}
		}
		for(i = 0; i < _O; i++) {
			uint8_t u = (uint8_t)(Q0[i * _O + i] ^ Q1[i * _O + i]);

			_put_poly(w->p3, _tri(i, i, _O), poly, u);
			for(j = i + 1u; j < _O; j++) {
				u = (uint8_t)(Q0[i * _O + j] ^ Q1[i * _O + j] ^ Q0[j * _O + i] ^ Q1[j * _O + i]);
				_put_poly(w->p3, _tri(i, j, _O), poly, u);
			}
		}
		mp_crypto_wipe(Q0, sizeof(Q0));
		mp_crypto_wipe(Q1, sizeof(Q1));
	}
	mp_ct_public_mem(w->p3, _P3B);
	mp_crypto_wipe(zero, sizeof(zero));
}

static void _axpy_sh(uint8_t *u0, uint8_t *u1, const uint8_t *p, uint8_t t0, uint8_t t1) {
	unsigned i, k;

	for(i = 0, k = 0; i < (_M / 2u); i++, k += 2u) {
		uint8_t p0 = _gf_mul_byte(p[i], t0);
		uint8_t p1 = _gf_mul_byte(p[i], t1);

		u0[k] ^= (uint8_t)(p0 & 15u);
		u0[k + 1u] ^= (uint8_t)(p0 >> 4);
		u1[k] ^= (uint8_t)(p1 & 15u);
		u1[k + 1u] ^= (uint8_t)(p1 >> 4);
	}
}

static void _quad_m(mp_crypto_mask_rng_t *rng, uint8_t *u0, uint8_t *u1, const uint8_t *P1,
		const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1, int same) {
	unsigned i, j;

	memset(u0, 0, _M);
	memset(u1, 0, _M);
	for(i = 0; i < _V; i++) {
		for(j = i; j < _V; j++) {
			uint8_t t[2], u[2];

			_mulm(rng, t, a0[i], a1[i], b0[j], b1[j]);
			if(!same) {
				_mulm(rng, u, b0[i], b1[i], a0[j], a1[j]);
				t[0] ^= u[0];
				t[1] ^= u[1];
			}
			_axpy_sh(u0, u1, _p1at(P1, i, j), t[0], t[1]);
		}
	}
}

static void _xor_pow_sh(uint8_t *y0, uint8_t *y1, const uint8_t *u0, const uint8_t *u1, unsigned e) {
	uint8_t t0[_M], t1[_M];
	unsigned i;

	_mul_pow(t0, u0, e);
	_mul_pow(t1, u1, e);
	for(i = 0; i < _M; i++) {
		y0[i] ^= t0[i];
		y1[i] ^= t1[i];
	}
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
}

/* Shared one-hot bits live as bytes 0/1 in each share. */
static uint32_t _solve_m(mp_crypto_mask_rng_t *rng, _mayo_work_t *w) {
	uint8_t *A0 = w->A, *A1 = w->A + _M * _KO;
	uint8_t *y0 = w->y, *y1 = w->y + _M;
	uint8_t *x0 = w->x, *x1 = w->x + _KO;
	uint8_t *r0 = w->r, *r1 = w->r + _KO;
	uint8_t *g0 = w->ge, *g1 = w->ge + _M * (_KO + 1u);
	uint8_t *h0 = w->hot, *h1 = w->hot + _M * _KO;
	uint8_t rh0[_M], rh1[_M], ch0[_KO + 1u], ch1[_KO + 1u];
	uint8_t sel0[_M], sel1[_M], tail0[_KO + 1u], tail1[_KO + 1u];
	uint8_t below0[_M], below1[_M], gp0[_M], gp1[_M];
	uint8_t pr0[_KO + 1u], pr1[_KO + 1u];
	unsigned row, c, i, step, stride = _KO + 1u;
	uint32_t ok[2];

	for(row = 0; row < _M; row++) {
		uint8_t a0 = y0[row], a1 = y1[row];
		uint8_t z[2];

		_dotm(rng, z, A0 + row * _KO, A1 + row * _KO, r0, r1, _KO);
		a0 ^= z[0];
		a1 ^= z[1];
		for(c = 0; c < _KO; c++) {
			g0[row * stride + c] = A0[row * _KO + c];
			g1[row * stride + c] = A1[row * _KO + c];
		}
		g0[row * stride + _KO] = a0;
		g1[row * stride + _KO] = a1;
	}
	for(c = 0; c < _KO; c++) {
		x0[c] = r0[c];
		x1[c] = r1[c];
	}
	memset(h0, 0, _M * _KO);
	memset(h1, 0, _M * _KO);
	memset(rh0, 0, sizeof(rh0));
	memset(rh1, 0, sizeof(rh1));
	memset(ch0, 0, sizeof(ch0));
	memset(ch1, 0, sizeof(ch1));
	rh0[0] = 1;
	ch0[0] = 1;

	for(step = 0; step < _KO + 1u; step++) {
		uint32_t rows[2] = { 0, 0 }, cols[2] = { 0, 0 }, active[2], found[2] = { 0, 0 };
		uint32_t seen[2];
		uint8_t piv[2], inv[2];

		for(i = 0; i < _M; i++) {
			uint32_t b[2] = { rh0[i], rh1[i] }, t[2];

			_orb(rng, t, rows, b);
			rows[0] = t[0];
			rows[1] = t[1];
		}
		for(c = 0; c < _KO + 1u; c++) {
			uint32_t b[2] = { ch0[c], ch1[c] }, t[2];

			_orb(rng, t, cols, b);
			cols[0] = t[0];
			cols[1] = t[1];
		}
		_andb(rng, active, rows, cols);
		seen[0] = seen[1] = 0;
		for(c = 0; c < _KO + 1u; c++) {
			uint32_t b[2] = { ch0[c], ch1[c] }, t[2];

			_orb(rng, t, seen, b);
			seen[0] = t[0];
			seen[1] = t[1];
			tail0[c] = (uint8_t)seen[0];
			tail1[c] = (uint8_t)seen[1];
		}
		seen[0] = seen[1] = 0;
		for(i = 0; i < _M; i++) {
			uint32_t b[2] = { rh0[i], rh1[i] }, t[2];

			_orb(rng, t, seen, b);
			seen[0] = t[0];
			seen[1] = t[1];
			gp0[i] = (uint8_t)seen[0];
			gp1[i] = (uint8_t)seen[1];
		}
		for(i = 0; i < _M; i++) {
			uint8_t e0 = 0, e1 = 0;
			uint32_t nz[2], nf[2], t[2], take[2], gp[2] = { gp0[i], gp1[i] };

			{
				unsigned off = 0;

				while(off < _KO + 1u) {
					uint8_t z0[8], z1[8];
					unsigned take = (_KO + 1u) - off;
					unsigned k;

					if(take > 8u)
						take = 8u;
					_nand8(rng, z0, z1, g0 + i * stride + off, g1 + i * stride + off, ch0 + off, ch1 + off, take);
					for(k = 0; k < take; k++) {
						e0 ^= z0[k];
						e1 ^= z1[k];
					}
					off += take;
				}
			}
			_nz(rng, nz, e0, e1);
			_notb(nf, found);
			_andb(rng, t, gp, nz);
			_andb(rng, take, t, nf);
			_andb(rng, take, take, active);
			sel0[i] = (uint8_t)take[0];
			sel1[i] = (uint8_t)take[1];
			_orb(rng, found, found, take);
		}
		{
			uint8_t vp0[_KO + 1u], vp1[_KO + 1u], vs0[_KO + 1u], vs1[_KO + 1u];

			memset(vp0, 0, sizeof(vp0));
			memset(vp1, 0, sizeof(vp1));
			memset(vs0, 0, sizeof(vs0));
			memset(vs1, 0, sizeof(vs1));
			for(i = 0; i < _M; i++) {
				unsigned off = 0;

				while(off < _KO + 1u) {
					uint8_t z0[8], z1[8], b0[8], b1[8];
					unsigned take = (_KO + 1u) - off;
					unsigned k;

					if(take > 8u)
						take = 8u;
					for(k = 0; k < take; k++) {
						b0[k] = rh0[i];
						b1[k] = rh1[i];
					}
					_nand8(rng, z0, z1, g0 + i * stride + off, g1 + i * stride + off, b0, b1, take);
					for(k = 0; k < take; k++) {
						vp0[off + k] ^= z0[k];
						vp1[off + k] ^= z1[k];
					}
					for(k = 0; k < take; k++) {
						b0[k] = sel0[i];
						b1[k] = sel1[i];
					}
					_nand8(rng, z0, z1, g0 + i * stride + off, g1 + i * stride + off, b0, b1, take);
					for(k = 0; k < take; k++) {
						vs0[off + k] ^= z0[k];
						vs1[off + k] ^= z1[k];
					}
					off += take;
				}
			}
			for(i = 0; i < _M; i++) {
				unsigned off = 0;

				while(off < _KO + 1u) {
					uint8_t t10[8], t11[8], t20[8], t21[8], t30[8], t31[8];
					uint8_t b0[8], b1[8], f0[8], f1[8];
					unsigned take = (_KO + 1u) - off;
					unsigned k;

					if(take > 8u)
						take = 8u;
					for(k = 0; k < take; k++) {
						b0[k] = rh0[i];
						b1[k] = rh1[i];
						f0[k] = (uint8_t)found[0];
						f1[k] = (uint8_t)found[1];
					}
					_sel8p(rng, t10, t11, b0, b1, vs0 + off, vs1 + off, g0 + i * stride + off, g1 + i * stride + off, take);
					for(k = 0; k < take; k++) {
						b0[k] = sel0[i];
						b1[k] = sel1[i];
					}
					_sel8p(rng, t20, t21, b0, b1, vp0 + off, vp1 + off, t10, t11, take);
					_sel8p(rng, t30, t31, f0, f1, t20, t21, g0 + i * stride + off, g1 + i * stride + off, take);
					for(k = 0; k < take; k++) {
						g0[i * stride + off + k] = t30[k];
						g1[i * stride + off + k] = t31[k];
					}
					off += take;
				}
			}
		}
		piv[0] = piv[1] = 0;
		for(c = 0; c < _KO + 1u; c++) {
			pr0[c] = pr1[c] = 0;
			for(i = 0; i < _M; i++) {
				uint8_t z[2];
				uint32_t b[2] = { rh0[i], rh1[i] };

				_nand(rng, z, g0[i * stride + c], g1[i * stride + c], b);
				pr0[c] ^= z[0];
				pr1[c] ^= z[1];
			}
			{
				uint8_t z[2];
				uint32_t b[2] = { ch0[c], ch1[c] };

				_nand(rng, z, pr0[c], pr1[c], b);
				piv[0] ^= z[0];
				piv[1] ^= z[1];
			}
		}
		_invm(rng, inv, piv[0], piv[1]);
		for(c = 0; c < _KO + 1u; c++) {
			uint8_t sc[2], use_n[2];
			uint32_t use[2], tb[2] = { tail0[c], tail1[c] };

			_mulm(rng, sc, pr0[c], pr1[c], inv[0], inv[1]);
			_andb(rng, use, found, tb);
			_seln(rng, use_n, use, sc[0], sc[1], pr0[c], pr1[c]);
			pr0[c] = use_n[0];
			pr1[c] = use_n[1];
			for(i = 0; i < _M; i++) {
				uint32_t rb[2] = { rh0[i], rh1[i] }, ap[2];
				uint8_t z[2];

				_andb(rng, ap, rb, use);
				_seln(rng, z, ap, sc[0], sc[1], g0[i * stride + c], g1[i * stride + c]);
				g0[i * stride + c] = z[0];
				g1[i * stride + c] = z[1];
			}
		}
		seen[0] = seen[1] = 0;
		for(i = 0; i < _M; i++) {
			uint32_t b[2] = { rh0[i], rh1[i] };

			below0[i] = (uint8_t)seen[0];
			below1[i] = (uint8_t)seen[1];
			_orb(rng, seen, seen, b);
		}
		for(i = 0; i < _M; i++) {
			uint8_t f[2] = { 0, 0 };
			uint32_t gate[2], bb[2] = { below0[i], below1[i] };

			for(c = 0; c < _KO + 1u; c++) {
				uint8_t z[2];
				uint32_t b[2] = { ch0[c], ch1[c] };

				_nand(rng, z, g0[i * stride + c], g1[i * stride + c], b);
				f[0] ^= z[0];
				f[1] ^= z[1];
			}
			_andb(rng, gate, bb, found);
			_nand(rng, f, f[0], f[1], gate);
			{
				unsigned off = 0;

				while(off < _KO + 1u) {
					uint8_t f0[8], f1[8], p0[8], p1[8];
					unsigned take = (_KO + 1u) - off;
					unsigned k;

					if(take > 8u)
						take = 8u;
					for(k = 0; k < take; k++) {
						f0[k] = f[0];
						f1[k] = f[1];
					}
					_mul8(rng, p0, p1, f0, f1, pr0 + off, pr1 + off, take);
					for(k = 0; k < take; k++) {
						uint8_t t[2];
						uint32_t tb[2] = { tail0[off + k], tail1[off + k] };

						_nand(rng, t, p0[k], p1[k], tb);
						g0[i * stride + off + k] ^= t[0];
						g1[i * stride + off + k] ^= t[1];
					}
					off += take;
				}
			}
		}
		for(i = 0; i < _M; i++) {
			for(c = 0; c < _KO; c++) {
				uint32_t a[2] = { rh0[i], rh1[i] }, b[2] = { ch0[c], ch1[c] }, t[2], bit[2];
				uint32_t old[2] = { h0[i * _KO + c], h1[i * _KO + c] };

				_andb(rng, t, a, b);
				_andb(rng, bit, t, found);
				_orb(rng, old, old, bit);
				h0[i * _KO + c] = (uint8_t)old[0];
				h1[i * _KO + c] = (uint8_t)old[1];
			}
		}
		{
			uint8_t nr0[_M], nr1[_M], nc0[_KO + 1u], nc1[_KO + 1u];
			uint32_t stay[2];

			_notb(stay, found);
			{
				uint8_t z[2];

				_nand(rng, z, rh0[0], rh1[0], stay);
				nr0[0] = z[0];
				nr1[0] = z[1];
			}
			for(i = 1; i < _M; i++) {
				uint8_t a[2], b[2];

				_nand(rng, a, rh0[i], rh1[i], stay);
				_nand(rng, b, rh0[i - 1u], rh1[i - 1u], found);
				nr0[i] = (uint8_t)(a[0] ^ b[0]);
				nr1[i] = (uint8_t)(a[1] ^ b[1]);
			}
			memcpy(rh0, nr0, _M);
			memcpy(rh1, nr1, _M);
			nc0[0] = nc1[0] = 0;
			for(c = 1; c < _KO + 1u; c++) {
				nc0[c] = ch0[c - 1u];
				nc1[c] = ch1[c - 1u];
			}
			memcpy(ch0, nc0, sizeof(ch0));
			memcpy(ch1, nc1, sizeof(ch1));
			mp_crypto_wipe(nr0, sizeof(nr0));
			mp_crypto_wipe(nr1, sizeof(nr1));
		}
	}

	for(row = _M; row-- > 0; ) {
		uint8_t yr0 = g0[row * stride + _KO], yr1 = g1[row * stride + _KO];

		for(c = 0; c < _KO; c++) {
			uint8_t z[2];
			uint32_t b[2] = { h0[row * _KO + c], h1[row * _KO + c] };

			_nand(rng, z, yr0, yr1, b);
			x0[c] ^= z[0];
			x1[c] ^= z[1];
		}
		for(i = 0; i < _M; i++) {
			uint8_t a0 = 0, a1 = 0;

			{
				unsigned off = 0;
				uint8_t yb0[8], yb1[8];

				for(c = 0; c < 8u; c++) {
					yb0[c] = yr0;
					yb1[c] = yr1;
				}
				while(off < _KO) {
					uint8_t p0[8], p1[8];
					unsigned take = _KO - off;
					unsigned k;

					if(take > 8u)
						take = 8u;
					_mul8(rng, p0, p1, yb0, yb1, g0 + i * stride + off, g1 + i * stride + off, take);
					for(k = 0; k < take; k++) {
						uint8_t t[2];
						uint32_t b[2] = { h0[row * _KO + off + k], h1[row * _KO + off + k] };

						_nand(rng, t, p0[k], p1[k], b);
						a0 ^= t[0];
						a1 ^= t[1];
					}
					off += take;
				}
			}
			g0[i * stride + _KO] ^= a0;
			g1[i * stride + _KO] ^= a1;
		}
	}
	ok[0] = 1;
	ok[1] = 0;
	for(i = 0; i < _M; i++) {
		uint32_t has[2] = { 0, 0 };

		for(c = 0; c < _KO; c++) {
			uint32_t b[2] = { h0[i * _KO + c], h1[i * _KO + c] }, t[2];

			_orb(rng, t, has, b);
			has[0] = t[0];
			has[1] = t[1];
		}
		_andb(rng, ok, ok, has);
	}
	return(ok[0] | (ok[1] << 16));
}

static void _attempt_m(mp_crypto_mask_rng_t *rng, _mayo_work_t *w, uint8_t ctr) {
	unsigned i, c, rr, t;
	unsigned need = _K * _VB + _RB;
	uint8_t *v0 = w->vi, *v1 = w->vi + _K * _V;
	uint8_t *M0 = w->Mm, *M1 = w->Mm + _K * _M * _O;
	uint8_t pub[MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT];

	memcpy(pub, w->digest, MP_CRYPTO_MAYO_DIGEST);
	memcpy(pub + MP_CRYPTO_MAYO_DIGEST, w->salt, MP_CRYPTO_MAYO_SALT);
	w->cat[0] = ctr;
	_shake_m(rng, w->Vb, w->Vb1, need, pub, NULL, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT,
		w->sk0, w->sk1, MP_CRYPTO_MAYO_SK_SIZE, w->cat, 1);
	for(i = 0; i < _K; i++)
		_dec_sh(v0 + i * _V, v1 + i * _V, _V, w->Vb + i * _VB, w->Vb1 + i * _VB);
	_dec_sh(w->r, w->r + _KO, _KO, w->Vb + _K * _VB, w->Vb1 + _K * _VB);

	for(i = 0; i < _K; i++) {
		unsigned poly;

		for(poly = 0; poly < _M; poly++) {
			for(c = 0; c < _O; c++) {
				uint8_t a0 = 0, a1 = 0;
				uint8_t l0[_V], l1[_V];
				uint8_t z[2];

				for(t = 0; t < _V; t++) {
					l0[t] = _nib(_fullat(_L0(w), t, c, _O), poly);
					l1[t] = _nib(_fullat(_L1(w), t, c, _O), poly);
				}
				_dotm(rng, z, l0, l1, v0 + i * _V, v1 + i * _V, _V);
				a0 = z[0];
				a1 = z[1];
				mp_crypto_wipe(l0, sizeof(l0));
				mp_crypto_wipe(l1, sizeof(l1));
				M0[(i * _M + poly) * _O + c] = a0;
				M1[(i * _M + poly) * _O + c] = a1;
			}
		}
	}
	for(rr = 0; rr < _M; rr++) {
		for(c = 0; c < _O; c++) {
			uint8_t a0 = w->lam[rr * _N + _V + c], a1 = 0;

			for(t = 0; t < _V; t++) {
				a0 ^= _gf_mul(w->lam[rr * _N + t], _O0(w)[t * _O + c]);
				a1 ^= _gf_mul(w->lam[rr * _N + t], _O1(w)[t * _O + c]);
			}
			M0[rr * _O + c] ^= a0;
			M1[rr * _O + c] ^= a1;
		}
	}
	memcpy(w->y, w->tgt, _M);
	memset(w->y + _M, 0, _M);
	memset(w->A, 0, _M * _KO * 2u);

	{
		unsigned np = (_K * (_K + 1u)) >> 1;
		uint16_t order[78];
		unsigned p, q;

		for(p = 0; p < np; p++)
			order[p] = (uint16_t)p;
#if MP_CRYPTO_SCA_SHUFFLE
		mp_crypto_mask_shuffle(rng, order, np);
#endif
		/* linear lambda terms, order shuffled with the pairs by doing i in a fixed public pass.
		 * The pair sum is XOR, so the pair order may be shuffled. The lambda terms are separate. */
		for(i = 0; i < _K; i++) {
			for(rr = 0; rr < _M; rr++) {
				uint8_t a0 = 0, a1 = 0;

				for(t = 0; t < _V; t++) {
					a0 ^= _gf_mul(w->lam[rr * _N + t], v0[i * _V + t]);
					a1 ^= _gf_mul(w->lam[rr * _N + t], v1[i * _V + t]);
				}
				w->u[rr] = a0;
				w->u[_M + rr] = a1;
			}
			_xor_pow_sh(w->y, w->y + _M, w->u, w->u + _M, _zij(i, 0));
		}
		for(q = 0; q < np; q++) {
			unsigned idx = order[q];
			unsigned ii = 0, jj = 0, seen = 0;
			unsigned e;

			for(ii = 0; ii < _K; ii++) {
				for(jj = ii; jj < _K; jj++) {
					if(seen == idx)
						goto found;
					seen++;
				}
			}
found:
			e = _zij(ii, jj);
			if(ii == jj)
				_quad_m(rng, w->u, w->u + _M, w->p1, v0 + ii * _V, v1 + ii * _V, v0 + ii * _V, v1 + ii * _V, 1);
			else
				_quad_m(rng, w->u, w->u + _M, w->p1, v0 + ii * _V, v1 + ii * _V, v0 + jj * _V, v1 + jj * _V, 0);
			_xor_pow_sh(w->y, w->y + _M, w->u, w->u + _M, e);
			for(c = 0; c < _O; c++) {
				uint8_t col0[_M], col1[_M], out0[_M], out1[_M];

				for(rr = 0; rr < _M; rr++) {
					col0[rr] = M0[(jj * _M + rr) * _O + c];
					col1[rr] = M1[(jj * _M + rr) * _O + c];
				}
				_mul_pow(out0, col0, e);
				_mul_pow(out1, col1, e);
				for(rr = 0; rr < _M; rr++) {
					w->A[rr * _KO + ii * _O + c] ^= out0[rr];
					w->A[_M * _KO + rr * _KO + ii * _O + c] ^= out1[rr];
				}
				if(ii != jj) {
					for(rr = 0; rr < _M; rr++) {
						col0[rr] = M0[(ii * _M + rr) * _O + c];
						col1[rr] = M1[(ii * _M + rr) * _O + c];
					}
					_mul_pow(out0, col0, e);
					_mul_pow(out1, col1, e);
					for(rr = 0; rr < _M; rr++) {
						w->A[rr * _KO + jj * _O + c] ^= out0[rr];
						w->A[_M * _KO + rr * _KO + jj * _O + c] ^= out1[rr];
					}
				}
				mp_crypto_wipe(col0, sizeof(col0));
				mp_crypto_wipe(col1, sizeof(col1));
				mp_crypto_wipe(out0, sizeof(out0));
				mp_crypto_wipe(out1, sizeof(out1));
			}
		}
	}
}

static unsigned int _sign_m(_mayo_work_t *w, const uint8_t *priv, uint8_t *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_mask_rng_t rng;
	uint8_t zero[16];
	unsigned try, i, r, c;
	uint32_t have[2] = { 0, 0 };
	uint8_t next[2 * MP_CRYPTO_MAYO_SK_SIZE];

	if(!_randomizer(w->rnd))
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	memcpy(w->sk0, priv, MP_CRYPTO_MAYO_SK_SIZE);
	memcpy(w->sk1, priv + MP_CRYPTO_MAYO_SK_SIZE, MP_CRYPTO_MAYO_SK_SIZE);
	mp_crypto_shake256(w->digest, MP_CRYPTO_MAYO_DIGEST, msg, len);
	{
		uint8_t pub[MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT];
		uint8_t s0[MP_CRYPTO_MAYO_SALT], s1[MP_CRYPTO_MAYO_SALT];

		memcpy(pub, w->digest, MP_CRYPTO_MAYO_DIGEST);
		memcpy(pub + MP_CRYPTO_MAYO_DIGEST, w->rnd, MP_CRYPTO_MAYO_SALT);
		_shake_m(&rng, s0, s1, MP_CRYPTO_MAYO_SALT, pub, NULL, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT,
			w->sk0, w->sk1, MP_CRYPTO_MAYO_SK_SIZE, NULL, 0);
		_openb(w->salt, s0, s1, MP_CRYPTO_MAYO_SALT);
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		mp_crypto_wipe(pub, sizeof(pub));
	}
	memcpy(w->cat, w->digest, MP_CRYPTO_MAYO_DIGEST);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST, w->salt, MP_CRYPTO_MAYO_SALT);
	mp_crypto_shake256(w->hash, (_M / 2u) + 32u, w->cat, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT);
	_dec_vec(w->tgt, _M, w->hash);
	mp_ct_public_mem(w->hash + (_M / 2u), 32);
	memset(zero, 0, 16);
	_aes_ctr(w->hash + (_M / 2u), w->hash + (_M / 2u) + 16u, w->lbytes, _LB);
	for(c = 0; c < _N; c++) {
		for(r = 0; r < _M; r++)
			w->lam[r * _N + c] = _nib(w->lbytes, c * _M + r);
	}
	_expand_m(&rng, w, 0);
	memset(w->vi_keep, 0, _K * _V * 2u);
	memset(w->x_keep, 0, _KO * 2u);
	for(try = 0; try < _TRIES; try++) {
		uint32_t packed, ok[2], nh[2], take[2];

		_attempt_m(&rng, w, (uint8_t)try);
		packed = _solve_m(&rng, w);
		ok[0] = packed & 1u;
		ok[1] = (packed >> 16) & 1u;
		_notb(nh, have);
		_andb(&rng, take, ok, nh);
		_orb(&rng, have, have, take);
		for(i = 0; i < _K * _V; i++) {
			uint8_t z[2];

			_seln(&rng, z, take, w->vi[i], w->vi[_K * _V + i], w->vi_keep[i], w->vi_keep[_K * _V + i]);
			w->vi_keep[i] = z[0];
			w->vi_keep[_K * _V + i] = z[1];
		}
		for(i = 0; i < _KO; i++) {
			uint8_t z[2];

			_seln(&rng, z, take, w->x[i], w->x[_KO + i], w->x_keep[i], w->x_keep[_KO + i]);
			w->x_keep[i] = z[0];
			w->x_keep[_KO + i] = z[1];
		}
	}
	/* The combined success of the fixed attempt loop is the API result. */
	if(mp_ct_public(mp_crypto_mask_is_zero(&rng, have))) {
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(zero, sizeof(zero));
		return(0);
	}
	for(i = 0; i < _K; i++) {
		uint8_t *x0 = w->x_keep + i * _O;
		uint8_t *x1 = w->x_keep + _KO + i * _O;
		uint8_t *vv0 = w->vi_keep + i * _V;
		uint8_t *vv1 = w->vi_keep + _K * _V + i * _V;

		for(r = 0; r < _V; r++) {
			uint8_t a0 = vv0[r], a1 = vv1[r];

			for(c = 0; c < _O; c++) {
				uint8_t z[2];

				_mulm(&rng, z, _O0(w)[r * _O + c], _O1(w)[r * _O + c], x0[c], x1[c]);
				a0 ^= z[0];
				a1 ^= z[1];
			}
			w->sv[i * _N + r] = (uint8_t)(a0 ^ a1);
		}
		for(c = 0; c < _O; c++)
			w->sv[i * _N + _V + c] = (uint8_t)(x0[c] ^ x1[c]);
	}
	mp_ct_public_mem(w->sv, _K * _N);
	_enc_vec(sig, w->sv, _K * _N);
	memcpy(sig + ((_K * _N + 1u) / 2u), w->salt, MP_CRYPTO_MAYO_SALT);
	mp_ct_public_mem(sig, MP_CRYPTO_MAYO_SIG_SIZE);
	memcpy(next, w->sk0, MP_CRYPTO_MAYO_SK_SIZE);
	memcpy(next + MP_CRYPTO_MAYO_SK_SIZE, w->sk1, MP_CRYPTO_MAYO_SK_SIZE);
	mp_crypto_mask_refresh_bytes(&rng, next, next + MP_CRYPTO_MAYO_SK_SIZE, MP_CRYPTO_MAYO_SK_SIZE);
	memcpy(priv_out, next, MP_CRYPTO_MAYO_PRIV);
	mp_crypto_wipe(next, sizeof(next));
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(zero, sizeof(zero));
	return(MP_CRYPTO_MAYO_SIG_SIZE);
}

static mp_ret_t _keypair_m(_mayo_work_t *w, const uint8_t *seed, void *priv, void *pub) {
	mp_crypto_mask_rng_t rng;
	uint8_t *pk = pub;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_mask_fill(&rng, w->sk1, MP_CRYPTO_MAYO_SK_SIZE);
	{
		unsigned i;

		for(i = 0; i < MP_CRYPTO_MAYO_SK_SIZE; i++)
			w->sk0[i] = (uint8_t)(seed[i] ^ w->sk1[i]);
	}
	_expand_m(&rng, w, 1);
	memcpy(pk, w->seedpk, 16);
	memcpy(pk + 16, w->p3, _P3B);
	memcpy(priv, w->sk0, MP_CRYPTO_MAYO_SK_SIZE);
	memcpy((uint8_t *)priv + MP_CRYPTO_MAYO_SK_SIZE, w->sk1, MP_CRYPTO_MAYO_SK_SIZE);
	mp_ct_public_mem(pk, MP_CRYPTO_MAYO_PK_SIZE);
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#ifdef MP_CRYPTO_MASK_TVLA
/* One share of a masked product. The TVLA program calls this. */
static void mayo_tvla_mul(mp_crypto_mask_rng_t *rng, uint8_t a, uint8_t b) {
	uint8_t z[2], a1, b1;

	a1 = (uint8_t)mp_crypto_mask_word(rng);
	b1 = (uint8_t)mp_crypto_mask_word(rng);
	_gf_mul_m(rng, z, (uint8_t)(a ^ a1), a1, (uint8_t)(b ^ b1), b1);
	MP_CRYPTO_MASK_PROBE(z[0]);
	mp_crypto_wipe(z, sizeof(z));
}
#endif
