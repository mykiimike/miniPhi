/* Included from camellia.c when MP_CRYPTO_SCA is set. Linear steps run on
 * share 0, then a register scrub, then share 1. Each AND of a field
 * multiplication is mp_crypto_mask_and. FL's AND and OR are the masked
 * gadgets. The plain circuit in camellia.c is not compiled in this build. */

static void _cam_refresh64(mp_crypto_mask_rng_t *rng, uint64_t w[2]) {
	uint32_t lo[2], hi[2];

	lo[0] = (uint32_t)w[0];
	lo[1] = (uint32_t)w[1];
	hi[0] = (uint32_t)(w[0] >> 32);
	hi[1] = (uint32_t)(w[1] >> 32);
	mp_crypto_mask_refresh(rng, lo);
	mp_crypto_mask_scrub(rng);
	mp_crypto_mask_refresh(rng, hi);
	w[0] = (uint64_t)lo[0] | ((uint64_t)hi[0] << 32);
	w[1] = (uint64_t)lo[1] | ((uint64_t)hi[1] << 32);
	mp_crypto_wipe(lo, sizeof(lo));
	mp_crypto_wipe(hi, sizeof(hi));
}

static void _cam_set64(mp_crypto_mask_rng_t *rng, uint64_t dst[2], uint64_t value) {
	dst[0] = value;
	dst[1] = 0;
	_cam_refresh64(rng, dst);
}

static void _cam_apply_sca(mp_crypto_mask_rng_t *rng, uint32_t p[8][2], const uint8_t *m) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		a[i] = p[i][0];
		b[i] = p[i][1];
	}
	_cam_apply(a, m);
	mp_crypto_mask_scrub(rng);
	_cam_apply(b, m);
	for(i = 0; i < 8u; i++) {
		p[i][0] = a[i];
		p[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _cam_rot_lanes_sca(mp_crypto_mask_rng_t *rng, uint32_t p[8][2], uint32_t mask, unsigned int left) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		a[i] = p[i][0];
		b[i] = p[i][1];
	}
	_cam_rot_lanes(a, mask, left);
	mp_crypto_mask_scrub(rng);
	_cam_rot_lanes(b, mask, left);
	for(i = 0; i < 8u; i++) {
		p[i][0] = a[i];
		p[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _cam_p_sca(mp_crypto_mask_rng_t *rng, uint32_t p[8][2]) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		a[i] = p[i][0];
		b[i] = p[i][1];
	}
	_cam_p(a);
	mp_crypto_mask_scrub(rng);
	_cam_p(b);
	for(i = 0; i < 8u; i++) {
		p[i][0] = a[i];
		p[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _cam_sq_sca(mp_crypto_mask_rng_t *rng, uint32_t dst[8][2], const uint32_t src[8][2]) {
	uint32_t a[8], b[8], ao[8], bo[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		a[i] = src[i][0];
		b[i] = src[i][1];
	}
	_cam_sq(ao, a);
	mp_crypto_mask_scrub(rng);
	_cam_sq(bo, b);
	for(i = 0; i < 8u; i++) {
		dst[i][0] = ao[i];
		dst[i][1] = bo[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(ao, sizeof(ao));
	mp_crypto_wipe(bo, sizeof(bo));
}

static void _cam_mul_sca(mp_crypto_mask_rng_t *rng, uint32_t dst[8][2], const uint32_t a[8][2], const uint32_t b[8][2]) {
	uint32_t pp[15][2];
	uint32_t out0[8], out1[8];
	unsigned int i, k, s;

	for(k = 0; k < 15u; k++) {
		pp[k][0] = 0;
		pp[k][1] = 0;
		for(i = 0; i < 8u; i++) {
			if(i <= k && (k - i) < 8u) {
				uint32_t t[2];

				mp_crypto_mask_and(rng, t, a[i], b[k - i]);
				pp[k][0] ^= t[0];
				pp[k][1] ^= t[1];
				mp_crypto_wipe(t, sizeof(t));
			}
		}
	}
	for(s = 0; s < 2u; s++) {
		if(s)
			mp_crypto_mask_scrub(rng);
		for(k = 14; k >= 8u; k--) {
			pp[k - 8u][s] ^= pp[k][s];
			pp[k - 5u][s] ^= pp[k][s];
			pp[k - 3u][s] ^= pp[k][s];
			pp[k - 2u][s] ^= pp[k][s];
		}
	}
	for(i = 0; i < 8u; i++) {
		out0[i] = pp[i][0];
		out1[i] = pp[i][1];
	}
	for(i = 0; i < 8u; i++) {
		dst[i][0] = out0[i];
		dst[i][1] = out1[i];
	}
	mp_crypto_wipe(pp, sizeof(pp));
	mp_crypto_wipe(out0, sizeof(out0));
	mp_crypto_wipe(out1, sizeof(out1));
}

static void _cam_inv_sca(mp_crypto_mask_rng_t *rng, uint32_t p[8][2]) {
	uint32_t x2[8][2], x4[8][2], x8[8][2], x16[8][2], x32[8][2], x64[8][2], x128[8][2], acc[8][2];
	unsigned int i;

	_cam_sq_sca(rng, x2, p);
	_cam_sq_sca(rng, x4, x2);
	_cam_sq_sca(rng, x8, x4);
	_cam_sq_sca(rng, x16, x8);
	_cam_sq_sca(rng, x32, x16);
	_cam_sq_sca(rng, x64, x32);
	_cam_sq_sca(rng, x128, x64);
	_cam_mul_sca(rng, acc, x128, x64);
	_cam_mul_sca(rng, acc, acc, x32);
	_cam_mul_sca(rng, acc, acc, x16);
	_cam_mul_sca(rng, acc, acc, x8);
	_cam_mul_sca(rng, acc, acc, x4);
	_cam_mul_sca(rng, acc, acc, x2);
	for(i = 0; i < 8u; i++) {
		p[i][0] = acc[i][0];
		p[i][1] = acc[i][1];
	}
	mp_crypto_wipe(x2, sizeof(x2));
	mp_crypto_wipe(x4, sizeof(x4));
	mp_crypto_wipe(x8, sizeof(x8));
	mp_crypto_wipe(x16, sizeof(x16));
	mp_crypto_wipe(x32, sizeof(x32));
	mp_crypto_wipe(x64, sizeof(x64));
	mp_crypto_wipe(x128, sizeof(x128));
	mp_crypto_wipe(acc, sizeof(acc));
}

static void _cam_xor_share0(uint32_t p[8][2], uint8_t c) {
	uint32_t a[8];
	unsigned int i;

	for(i = 0; i < 8u; i++)
		a[i] = p[i][0];
	_cam_xor_const(a, c);
	for(i = 0; i < 8u; i++)
		p[i][0] = a[i];
	mp_crypto_wipe(a, sizeof(a));
}

static void _cam_s1_sca(mp_crypto_mask_rng_t *rng, uint32_t p[8][2]) {
	_cam_xor_share0(p, 0xC5u);
	_cam_apply_sca(rng, p, _cam_f_m);
	_cam_apply_sca(rng, p, _cam_to_m);
	_cam_inv_sca(rng, p);
	_cam_apply_sca(rng, p, _cam_from_m);
	_cam_apply_sca(rng, p, _cam_h_m);
	_cam_xor_share0(p, 0x6Eu);
}

static void _cam_sbox_p_sca(mp_crypto_mask_rng_t *rng, uint32_t p[8][2]) {
	_cam_rot_lanes_sca(rng, p, 0x48u, 1u);
	_cam_s1_sca(rng, p);
	_cam_rot_lanes_sca(rng, p, 0x12u, 1u);
	_cam_rot_lanes_sca(rng, p, 0x24u, 0u);
	_cam_p_sca(rng, p);
}

static void _cam_f_sca(mp_crypto_mask_rng_t *rng, const uint64_t x[2], const uint64_t ke[2], uint64_t out[2]) {
	uint32_t q[8][2];
	uint32_t a[8], b[8];
	uint64_t x0 = x[0] ^ ke[0];
	uint64_t x1 = x[1] ^ ke[1];
	unsigned int i;

	_cam_load(a, x0);
	mp_crypto_mask_scrub(rng);
	_cam_load(b, x1);
	for(i = 0; i < 8u; i++) {
		q[i][0] = a[i];
		q[i][1] = b[i];
	}
	_cam_sbox_p_sca(rng, q);
	for(i = 0; i < 8u; i++) {
		a[i] = q[i][0];
		b[i] = q[i][1];
	}
	out[0] = _cam_store(a);
	mp_crypto_mask_scrub(rng);
	out[1] = _cam_store(b);
	MP_CRYPTO_MASK_PROBE((uint32_t)out[0]);
	mp_crypto_wipe(q, sizeof(q));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(&x0, sizeof(x0));
	mp_crypto_wipe(&x1, sizeof(x1));
}

static void _cam_rot1(mp_crypto_mask_rng_t *rng, uint32_t t[2]) {
	t[0] = (t[0] << 1) | (t[0] >> 31);
	mp_crypto_mask_scrub(rng);
	t[1] = (t[1] << 1) | (t[1] >> 31);
}

static void _cam_fl_sca(mp_crypto_mask_rng_t *rng, const uint64_t x[2], const uint64_t ke[2], uint64_t y[2]) {
	uint32_t x1[2], x2[2], k1[2], k2[2], t[2];

	x1[0] = (uint32_t)(x[0] >> 32);
	x1[1] = (uint32_t)(x[1] >> 32);
	x2[0] = (uint32_t)x[0];
	x2[1] = (uint32_t)x[1];
	k1[0] = (uint32_t)(ke[0] >> 32);
	k1[1] = (uint32_t)(ke[1] >> 32);
	k2[0] = (uint32_t)ke[0];
	k2[1] = (uint32_t)ke[1];
	mp_crypto_mask_and(rng, t, x1, k1);
	_cam_rot1(rng, t);
	x2[0] ^= t[0];
	x2[1] ^= t[1];
	mp_crypto_mask_or(rng, t, x2, k2);
	x1[0] ^= t[0];
	x1[1] ^= t[1];
	y[0] = ((uint64_t)x1[0] << 32) | x2[0];
	y[1] = ((uint64_t)x1[1] << 32) | x2[1];
	MP_CRYPTO_MASK_PROBE(x1[0]);
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(x2, sizeof(x2));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(k2, sizeof(k2));
	mp_crypto_wipe(t, sizeof(t));
}

static void _cam_flinv_sca(mp_crypto_mask_rng_t *rng, const uint64_t x[2], const uint64_t ke[2], uint64_t y[2]) {
	uint32_t x1[2], x2[2], k1[2], k2[2], t[2];

	x1[0] = (uint32_t)(x[0] >> 32);
	x1[1] = (uint32_t)(x[1] >> 32);
	x2[0] = (uint32_t)x[0];
	x2[1] = (uint32_t)x[1];
	k1[0] = (uint32_t)(ke[0] >> 32);
	k1[1] = (uint32_t)(ke[1] >> 32);
	k2[0] = (uint32_t)ke[0];
	k2[1] = (uint32_t)ke[1];
	mp_crypto_mask_or(rng, t, x2, k2);
	x1[0] ^= t[0];
	x1[1] ^= t[1];
	mp_crypto_mask_and(rng, t, x1, k1);
	_cam_rot1(rng, t);
	x2[0] ^= t[0];
	x2[1] ^= t[1];
	y[0] = ((uint64_t)x1[0] << 32) | x2[0];
	y[1] = ((uint64_t)x1[1] << 32) | x2[1];
	MP_CRYPTO_MASK_PROBE(x1[0]);
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(x2, sizeof(x2));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(k2, sizeof(k2));
	mp_crypto_wipe(t, sizeof(t));
}

static void _cam_pick_sca(mp_crypto_mask_rng_t *rng, const mp_crypto_camellia_t *ctx, unsigned int reg, unsigned int rot, unsigned int hi, uint64_t out[2]) {
	uint64_t h[2], l[2];

	h[0] = h[1] = l[0] = l[1] = 0;
	switch(reg) {
	case 0:
		h[0] = ctx->kl[0][0];
		h[1] = ctx->kl[0][1];
		l[0] = ctx->kl[1][0];
		l[1] = ctx->kl[1][1];
		break;
	case 1:
		h[0] = ctx->kr[0][0];
		h[1] = ctx->kr[0][1];
		l[0] = ctx->kr[1][0];
		l[1] = ctx->kr[1][1];
		break;
	case 2:
		h[0] = ctx->ka[0][0];
		h[1] = ctx->ka[0][1];
		l[0] = ctx->ka[1][0];
		l[1] = ctx->ka[1][1];
		break;
	default:
		h[0] = ctx->kb[0][0];
		h[1] = ctx->kb[0][1];
		l[0] = ctx->kb[1][0];
		l[1] = ctx->kb[1][1];
		break;
	}
	_cam_rot128(&h[0], &l[0], rot);
	mp_crypto_mask_scrub(rng);
	_cam_rot128(&h[1], &l[1], rot);
	out[0] = hi ? h[0] : l[0];
	out[1] = hi ? h[1] : l[1];
	_cam_refresh64(rng, out);
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(l, sizeof(l));
}

static void _cam_tab_sca(mp_crypto_mask_rng_t *rng, const mp_crypto_camellia_t *ctx, const uint8_t *tab, unsigned int index, uint64_t out[2]) {
	const uint8_t *e = tab + 3u * index;

	_cam_pick_sca(rng, ctx, e[0], e[1], e[2], out);
}

static void _cam_f_xor(mp_crypto_mask_rng_t *rng, uint64_t d_in[2], uint64_t d_acc[2], uint64_t sigma) {
	uint64_t sig[2], tmp[2];

	sig[0] = sigma;
	sig[1] = 0;
	_cam_f_sca(rng, d_in, sig, tmp);
	_cam_refresh64(rng, tmp);
	d_acc[0] ^= tmp[0];
	d_acc[1] ^= tmp[1];
	mp_crypto_wipe(sig, sizeof(sig));
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void _cam_expand_sca(mp_crypto_camellia_t *ctx, const uint8_t *key, unsigned int keylen, mp_crypto_mask_rng_t *rng) {
	uint64_t d1[2], d2[2];

	_cam_set64(rng, ctx->kl[0], _cam_load64(key));
	_cam_set64(rng, ctx->kl[1], _cam_load64(key + 8));
	ctx->kr[0][0] = ctx->kr[0][1] = 0;
	ctx->kr[1][0] = ctx->kr[1][1] = 0;
	ctx->kb[0][0] = ctx->kb[0][1] = 0;
	ctx->kb[1][0] = ctx->kb[1][1] = 0;
	ctx->ka[0][0] = ctx->ka[0][1] = 0;
	ctx->ka[1][0] = ctx->ka[1][1] = 0;
	if(keylen == 24u) {
		uint64_t t[2];

		_cam_set64(rng, t, _cam_load64(key + 16));
		ctx->kr[0][0] = t[0];
		ctx->kr[0][1] = t[1];
		ctx->kr[1][0] = ~t[0];
		ctx->kr[1][1] = t[1];
		_cam_refresh64(rng, ctx->kr[0]);
		_cam_refresh64(rng, ctx->kr[1]);
		mp_crypto_wipe(t, sizeof(t));
	}
	else if(keylen == 32u) {
		_cam_set64(rng, ctx->kr[0], _cam_load64(key + 16));
		_cam_set64(rng, ctx->kr[1], _cam_load64(key + 24));
	}
	d1[0] = ctx->kl[0][0] ^ ctx->kr[0][0];
	d1[1] = ctx->kl[0][1] ^ ctx->kr[0][1];
	d2[0] = ctx->kl[1][0] ^ ctx->kr[1][0];
	d2[1] = ctx->kl[1][1] ^ ctx->kr[1][1];
	_cam_f_xor(rng, d1, d2, _cam_sigma[0]);
	_cam_f_xor(rng, d2, d1, _cam_sigma[1]);
	d1[0] ^= ctx->kl[0][0];
	d1[1] ^= ctx->kl[0][1];
	d2[0] ^= ctx->kl[1][0];
	d2[1] ^= ctx->kl[1][1];
	_cam_f_xor(rng, d1, d2, _cam_sigma[2]);
	_cam_f_xor(rng, d2, d1, _cam_sigma[3]);
	ctx->ka[0][0] = d1[0];
	ctx->ka[0][1] = d1[1];
	ctx->ka[1][0] = d2[0];
	ctx->ka[1][1] = d2[1];
	_cam_refresh64(rng, ctx->ka[0]);
	_cam_refresh64(rng, ctx->ka[1]);
	if(keylen != 16u) {
		d1[0] = ctx->ka[0][0] ^ ctx->kr[0][0];
		d1[1] = ctx->ka[0][1] ^ ctx->kr[0][1];
		d2[0] = ctx->ka[1][0] ^ ctx->kr[1][0];
		d2[1] = ctx->ka[1][1] ^ ctx->kr[1][1];
		_cam_f_xor(rng, d1, d2, _cam_sigma[4]);
		_cam_f_xor(rng, d2, d1, _cam_sigma[5]);
		ctx->kb[0][0] = d1[0];
		ctx->kb[0][1] = d1[1];
		ctx->kb[1][0] = d2[0];
		ctx->kb[1][1] = d2[1];
		_cam_refresh64(rng, ctx->kb[0]);
		_cam_refresh64(rng, ctx->kb[1]);
	}
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(d2, sizeof(d2));
}

static void _cam_refresh_regs(mp_crypto_mask_rng_t *rng, mp_crypto_camellia_t *ctx) {
	_cam_refresh64(rng, ctx->kl[0]);
	_cam_refresh64(rng, ctx->kl[1]);
	_cam_refresh64(rng, ctx->ka[0]);
	_cam_refresh64(rng, ctx->ka[1]);
	if(ctx->rounds != 18u) {
		_cam_refresh64(rng, ctx->kr[0]);
		_cam_refresh64(rng, ctx->kr[1]);
		_cam_refresh64(rng, ctx->kb[0]);
		_cam_refresh64(rng, ctx->kb[1]);
	}
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->kl[0][0]);
}

static void _cam_xor64(uint64_t d[2], const uint64_t s[2]) {
	d[0] ^= s[0];
	d[1] ^= s[1];
}

static void _cam_block_sca(mp_crypto_camellia_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1, int inv) {
	const uint8_t *kw = ctx->rounds == 18u ? _cam_kw128 : _cam_kw256;
	const uint8_t *ke = ctx->rounds == 18u ? _cam_ke128 : _cam_ke256;
	const uint8_t *kk = ctx->rounds == 18u ? _cam_k128 : _cam_k256;
	unsigned int rounds = ctx->rounds;
	unsigned int groups = rounds == 18u ? 3u : 4u;
	unsigned int nke = (groups - 1u) * 2u;
	unsigned int g, step, r;
	unsigned int pre = inv ? 2u : 0u;
	unsigned int post = inv ? 0u : 2u;
	uint64_t d1[2], d2[2], sk[2], tmp[2];

	_cam_refresh_regs(rng, ctx);
	d1[0] = _cam_load64(in0);
	d2[0] = _cam_load64(in0 + 8);
	if(in1) {
		d1[1] = _cam_load64(in1);
		d2[1] = _cam_load64(in1 + 8);
	}
	else {
		d1[1] = 0;
		d2[1] = 0;
	}
	_cam_refresh64(rng, d1);
	_cam_refresh64(rng, d2);
	_cam_tab_sca(rng, ctx, kw, pre, sk);
	_cam_xor64(d1, sk);
	mp_crypto_wipe(sk, sizeof(sk));
	_cam_tab_sca(rng, ctx, kw, pre + 1u, sk);
	_cam_xor64(d2, sk);
	mp_crypto_wipe(sk, sizeof(sk));
	r = 0;
	for(g = 0; g < groups; g++) {
		for(step = 0; step < 3u; step++) {
			unsigned int i0 = inv ? rounds - 1u - r : r;
			unsigned int i1;

			r++;
			i1 = inv ? rounds - 1u - r : r;
			r++;
			_cam_tab_sca(rng, ctx, kk, i0, sk);
			_cam_f_sca(rng, d1, sk, tmp);
			_cam_refresh64(rng, tmp);
			_cam_xor64(d2, tmp);
			mp_crypto_wipe(sk, sizeof(sk));
			mp_crypto_wipe(tmp, sizeof(tmp));
			_cam_tab_sca(rng, ctx, kk, i1, sk);
			_cam_f_sca(rng, d2, sk, tmp);
			_cam_refresh64(rng, tmp);
			_cam_xor64(d1, tmp);
			mp_crypto_wipe(sk, sizeof(sk));
			mp_crypto_wipe(tmp, sizeof(tmp));
		}
		if(g + 1u < groups) {
			unsigned int fl = inv ? nke - 1u - 2u * g : 2u * g;
			unsigned int fi = inv ? fl - 1u : fl + 1u;

			_cam_tab_sca(rng, ctx, ke, fl, sk);
			_cam_fl_sca(rng, d1, sk, tmp);
			_cam_refresh64(rng, tmp);
			d1[0] = tmp[0];
			d1[1] = tmp[1];
			mp_crypto_wipe(sk, sizeof(sk));
			mp_crypto_wipe(tmp, sizeof(tmp));
			_cam_tab_sca(rng, ctx, ke, fi, sk);
			_cam_flinv_sca(rng, d2, sk, tmp);
			_cam_refresh64(rng, tmp);
			d2[0] = tmp[0];
			d2[1] = tmp[1];
			mp_crypto_wipe(sk, sizeof(sk));
			mp_crypto_wipe(tmp, sizeof(tmp));
		}
	}
	_cam_tab_sca(rng, ctx, kw, post, sk);
	_cam_xor64(d2, sk);
	mp_crypto_wipe(sk, sizeof(sk));
	_cam_tab_sca(rng, ctx, kw, post + 1u, sk);
	_cam_xor64(d1, sk);
	mp_crypto_wipe(sk, sizeof(sk));
	_cam_store64(out0, d2[0]);
	_cam_store64(out0 + 8, d1[0]);
	mp_crypto_mask_scrub(rng);
	_cam_store64(out1, d2[1]);
	_cam_store64(out1 + 8, d1[1]);
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(d2, sizeof(d2));
}

unsigned int mp_crypto_camellia_block_shares(mp_crypto_camellia_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!_cam_started(ctx) || !rng || !in0 || !out0 || !out1)
		return(0);
	_cam_block_sca(ctx, rng, in0, in1, out0, out1, 0);
	return(16);
}

unsigned int mp_crypto_camellia_block_inv_shares(mp_crypto_camellia_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!_cam_started(ctx) || !rng || !in0 || !out0 || !out1)
		return(0);
	_cam_block_sca(ctx, rng, in0, in1, out0, out1, 1);
	return(16);
}
