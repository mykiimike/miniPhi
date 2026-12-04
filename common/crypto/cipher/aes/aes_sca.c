/* Included from aes.c when MP_CRYPTO_SCA is set. The linear steps are the
 * unmasked ones, run on each share. SubBytes is the same Boyar-Peralta
 * circuit; each of its 32 ANDs is mp_crypto_mask_and. */

static void _aes_lin(void (*op)(uint32_t *), uint32_t q[8][2]) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8; i++) {
		a[i] = q[i][0];
		b[i] = q[i][1];
	}
	op(a);
	op(b);
	for(i = 0; i < 8; i++) {
		q[i][0] = a[i];
		q[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _sx(uint32_t d[2], const uint32_t a[2], const uint32_t b[2]) {
	d[0] = a[0] ^ b[0];
	d[1] = a[1] ^ b[1];
}

/* d = a ^ NOT b. NOT flips one share: ~(x0 ^ x1) = ~x0 ^ x1. */
static void _sn(uint32_t d[2], const uint32_t a[2], const uint32_t b[2]) {
	d[0] = a[0] ^ ~b[0];
	d[1] = a[1] ^ b[1];
}

static void _sa(mp_crypto_mask_rng_t *rng, uint32_t d[2], const uint32_t a[2], const uint32_t b[2]) {
	mp_crypto_mask_and(rng, d, a, b);
}

__attribute__((noinline))
static void _aes_sbox_sca(mp_crypto_mask_rng_t *rng, uint32_t q[8][2]) {
	uint32_t v[30][2];
	unsigned int i;

	for(i = 0; i < 8; i++) {
		v[i][0] = q[7 - i][0];
		v[i][1] = q[7 - i][1];
	}
	_sx(v[8], v[3], v[5]);
	_sx(v[9], v[0], v[6]);
	_sx(v[10], v[0], v[3]);
	_sx(v[11], v[0], v[5]);
	_sx(v[12], v[1], v[2]);
	_sx(v[2], v[12], v[7]);
	_sx(v[13], v[2], v[3]);
	_sx(v[3], v[9], v[8]);
	_sx(v[14], v[2], v[0]);
	_sx(v[15], v[2], v[6]);
	_sx(v[6], v[15], v[11]);
	_sx(v[16], v[4], v[3]);
	_sx(v[4], v[16], v[5]);
	_sx(v[5], v[16], v[1]);
	_sx(v[1], v[4], v[7]);
	_sx(v[16], v[4], v[12]);
	_sx(v[17], v[5], v[10]);
	_sx(v[18], v[7], v[17]);
	_sx(v[19], v[16], v[17]);
	_sx(v[20], v[16], v[11]);
	_sx(v[21], v[12], v[17]);
	_sx(v[12], v[9], v[21]);
	_sx(v[22], v[0], v[21]);
	_sa(rng, v[0], v[3], v[4]);
	_sa(rng, v[23], v[6], v[1]);
	_sx(v[24], v[23], v[0]);
	_sa(rng, v[23], v[13], v[7]);
	_sx(v[25], v[23], v[0]);
	_sa(rng, v[0], v[9], v[21]);
	_sa(rng, v[23], v[15], v[2]);
	_sx(v[26], v[23], v[0]);
	_sa(rng, v[23], v[14], v[18]);
	_sx(v[27], v[23], v[0]);
	_sa(rng, v[0], v[10], v[17]);
	_sa(rng, v[23], v[8], v[19]);
	_sx(v[28], v[23], v[0]);
	_sa(rng, v[23], v[11], v[16]);
	_sx(v[29], v[23], v[0]);
	_sx(v[0], v[24], v[5]);
	_sx(v[5], v[25], v[20]);
	_sx(v[20], v[26], v[12]);
	_sx(v[12], v[27], v[22]);
	_sx(v[22], v[0], v[28]);
	_sx(v[0], v[5], v[29]);
	_sx(v[5], v[20], v[28]);
	_sx(v[20], v[12], v[29]);
	_sx(v[12], v[22], v[0]);
	_sa(rng, v[23], v[22], v[5]);
	_sx(v[22], v[20], v[23]);
	_sa(rng, v[24], v[12], v[22]);
	_sx(v[25], v[24], v[0]);
	_sx(v[24], v[5], v[20]);
	_sx(v[26], v[0], v[23]);
	_sa(rng, v[0], v[26], v[24]);
	_sx(v[23], v[0], v[20]);
	_sx(v[0], v[5], v[23]);
	_sx(v[5], v[22], v[23]);
	_sa(rng, v[24], v[20], v[5]);
	_sx(v[5], v[24], v[0]);
	_sx(v[0], v[22], v[24]);
	_sa(rng, v[20], v[25], v[0]);
	_sx(v[0], v[12], v[20]);
	_sx(v[12], v[0], v[5]);
	_sx(v[20], v[25], v[23]);
	_sx(v[22], v[25], v[0]);
	_sx(v[24], v[23], v[5]);
	_sx(v[26], v[20], v[12]);
	_sa(rng, v[27], v[24], v[4]);
	_sa(rng, v[4], v[5], v[1]);
	_sa(rng, v[1], v[23], v[7]);
	_sa(rng, v[7], v[22], v[21]);
	_sa(rng, v[21], v[0], v[2]);
	_sa(rng, v[2], v[25], v[18]);
	_sa(rng, v[18], v[20], v[17]);
	_sa(rng, v[17], v[26], v[19]);
	_sa(rng, v[19], v[12], v[16]);
	_sa(rng, v[16], v[24], v[3]);
	_sa(rng, v[3], v[5], v[6]);
	_sa(rng, v[5], v[23], v[13]);
	_sa(rng, v[6], v[22], v[9]);
	_sa(rng, v[9], v[0], v[15]);
	_sa(rng, v[0], v[25], v[14]);
	_sa(rng, v[13], v[20], v[10]);
	_sa(rng, v[10], v[26], v[8]);
	_sa(rng, v[8], v[12], v[11]);
	_sx(v[11], v[13], v[10]);
	_sx(v[12], v[3], v[5]);
	_sx(v[5], v[2], v[9]);
	_sx(v[9], v[16], v[3]);
	_sx(v[3], v[1], v[6]);
	_sx(v[13], v[1], v[2]);
	_sx(v[1], v[17], v[19]);
	_sx(v[2], v[27], v[7]);
	_sx(v[14], v[18], v[17]);
	_sx(v[15], v[10], v[8]);
	_sx(v[8], v[6], v[5]);
	_sx(v[6], v[3], v[2]);
	_sx(v[3], v[21], v[11]);
	_sx(v[10], v[7], v[14]);
	_sx(v[7], v[11], v[6]);
	_sx(v[11], v[0], v[6]);
	_sx(v[0], v[1], v[3]);
	_sx(v[1], v[9], v[3]);
	_sx(v[3], v[21], v[10]);
	_sx(v[6], v[11], v[0]);
	_sx(v[9], v[4], v[1]);
	_sx(v[4], v[10], v[1]);
	_sn(v[1], v[8], v[0]);
	_sn(v[0], v[5], v[7]);
	_sx(v[5], v[3], v[6]);
	_sx(v[7], v[2], v[9]);
	_sx(v[2], v[13], v[9]);
	_sx(v[8], v[12], v[6]);
	_sn(v[6], v[3], v[7]);
	_sn(v[3], v[15], v[5]);
	q[7][0] = v[4][0];
	q[7][1] = v[4][1];
	q[6][0] = v[6][0];
	q[6][1] = v[6][1];
	q[5][0] = v[3][0];
	q[5][1] = v[3][1];
	q[4][0] = v[7][0];
	q[4][1] = v[7][1];
	q[3][0] = v[2][0];
	q[3][1] = v[2][1];
	q[2][0] = v[8][0];
	q[2][1] = v[8][1];
	q[1][0] = v[1][0];
	q[1][1] = v[1][1];
	q[0][0] = v[0][0];
	q[0][1] = v[0][1];
	MP_CRYPTO_MASK_PROBE(q[0][0]);
	mp_crypto_wipe(v, sizeof(v));
}

/* Same map as _aes_inv_affine. The ~0 constants hit share 0 only. */
static void _aes_inv_affine_sca(uint32_t q[8][2]) {
	uint32_t a[8][2];
	unsigned int i, s;

	for(i = 0; i < 8; i++) {
		a[i][0] = q[i][0];
		a[i][1] = q[i][1];
	}
	for(s = 0; s < 2; s++) {
		q[7][s] = a[1][s] ^ a[4][s] ^ a[6][s];
		q[6][s] = a[0][s] ^ a[3][s] ^ a[5][s];
		q[5][s] = a[7][s] ^ a[2][s] ^ a[4][s];
		q[4][s] = a[6][s] ^ a[1][s] ^ a[3][s];
		q[3][s] = a[5][s] ^ a[0][s] ^ a[2][s];
		q[2][s] = a[4][s] ^ a[7][s] ^ a[1][s];
		q[1][s] = a[3][s] ^ a[6][s] ^ a[0][s];
		q[0][s] = a[2][s] ^ a[5][s] ^ a[7][s];
	}
	q[2][0] ^= ~0u;
	q[0][0] ^= ~0u;
	mp_crypto_wipe(a, sizeof(a));
}

static void _aes_inv_sbox_sca(mp_crypto_mask_rng_t *rng, uint32_t q[8][2]) {
	_aes_inv_affine_sca(q);
	_aes_sbox_sca(rng, q);
	_aes_inv_affine_sca(q);
}

static uint32_t _aes_bswap(uint32_t w) {
	return((w >> 24) | ((w >> 8) & 0x0000FF00u) | ((w << 8) & 0x00FF0000u) | (w << 24));
}

static void _aes_subword_sca(mp_crypto_mask_rng_t *rng, uint32_t w[2]) {
	uint32_t q0[8], q1[8], qs[8][2];
	unsigned int i;

	for(i = 0; i < 8; i++)
		q0[i] = q1[i] = 0;
	q0[0] = _aes_bswap(w[0]);
	q1[0] = _aes_bswap(w[1]);
	_aes_ortho(q0);
	_aes_ortho(q1);
	for(i = 0; i < 8; i++) {
		qs[i][0] = q0[i];
		qs[i][1] = q1[i];
	}
	_aes_sbox_sca(rng, qs);
	for(i = 0; i < 8; i++) {
		q0[i] = qs[i][0];
		q1[i] = qs[i][1];
	}
	_aes_ortho(q0);
	_aes_ortho(q1);
	w[0] = _aes_bswap(q0[0]);
	w[1] = _aes_bswap(q1[0]);
	mp_crypto_wipe(q0, sizeof(q0));
	mp_crypto_wipe(q1, sizeof(q1));
	mp_crypto_wipe(qs, sizeof(qs));
}

static void _aes_rotword_sca(uint32_t w[2]) {
	unsigned int s;

	for(s = 0; s < 2; s++)
		w[s] = (w[s] << 8) | (w[s] >> 24);
}

static uint32_t _aes_be(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void _aes_expand_sca(mp_crypto_aes_t *ctx, const uint8_t *key, mp_crypto_mask_rng_t *rng) {
	unsigned int nk, nr, total, i, since, rc;
	uint32_t (*w)[2] = ctx->roundKeys;
	uint32_t tmp[2];

	nk = ctx->keylen >> 2;
	nr = _aes_rounds(ctx->keylen);
	ctx->rounds = nr;
	total = (nr + 1u) << 2;
	for(i = 0; i < nk; i++) {
		w[i][0] = _aes_be(key + 4u * i);
		w[i][1] = 0;
		mp_crypto_mask_refresh(rng, w[i]);
	}
	since = 0;
	rc = 0;
	for(i = nk; i < total; i++) {
		tmp[0] = w[i - 1u][0];
		tmp[1] = w[i - 1u][1];
		if(since == 0) {
			_aes_rotword_sca(tmp);
			_aes_subword_sca(rng, tmp);
			tmp[0] ^= _aes_rcon(rc) << 24;
			rc++;
		}
		else if(nk == 8 && since == 4)
			_aes_subword_sca(rng, tmp);
		w[i][0] = w[i - nk][0] ^ tmp[0];
		w[i][1] = w[i - nk][1] ^ tmp[1];
		since++;
		if(since == nk)
			since = 0;
	}
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void _aes_refresh_rk(mp_crypto_aes_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int n = (ctx->rounds + 1u) << 2;
	unsigned int i;

	for(i = 0; i < n; i++)
		mp_crypto_mask_refresh(rng, ctx->roundKeys[i]);
	MP_CRYPTO_MASK_PROBE(ctx->roundKeys[0][0]);
}

static void _aes_load_sca(mp_crypto_mask_rng_t *rng, uint32_t q[8][2], const uint8_t *in0, const uint8_t *in1) {
	uint32_t a[8], b[8];
	uint8_t z[16];
	unsigned int i;

	_aes_load(a, in0);
	if(in1)
		_aes_load(b, in1);
	else {
		for(i = 0; i < 16; i++)
			z[i] = 0;
		_aes_load(b, z);
		mp_crypto_wipe(z, sizeof(z));
	}
	for(i = 0; i < 8; i++) {
		q[i][0] = a[i];
		q[i][1] = b[i];
		mp_crypto_mask_refresh(rng, q[i]);
	}
	MP_CRYPTO_MASK_PROBE(q[0][0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _aes_store_sca(uint8_t *out0, uint8_t *out1, uint32_t q[8][2]) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8; i++) {
		a[i] = q[i][0];
		b[i] = q[i][1];
	}
	_aes_store(out0, a);
	_aes_store(out1, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _aes_add_sca(uint32_t q[8][2], const uint32_t rk[][2]) {
	uint32_t k0[4], k1[4], a[8], b[8];
	unsigned int c;

	for(c = 0; c < 4; c++) {
		k0[c] = rk[c][0];
		k1[c] = rk[c][1];
	}
	for(c = 0; c < 8; c++) {
		a[c] = q[c][0];
		b[c] = q[c][1];
	}
	_aes_add(a, k0);
	_aes_add(b, k1);
	for(c = 0; c < 8; c++) {
		q[c][0] = a[c];
		q[c][1] = b[c];
	}
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static unsigned int _aes_run_sca(mp_crypto_aes_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1, int inv) {
	uint32_t q[8][2];
	unsigned int r;

	if(!ctx || !ctx->rounds || !rng || !in0 || !out0 || !out1)
		return(0);
	_aes_refresh_rk(ctx, rng);
	_aes_load_sca(rng, q, in0, in1);
	if(!inv) {
		_aes_add_sca(q, &ctx->roundKeys[0]);
		for(r = 1; r < ctx->rounds; r++) {
			_aes_sbox_sca(rng, q);
			_aes_lin(_aes_shift, q);
			_aes_lin(_aes_mix, q);
			_aes_add_sca(q, &ctx->roundKeys[4u * r]);
			MP_CRYPTO_MASK_PROBE(q[0][0]);
		}
		_aes_sbox_sca(rng, q);
		_aes_lin(_aes_shift, q);
		_aes_add_sca(q, &ctx->roundKeys[4u * ctx->rounds]);
	}
	else {
		r = ctx->rounds;
		_aes_add_sca(q, &ctx->roundKeys[4u * r]);
		while(r > 1u) {
			r--;
			_aes_lin(_aes_inv_shift, q);
			_aes_inv_sbox_sca(rng, q);
			_aes_add_sca(q, &ctx->roundKeys[4u * r]);
			_aes_lin(_aes_inv_mix, q);
			MP_CRYPTO_MASK_PROBE(q[0][0]);
		}
		_aes_lin(_aes_inv_shift, q);
		_aes_inv_sbox_sca(rng, q);
		_aes_add_sca(q, &ctx->roundKeys[0]);
	}
	MP_CRYPTO_MASK_PROBE(q[0][0]);
	_aes_store_sca(out0, out1, q);
	mp_crypto_wipe(q, sizeof(q));
	return(16);
}

unsigned int mp_crypto_aes_block_shares(mp_crypto_aes_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	return(_aes_run_sca(ctx, rng, in0, in1, out0, out1, 0));
}

unsigned int mp_crypto_aes_block_inv_shares(mp_crypto_aes_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	return(_aes_run_sca(ctx, rng, in0, in1, out0, out1, 1));
}

static unsigned int _aes_pub(mp_crypto_aes_t *ctx, const void *in, unsigned int inlen, uint8_t *out, int inv) {
	uint8_t raw[16], o0[16], o1[16];
	mp_crypto_mask_rng_t rng;
	unsigned int n, i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	(void)inlen;
	for(i = 0; i < 16u; i++)
		raw[i] = ((const uint8_t *)in)[i];
	n = inv ? mp_crypto_aes_block_inv_shares(ctx, &rng, raw, NULL, o0, o1)
		: mp_crypto_aes_block_shares(ctx, &rng, raw, NULL, o0, o1);
	if(n == 16u) {
		MP_CRYPTO_MASK_PROBE((uint32_t)o0[0] | ((uint32_t)o0[1] << 8) | ((uint32_t)o0[2] << 16) | ((uint32_t)o0[3] << 24));
		for(i = 0; i < 16u; i++)
			out[i] = (uint8_t)(o0[i] ^ o1[i]);
	}
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_mask_stop(&rng);
	return(n);
}
