/* Included from mask.c. Masked Reed-Muller and Reed-Solomon decoders. */

static void _sca_abs(mp_crypto_mask_rng_t *rng, uint32_t absv[2], uint32_t val[2], const uint32_t arith[2]) {
	uint32_t a[2], neg[2], z[2], sm[2], xorv[2], mand[2];

	a[0] = arith[0];
	mp_crypto_mask_gap(0, 0);
	a[1] = arith[1];
	mp_crypto_mask_a2b(rng, a, 32);
	val[0] = a[0];
	mp_crypto_mask_gap(0, 0);
	val[1] = a[1];
	z[0] = 0;
	z[1] = 0;
	mp_crypto_mask_sub(rng, neg, z, val);
	mp_crypto_mask_msb(rng, sm, val);
	xorv[0] = val[0] ^ neg[0];
	mp_crypto_mask_gap(0, 0);
	xorv[1] = val[1] ^ neg[1];
	mp_crypto_mask_and(rng, mand, xorv, sm);
	absv[0] = val[0] ^ mand[0];
	mp_crypto_mask_gap(0, 0);
	absv[1] = val[1] ^ mand[1];
}

static void _sca_rm_symbol(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *b0, uint8_t *b1, const uint64_t *c0, const uint64_t *c1, unsigned sym) {
	uint32_t (*src)[128];
	uint32_t (*dst)[128];
	uint32_t best_abs[2], best_val[2], best_idx[2];
	unsigned k, copy, pass, i;
	unsigned base = sym * _MULT * 2u;
	uint8_t *bits0 = ws->sca_rnd[0];
	uint8_t *bits1 = ws->sca_rnd[1];

	for(k = 0; k < 128u; k++) {
		unsigned part = k >> 5;
		unsigned bit = ((k & 31u) ^ 7u) + 32u * (part & 1u);
		unsigned half = part >> 1;

		for(copy = 0; copy < _MULT; copy++)
			bits0[_MULT * k + copy] = (uint8_t)_bit64(c0[base + 2u * copy + half], bit);
	}
	mp_crypto_mask_gap(0, 0);
	for(k = 0; k < 128u; k++) {
		unsigned part = k >> 5;
		unsigned bit = ((k & 31u) ^ 7u) + 32u * (part & 1u);
		unsigned half = part >> 1;

		for(copy = 0; copy < _MULT; copy++)
			bits1[_MULT * k + copy] = (uint8_t)_bit64(c1[base + 2u * copy + half], bit);
	}
	mp_crypto_mask_gap(0, 0);
	for(k = 0; k < 128u; k++) {
		uint32_t sum0 = 0, sum1 = 0;

		for(copy = 0; copy < _MULT; copy++) {
			uint32_t sh[2];

			sh[0] = bits0[_MULT * k + copy];
			mp_crypto_mask_gap(0, 0);
			sh[1] = bits1[_MULT * k + copy];
			mp_crypto_mask_refresh(rng, sh);
			mp_crypto_mask_b2a(rng, sh, 32);
			sum0 += 1u - 2u * sh[0];
			mp_crypto_mask_gap(0, 0);
			sum1 += 0u - 2u * sh[1];
		}
		ws->rm_a[0][k] = sum0;
		mp_crypto_mask_gap(0, 0);
		ws->rm_a[1][k] = sum1;
	}
	mp_crypto_mask_gap(bits0, 128u * _MULT);
	mp_crypto_mask_gap(bits1, 128u * _MULT);
	src = ws->rm_a;
	dst = ws->rm_b;
	for(pass = 0; pass < 7u; pass++) {
		for(i = 0; i < 64u; i++) {
			dst[0][i] = src[0][2u * i] + src[0][2u * i + 1u];
			dst[0][i + 64u] = src[0][2u * i] - src[0][2u * i + 1u];
		}
		mp_crypto_mask_gap(0, 0);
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
		mp_crypto_mask_gap(0, 0);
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
		mp_crypto_mask_gap(0, 0);
		coeff[1] = src[1][i];
		_sca_abs(rng, absv, val, coeff);
		mp_crypto_mask_sub(rng, diff, best_abs, absv);
		mp_crypto_mask_msb(rng, lt, diff);
		r = mp_crypto_mask_word(rng);
		idx[0] = i ^ r;
		idx[1] = r;
		mp_crypto_mask_select(rng, nabs, lt, absv, best_abs);
		mp_crypto_mask_select(rng, nval, lt, val, best_val);
		mp_crypto_mask_select(rng, nidx, lt, idx, best_idx);
		best_abs[0] = nabs[0];
		mp_crypto_mask_gap(0, 0);
		best_abs[1] = nabs[1];
		best_val[0] = nval[0];
		mp_crypto_mask_gap(0, 0);
		best_val[1] = nval[1];
		best_idx[0] = nidx[0];
		mp_crypto_mask_gap(0, 0);
		best_idx[1] = nidx[1];
	}
	{
		uint32_t b[2];

		b[0] = (best_idx[0] & 127u) | ((best_val[0] >> 31) << 7);
		mp_crypto_mask_gap(0, 0);
		b[1] = (best_idx[1] & 127u) | ((best_val[1] >> 31) << 7);
		mp_crypto_mask_refresh(rng, b);
		*b0 = (uint8_t)b[0];
		mp_crypto_mask_gap(0, 0);
		*b1 = (uint8_t)b[1];
		MP_CRYPTO_MASK_PROBE(b[0]);
		mp_crypto_wipe(b, sizeof(b));
	}
	mp_crypto_wipe(best_abs, sizeof(best_abs));
	mp_crypto_wipe(best_val, sizeof(best_val));
	mp_crypto_wipe(best_idx, sizeof(best_idx));
}

static void _sca_eval(uint32_t y[2], const uint32_t poly[][2], unsigned deg, uint8_t x) {
	unsigned i;
	uint32_t y0 = 0, y1 = 0;

	for(i = deg + 1u; i-- > 0;)
		y0 = _gf_mul((uint8_t)y0, x) ^ (poly[i][0] & 0xffu);
	mp_crypto_mask_gap(0, 0);
	for(i = deg + 1u; i-- > 0;)
		y1 = _gf_mul((uint8_t)y1, x) ^ (poly[i][1] & 0xffu);
	y[0] = y0;
	mp_crypto_mask_gap(0, 0);
	y[1] = y1;
}

static void _sca_rs_syndrome(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint32_t S[][2], const uint32_t c[][2]) {
	unsigned i, j, k;

	_sca_order(ws, rng, 2u * _T);
	for(k = 0; k < 2u * _T; k++) {
		uint8_t x;
		uint32_t y0 = 0, y1 = 0;

		i = _sca_idx(ws, k);
		x = _exp[i + 1u];
		for(j = _N1; j-- > 0;)
			y0 = _gf_mul((uint8_t)y0, x) ^ (c[j][0] & 0xffu);
		mp_crypto_mask_gap(0, 0);
		for(j = _N1; j-- > 0;)
			y1 = _gf_mul((uint8_t)y1, x) ^ (c[j][1] & 0xffu);
		S[i][0] = y0;
		mp_crypto_mask_gap(0, 0);
		S[i][1] = y1;
	}
}

static void _sca_rs_elp(mp_crypto_mask_rng_t *rng, uint32_t sigma[][2], const uint32_t S[][2]) {
	uint32_t sig[_T + 1u][2], X[_T + 1u][2], copy[_T + 1u][2];
	uint32_t deg[2], deg_p[2], pp[2], d_p[2], d[2];
	unsigned mu, i;

	memset(sig, 0, sizeof(sig));
	memset(X, 0, sizeof(X));
	sig[0][0] = 1;
	X[1][0] = 1;
	d[0] = S[0][0] & 0xffu;
	mp_crypto_mask_gap(0, 0);
	d[1] = S[0][1] & 0xffu;
	deg[0] = 0;
	deg[1] = 0;
	deg_p[0] = 0;
	deg_p[1] = 0;
	pp[0] = 0xffffu;
	pp[1] = 0;
	d_p[0] = 1;
	d_p[1] = 0;
	for(mu = 0; mu < 2u * _T; mu++) {
		uint32_t deg_copy[2], dd[2], inv[2], deg_X[2], deg_Xsp[2];
		uint32_t mask1[2], mask2[2], mask12[2], diff[2], mu_s[2];

		deg_copy[0] = deg[0];
		mp_crypto_mask_gap(0, 0);
		deg_copy[1] = deg[1];
		_sca_gf_inv(rng, inv, d_p);
		_sca_gf_mul(rng, dd, d, inv);
		mu_s[0] = mu;
		mu_s[1] = 0;
		mp_crypto_mask_sub(rng, diff, mu_s, pp);
		deg_X[0] = diff[0] & 0xffffu;
		mp_crypto_mask_gap(0, 0);
		deg_X[1] = diff[1] & 0xffffu;
		mp_crypto_mask_add(rng, deg_Xsp, deg_X, deg_p);
		deg_Xsp[0] &= 0xffffu;
		mp_crypto_mask_gap(0, 0);
		deg_Xsp[1] &= 0xffffu;
		_sca_nz_mask(rng, mask1, d);
		mp_crypto_mask_sub(rng, diff, deg, deg_Xsp);
		mp_crypto_mask_msb(rng, mask2, diff);
		mp_crypto_mask_and(rng, mask12, mask1, mask2);
		memcpy(copy, sig, sizeof(sig));
		for(i = 1; i <= _T; i++) {
			uint32_t prod[2];

			if(i > mu + 1u)
				continue;
			_sca_gf_mul(rng, prod, dd, X[i]);
			sig[i][0] ^= prod[0];
			mp_crypto_mask_gap(0, 0);
			sig[i][1] ^= prod[1];
			sig[i][0] &= 0xffu;
			sig[i][1] &= 0xffu;
		}
		mp_crypto_mask_select(rng, deg, mask12, deg_Xsp, deg);
		deg[0] &= 0xffffu;
		deg[1] &= 0xffffu;
		for(i = _T; i > 0u; i--)
			mp_crypto_mask_select(rng, X[i], mask12, copy[i - 1u], X[i - 1u]);
		mp_crypto_mask_select(rng, deg_p, mask12, deg_copy, deg_p);
		mp_crypto_mask_select(rng, pp, mask12, mu_s, pp);
		pp[0] &= 0xffffu;
		pp[1] &= 0xffffu;
		mp_crypto_mask_select(rng, d_p, mask12, d, d_p);
		d_p[0] &= 0xffu;
		d_p[1] &= 0xffu;
		if(mu + 1u < 2u * _T) {
			d[0] = S[mu + 1u][0] & 0xffu;
			mp_crypto_mask_gap(0, 0);
			d[1] = S[mu + 1u][1] & 0xffu;
			for(i = 1; i <= _T; i++) {
				uint32_t prod[2];

				if(i > mu + 1u)
					continue;
				_sca_gf_mul(rng, prod, sig[i], S[mu + 1u - i]);
				d[0] ^= prod[0];
				mp_crypto_mask_gap(0, 0);
				d[1] ^= prod[1];
			}
			d[0] &= 0xffu;
			d[1] &= 0xffu;
		}
	}
	for(i = 0; i <= _T; i++)
		sigma[i][0] = sig[i][0] & 0xffu;
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i <= _T; i++)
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

static void _sca_batch_inv(mp_crypto_mask_rng_t *rng, uint32_t inv[][2], const uint32_t a[][2], unsigned n) {
	uint32_t prefix[32][2];
	uint32_t acc[2], inv_all[2], suffix[2], one[2];
	unsigned i;

	one[0] = 1;
	one[1] = 0;
	acc[0] = 1;
	acc[1] = 0;
	for(i = 0; i < n; i++) {
		uint32_t z[2], safe[2], next[2];

		_sca_zero_ff(rng, z, a[i]);
		mp_crypto_mask_select(rng, safe, z, one, a[i]);
		safe[0] &= 0xffu;
		safe[1] &= 0xffu;
		prefix[i][0] = acc[0];
		mp_crypto_mask_gap(0, 0);
		prefix[i][1] = acc[1];
		_sca_gf_mul(rng, next, acc, safe);
		acc[0] = next[0];
		mp_crypto_mask_gap(0, 0);
		acc[1] = next[1];
	}
	_sca_gf_inv(rng, inv_all, acc);
	suffix[0] = 1;
	suffix[1] = 0;
	for(i = n; i-- > 0;) {
		uint32_t z[2], safe[2], except[2], prod[2], next[2];

		_sca_zero_ff(rng, z, a[i]);
		mp_crypto_mask_select(rng, safe, z, one, a[i]);
		safe[0] &= 0xffu;
		safe[1] &= 0xffu;
		_sca_gf_mul(rng, except, prefix[i], suffix);
		_sca_gf_mul(rng, prod, except, inv_all);
		inv[i][0] = prod[0];
		mp_crypto_mask_gap(0, 0);
		inv[i][1] = prod[1];
		_sca_gf_mul(rng, next, suffix, safe);
		suffix[0] = next[0];
		mp_crypto_mask_gap(0, 0);
		suffix[1] = next[1];
	}
	mp_crypto_wipe(prefix, sizeof(prefix));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(inv_all, sizeof(inv_all));
	mp_crypto_wipe(suffix, sizeof(suffix));
}

static void _sca_rs_correct(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, const uint32_t cdw[][2], const uint32_t S[][2], const uint32_t sigma[][2]) {
	uint32_t z[_T + 1u][2], odd[_T + 1u][2];
	uint32_t num[32][2], den[32][2], invden[32][2], root[32][2];
	unsigned i, j, k;

	memset(z, 0, sizeof(z));
	memset(odd, 0, sizeof(odd));
	z[0][0] = 1;
	for(i = 0; i < _T; i++) {
		uint32_t acc[2];

		acc[0] = S[i][0] & 0xffu;
		acc[1] = S[i][1] & 0xffu;
		for(j = 0; j < i; j++) {
			uint32_t prod[2];

			_sca_gf_mul(rng, prod, sigma[j + 1u], S[i - 1u - j]);
			acc[0] ^= prod[0];
			acc[1] ^= prod[1];
		}
		acc[0] ^= sigma[i + 1u][0];
		acc[1] ^= sigma[i + 1u][1];
		z[i + 1u][0] = acc[0] & 0xffu;
		mp_crypto_mask_gap(0, 0);
		z[i + 1u][1] = acc[1] & 0xffu;
	}
	for(i = 1; i <= _T; i += 2u) {
		odd[i][0] = sigma[i][0] & 0xffu;
		odd[i][1] = sigma[i][1] & 0xffu;
	}
	_sca_order(ws, rng, _K);
	for(k = 0; k < _K; k++) {
		unsigned pos;
		uint8_t beta;
		uint32_t yv[2];

		i = _sca_idx(ws, k);
		pos = (_N1 - _K) + i;
		beta = _exp[255u - pos];
		_sca_eval(yv, sigma, _T, beta);
		_sca_zero_ff(rng, root[i], yv);
		_sca_eval(num[i], z, _T, beta);
		_sca_eval(den[i], odd, _T, beta);
		num[i][0] &= 0xffu;
		num[i][1] &= 0xffu;
		den[i][0] &= 0xffu;
		den[i][1] &= 0xffu;
	}
	_sca_batch_inv(rng, invden, den, _K);
	for(i = 0; i < _K; i++) {
		unsigned pos = (_N1 - _K) + i;
		uint32_t zden[2], nnz[2], valid[2], mag[2], corr[2];

		_sca_zero_ff(rng, zden, den[i]);
		nnz[0] = ~zden[0];
		nnz[1] = zden[1];
		mp_crypto_mask_and(rng, valid, root[i], nnz);
		_sca_gf_mul(rng, mag, num[i], invden[i]);
		mp_crypto_mask_and(rng, corr, valid, mag);
		m0[i] = (uint8_t)((cdw[pos][0] ^ corr[0]) & 0xffu);
		mp_crypto_mask_gap(0, 0);
		m1[i] = (uint8_t)((cdw[pos][1] ^ corr[1]) & 0xffu);
	}
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(odd, sizeof(odd));
	mp_crypto_wipe(num, sizeof(num));
	mp_crypto_wipe(den, sizeof(den));
	mp_crypto_wipe(invden, sizeof(invden));
	mp_crypto_wipe(root, sizeof(root));
}

static void _sca_rs_decode(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, uint32_t cdw[][2]) {
	uint32_t S[2u * _T][2], sigma[_T + 1u][2];

	_sca_rs_syndrome(ws, rng, S, cdw);
	MP_CRYPTO_MASK_PROBE(S[0][0]);
	_sca_rs_elp(rng, sigma, S);
	_sca_rs_correct(ws, rng, m0, m1, cdw, S, sigma);
	MP_CRYPTO_MASK_PROBE(m0[0]);
	mp_crypto_wipe(S, sizeof(S));
	mp_crypto_wipe(sigma, sizeof(sigma));
}

static void _sca_decode(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, const uint64_t *c0, const uint64_t *c1) {
	uint32_t cdw[_N1][2];
	unsigned i, k;

	_sca_order(ws, rng, _N1);
	for(k = 0; k < _N1; k++) {
		uint8_t b0, b1;

		i = _sca_idx(ws, k);
		_sca_rm_symbol(ws, rng, &b0, &b1, c0, c1, i);
		cdw[i][0] = b0;
		mp_crypto_mask_gap(0, 0);
		cdw[i][1] = b1;
	}
	_sca_rs_decode(ws, rng, m0, m1, cdw);
	mp_crypto_wipe(cdw, sizeof(cdw));
}

