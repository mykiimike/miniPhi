/* Included from mask.c. Masked fixed-weight sampling. */

static uint64_t _onehot_pub(unsigned b) {
	uint32_t lo = 0, hi = 0;

	if(b < 32u)
		lo = UINT32_C(1) << b;
	else
		hi = UINT32_C(1) << (b - 32u);
	return((uint64_t)lo | ((uint64_t)hi << 32));
}

static void _sca_load3(uint32_t c[2], const uint8_t *b0, const uint8_t *b1, unsigned off) {
	c[0] = (uint32_t)b0[off] | ((uint32_t)b0[off + 1u] << 8) | ((uint32_t)b0[off + 2u] << 16);
	mp_crypto_mask_gap(0, 0);
	c[1] = (uint32_t)b1[off] | ((uint32_t)b1[off + 1u] << 8) | ((uint32_t)b1[off + 2u] << 16);
}

static void _sca_load4(uint32_t c[2], const uint8_t *b0, const uint8_t *b1, unsigned off) {
	c[0] = mp_ct_load32(b0 + off);
	mp_crypto_mask_gap(0, 0);
	c[1] = mp_ct_load32(b1 + off);
}

/* Three bytes at a secret index. XOR accumulates a one-hot: a zero mask is a sharing of zero and does not change the value. */
static void _sca_gather3(mp_crypto_mask_rng_t *rng, uint32_t c[2], const uint8_t *b0, const uint8_t *b1, unsigned nbytes, const uint32_t idx[2]) {
	uint32_t one[2], two[2], i1[2], i2[2], acc[3][2];
	unsigned k, t;

	one[0] = 1;
	one[1] = 0;
	two[0] = 2;
	two[1] = 0;
	mp_crypto_mask_add(rng, i1, idx, one);
	mp_crypto_mask_add(rng, i2, idx, two);
	for(t = 0; t < 3u; t++) {
		acc[t][0] = 0;
		acc[t][1] = 0;
	}
	for(k = 0; k < nbytes; k++) {
		uint32_t pub[2], eq0[2], eq1[2], eq2[2], byte[2], hit[2];
		uint32_t *eqs[3];

		pub[0] = k;
		pub[1] = 0;
		mp_crypto_mask_eq_mask(rng, eq0, idx, pub);
		mp_crypto_mask_eq_mask(rng, eq1, i1, pub);
		mp_crypto_mask_eq_mask(rng, eq2, i2, pub);
		byte[0] = b0[k] & 0xffu;
		byte[1] = b1[k] & 0xffu;
		eqs[0] = eq0;
		eqs[1] = eq1;
		eqs[2] = eq2;
		for(t = 0; t < 3u; t++) {
			mp_crypto_mask_and(rng, hit, byte, eqs[t]);
			acc[t][0] ^= hit[0];
			acc[t][1] ^= hit[1];
		}
	}
	c[0] = (acc[0][0] & 0xffu) ^ ((acc[1][0] & 0xffu) << 8) ^ ((acc[2][0] & 0xffu) << 16);
	mp_crypto_mask_gap(0, 0);
	c[1] = (acc[0][1] & 0xffu) ^ ((acc[1][1] & 0xffu) << 8) ^ ((acc[2][1] & 0xffu) << 16);
	mp_crypto_wipe(acc, sizeof(acc));
}

static void _sca_accept_trial(mp_crypto_mask_rng_t *rng, uint32_t sup[][2], uint32_t valid[][2], uint32_t acc[2], uint32_t used_io[2], const uint32_t cand[2]) {
	uint32_t live[2], range[2], red[2], found[2], accept[2];
	uint32_t w[2], th[2], diff[2], nfound[2], tmp[2];
	unsigned j;

	w[0] = _OMEGA;
	w[1] = 0;
	mp_crypto_mask_sub(rng, diff, acc, w);
	mp_crypto_mask_msb(rng, live, diff);
	th[0] = _THRESH;
	th[1] = 0;
	mp_crypto_mask_sub(rng, diff, cand, th);
	mp_crypto_mask_msb(rng, range, diff);
	mp_crypto_mask_barrett(rng, red, cand, _N, _MU);
	found[0] = 0;
	found[1] = 0;
	for(j = 0; j < _OMEGA; j++) {
		uint32_t eq[2], earlier[2], hit[2], jv[2], orv[2];

		jv[0] = j;
		jv[1] = 0;
		mp_crypto_mask_eq_mask(rng, eq, sup[j], red);
		mp_crypto_mask_sub(rng, diff, jv, acc);
		mp_crypto_mask_msb(rng, earlier, diff);
		mp_crypto_mask_and(rng, hit, eq, earlier);
		mp_crypto_mask_or(rng, orv, found, hit);
		found[0] = orv[0];
		mp_crypto_mask_gap(0, 0);
		found[1] = orv[1];
	}
	nfound[0] = ~found[0];
	nfound[1] = found[1];
	mp_crypto_mask_and(rng, tmp, range, nfound);
	mp_crypto_mask_and(rng, accept, tmp, live);
	for(j = 0; j < _OMEGA; j++) {
		uint32_t eq[2], slot[2], next[2], jv[2];

		jv[0] = j;
		jv[1] = 0;
		mp_crypto_mask_eq_mask(rng, eq, jv, acc);
		mp_crypto_mask_and(rng, slot, eq, accept);
		mp_crypto_mask_select(rng, next, slot, red, sup[j]);
		sup[j][0] = next[0];
		mp_crypto_mask_gap(0, 0);
		sup[j][1] = next[1];
		valid[j][0] ^= slot[0];
		mp_crypto_mask_gap(0, 0);
		valid[j][1] ^= slot[1];
	}
	{
		uint32_t bit[2], add3[2];

		bit[0] = accept[0] & 1u;
		mp_crypto_mask_gap(0, 0);
		bit[1] = accept[1] & 1u;
		mp_crypto_mask_add(rng, acc, acc, bit);
		if(used_io) {
			add3[0] = live[0] & 3u;
			mp_crypto_mask_gap(0, 0);
			add3[1] = live[1] & 3u;
			mp_crypto_mask_add(rng, used_io, used_io, add3);
			mp_crypto_wipe(add3, sizeof(add3));
		}
		mp_crypto_wipe(bit, sizeof(bit));
	}
	mp_crypto_wipe(red, sizeof(red));
	mp_crypto_wipe(found, sizeof(found));
	mp_crypto_wipe(accept, sizeof(accept));
}

static void _sca_scatter(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint64_t *y0, uint64_t *y1, uint32_t sup[][2], const uint32_t valid[][2], unsigned weight, int shuffle) {
	unsigned i, w, b, k;

	memset(y0, 0, _NW * 8u);
	memset(y1, 0, _NW * 8u);
	if(shuffle)
		_sca_order(ws, rng, weight);
	for(k = 0; k < weight; k++) {
		uint32_t wi[2], bi[2];
		uint64_t hot[2];

		i = shuffle ? _sca_idx(ws, k) : k;
		wi[0] = sup[i][0] >> 6;
		mp_crypto_mask_gap(0, 0);
		wi[1] = sup[i][1] >> 6;
		bi[0] = sup[i][0] & 63u;
		mp_crypto_mask_gap(0, 0);
		bi[1] = sup[i][1] & 63u;
		for(b = 0; b < 64u; b++) {
			uint32_t eq[2], pub[2];

			pub[0] = b;
			pub[1] = 0;
			mp_crypto_mask_eq_mask(rng, eq, bi, pub);
			_sca_store_dup(&ws->sca_hot[0][b], 0u - (eq[0] & 1u));
			mp_crypto_mask_gap(0, 0);
			_sca_store_dup(&ws->sca_hot[1][b], 0u - (eq[1] & 1u));
		}
		hot[0] = 0;
		for(b = 0; b < 64u; b++)
			hot[0] |= _onehot_pub(b) & ws->sca_hot[0][b];
		mp_crypto_mask_gap(0, 0);
		hot[1] = 0;
		for(b = 0; b < 64u; b++)
			hot[1] |= _onehot_pub(b) & ws->sca_hot[1][b];
		mp_crypto_mask_gap(ws->sca_hot, sizeof(ws->sca_hot));
		if(valid) {
			uint64_t vm[2], masked[2];

			_sca_store_dup(&vm[0], valid[i][0]);
			mp_crypto_mask_gap(0, 0);
			_sca_store_dup(&vm[1], valid[i][1]);
			mp_crypto_mask_and64(rng, masked, hot, vm);
			hot[0] = masked[0];
			hot[1] = masked[1];
			mp_crypto_wipe(vm, sizeof(vm));
			mp_crypto_wipe(masked, sizeof(masked));
		}
		for(w = 0; w < _NW; w++) {
			uint32_t eq[2], pub[2];
			uint64_t em[2], bit[2];

			pub[0] = w;
			pub[1] = 0;
			mp_crypto_mask_eq_mask(rng, eq, wi, pub);
			_sca_store_dup(&em[0], eq[0]);
			mp_crypto_mask_gap(0, 0);
			_sca_store_dup(&em[1], eq[1]);
			mp_crypto_mask_and64(rng, bit, hot, em);
			ws->sca_acc[w] = bit[0];
			mp_crypto_mask_gap(0, 0);
			ws->sca_rot[w] = bit[1];
		}
		mp_crypto_mask_gap(0, 0);
		for(w = 0; w < _NW; w++)
			y0[w] ^= ws->sca_acc[w];
		mp_crypto_mask_gap(0, 0);
		for(w = 0; w < _NW; w++)
			y1[w] ^= ws->sca_rot[w];
		mp_crypto_mask_gap(ws->sca_acc, sizeof(ws->sca_acc));
		mp_crypto_mask_gap(ws->sca_rot, sizeof(ws->sca_rot));
	}
	_sca_refresh_vec(ws, rng, y0, y1);
	y0[_NW - 1] &= (uint64_t)_RED;
	mp_crypto_mask_gap(0, 0);
	y1[_NW - 1] &= (uint64_t)_RED;
	MP_CRYPTO_MASK_PROBE((uint32_t)y0[0]);
}

static void _sca_sample(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *rnd0, const uint8_t *rnd1, uint64_t *y0, uint64_t *y1, unsigned weight) {
	uint32_t sup[MP_CRYPTO_HQC_OMEGA_R][2];
	unsigned i, j, k;

	memset(sup, 0, sizeof(sup));
	_sca_order(ws, rng, weight);
	for(k = 0; k < weight; k++) {
		uint32_t a[2], hi[2], pub[2];

		i = _sca_idx(ws, k);
		_sca_load4(a, rnd0, rnd1, 4u * i);
		mp_crypto_mask_mulhi(rng, hi, a, _N - (uint32_t)i);
		pub[0] = (uint32_t)i;
		pub[1] = 0;
		mp_crypto_mask_add(rng, sup[i], hi, pub);
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(hi, sizeof(hi));
	}
	for(i = weight - 1u; i-- > 0u;) {
		uint32_t found[2];

		found[0] = 0;
		found[1] = 0;
		for(j = i + 1u; j < weight; j++) {
			uint32_t eq[2], orv[2];

			mp_crypto_mask_eq_mask(rng, eq, sup[j], sup[i]);
			mp_crypto_mask_or(rng, orv, found, eq);
			found[0] = orv[0];
			mp_crypto_mask_gap(0, 0);
			found[1] = orv[1];
		}
		{
			uint32_t pub[2], next[2];

			pub[0] = (uint32_t)i;
			pub[1] = 0;
			mp_crypto_mask_select(rng, next, found, pub, sup[i]);
			sup[i][0] = next[0];
			mp_crypto_mask_gap(0, 0);
			sup[i][1] = next[1];
			mp_crypto_wipe(found, sizeof(found));
		}
	}
	_sca_scatter(ws, rng, y0, y1, sup, 0, weight, 1);
	mp_crypto_wipe(sup, sizeof(sup));
}

/* bad receives Boolean shares of an all-ones mask on exhaustion. */
static void _sca_sample1(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint64_t *y0, uint64_t *y1, const uint8_t *b0, const uint8_t *b1, unsigned nbytes, const uint32_t *start, uint32_t *used_out, uint32_t bad[2]) {
	const uint32_t weight[2] = { _OMEGA, 0 };
	uint32_t sup[MP_CRYPTO_HQC_OMEGA][2];
	uint32_t valid[MP_CRYPTO_HQC_OMEGA][2];
	uint32_t acc[2], used[2];
	unsigned t;

	memset(sup, 0, sizeof(sup));
	memset(valid, 0, sizeof(valid));
	acc[0] = 0;
	acc[1] = 0;
	used[0] = 0;
	used[1] = 0;
	for(t = 0; t < _TRIALS; t++) {
		uint32_t cand[2];

		if(start) {
			uint32_t step[2], idx[2];

			step[0] = 3u * t;
			step[1] = 0;
			mp_crypto_mask_add(rng, idx, start, step);
			_sca_gather3(rng, cand, b0, b1, nbytes, idx);
			mp_crypto_wipe(idx, sizeof(idx));
		} else
			_sca_load3(cand, b0, b1, 3u * t);
		_sca_accept_trial(rng, sup, valid, acc, used, cand);
		mp_crypto_wipe(cand, sizeof(cand));
	}
	_sca_scatter(ws, rng, y0, y1, sup, valid, _OMEGA, 0);
	if(used_out) {
		used_out[0] = used[0];
		mp_crypto_mask_gap(0, 0);
		used_out[1] = used[1];
	}
	mp_crypto_mask_eq_mask(rng, bad, acc, weight);
	bad[0] = ~bad[0];
	mp_crypto_wipe(sup, sizeof(sup));
	mp_crypto_wipe(valid, sizeof(valid));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(used, sizeof(used));
}

