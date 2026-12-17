/* Included from aria.c when MP_CRYPTO_SCA is set. The linear steps are the
 * unmasked ones, run on each share. The S-box is the same Boyar-Peralta
 * circuit; each of its 32 ANDs is mp_crypto_mask_and. The affine constant
 * is xored into share 0 only. */

static void _aria_sx(uint32_t d[2], const uint32_t a[2], const uint32_t b[2]) {
	d[0] = a[0] ^ b[0];
	d[1] = a[1] ^ b[1];
}

/* d = a ^ NOT b. NOT flips one share: ~(x0 ^ x1) = ~x0 ^ x1. */
static void _aria_sn(uint32_t d[2], const uint32_t a[2], const uint32_t b[2]) {
	d[0] = a[0] ^ ~b[0];
	d[1] = a[1] ^ b[1];
}

static void _aria_sa(mp_crypto_mask_rng_t *rng, uint32_t d[2], const uint32_t a[2], const uint32_t b[2]) {
	mp_crypto_mask_and(rng, d, a, b);
}

__attribute__((noinline))
static void _aria_sbox_sca(mp_crypto_mask_rng_t *rng, uint32_t q[8][2]) {
	uint32_t v[30][2];
	unsigned int i;

	for(i = 0; i < 8; i++) {
		v[i][0] = q[7 - i][0];
		v[i][1] = q[7 - i][1];
	}
	_aria_sx(v[8], v[3], v[5]);
	_aria_sx(v[9], v[0], v[6]);
	_aria_sx(v[10], v[0], v[3]);
	_aria_sx(v[11], v[0], v[5]);
	_aria_sx(v[12], v[1], v[2]);
	_aria_sx(v[2], v[12], v[7]);
	_aria_sx(v[13], v[2], v[3]);
	_aria_sx(v[3], v[9], v[8]);
	_aria_sx(v[14], v[2], v[0]);
	_aria_sx(v[15], v[2], v[6]);
	_aria_sx(v[6], v[15], v[11]);
	_aria_sx(v[16], v[4], v[3]);
	_aria_sx(v[4], v[16], v[5]);
	_aria_sx(v[5], v[16], v[1]);
	_aria_sx(v[1], v[4], v[7]);
	_aria_sx(v[16], v[4], v[12]);
	_aria_sx(v[17], v[5], v[10]);
	_aria_sx(v[18], v[7], v[17]);
	_aria_sx(v[19], v[16], v[17]);
	_aria_sx(v[20], v[16], v[11]);
	_aria_sx(v[21], v[12], v[17]);
	_aria_sx(v[12], v[9], v[21]);
	_aria_sx(v[22], v[0], v[21]);
	_aria_sa(rng, v[0], v[3], v[4]);
	_aria_sa(rng, v[23], v[6], v[1]);
	_aria_sx(v[24], v[23], v[0]);
	_aria_sa(rng, v[23], v[13], v[7]);
	_aria_sx(v[25], v[23], v[0]);
	_aria_sa(rng, v[0], v[9], v[21]);
	_aria_sa(rng, v[23], v[15], v[2]);
	_aria_sx(v[26], v[23], v[0]);
	_aria_sa(rng, v[23], v[14], v[18]);
	_aria_sx(v[27], v[23], v[0]);
	_aria_sa(rng, v[0], v[10], v[17]);
	_aria_sa(rng, v[23], v[8], v[19]);
	_aria_sx(v[28], v[23], v[0]);
	_aria_sa(rng, v[23], v[11], v[16]);
	_aria_sx(v[29], v[23], v[0]);
	_aria_sx(v[0], v[24], v[5]);
	_aria_sx(v[5], v[25], v[20]);
	_aria_sx(v[20], v[26], v[12]);
	_aria_sx(v[12], v[27], v[22]);
	_aria_sx(v[22], v[0], v[28]);
	_aria_sx(v[0], v[5], v[29]);
	_aria_sx(v[5], v[20], v[28]);
	_aria_sx(v[20], v[12], v[29]);
	_aria_sx(v[12], v[22], v[0]);
	_aria_sa(rng, v[23], v[22], v[5]);
	_aria_sx(v[22], v[20], v[23]);
	_aria_sa(rng, v[24], v[12], v[22]);
	_aria_sx(v[25], v[24], v[0]);
	_aria_sx(v[24], v[5], v[20]);
	_aria_sx(v[26], v[0], v[23]);
	_aria_sa(rng, v[0], v[26], v[24]);
	_aria_sx(v[23], v[0], v[20]);
	_aria_sx(v[0], v[5], v[23]);
	_aria_sx(v[5], v[22], v[23]);
	_aria_sa(rng, v[24], v[20], v[5]);
	_aria_sx(v[5], v[24], v[0]);
	_aria_sx(v[0], v[22], v[24]);
	_aria_sa(rng, v[20], v[25], v[0]);
	_aria_sx(v[0], v[12], v[20]);
	_aria_sx(v[12], v[0], v[5]);
	_aria_sx(v[20], v[25], v[23]);
	_aria_sx(v[22], v[25], v[0]);
	_aria_sx(v[24], v[23], v[5]);
	_aria_sx(v[26], v[20], v[12]);
	_aria_sa(rng, v[27], v[24], v[4]);
	_aria_sa(rng, v[4], v[5], v[1]);
	_aria_sa(rng, v[1], v[23], v[7]);
	_aria_sa(rng, v[7], v[22], v[21]);
	_aria_sa(rng, v[21], v[0], v[2]);
	_aria_sa(rng, v[2], v[25], v[18]);
	_aria_sa(rng, v[18], v[20], v[17]);
	_aria_sa(rng, v[17], v[26], v[19]);
	_aria_sa(rng, v[19], v[12], v[16]);
	_aria_sa(rng, v[16], v[24], v[3]);
	_aria_sa(rng, v[3], v[5], v[6]);
	_aria_sa(rng, v[5], v[23], v[13]);
	_aria_sa(rng, v[6], v[22], v[9]);
	_aria_sa(rng, v[9], v[0], v[15]);
	_aria_sa(rng, v[0], v[25], v[14]);
	_aria_sa(rng, v[13], v[20], v[10]);
	_aria_sa(rng, v[10], v[26], v[8]);
	_aria_sa(rng, v[8], v[12], v[11]);
	_aria_sx(v[11], v[13], v[10]);
	_aria_sx(v[12], v[3], v[5]);
	_aria_sx(v[5], v[2], v[9]);
	_aria_sx(v[9], v[16], v[3]);
	_aria_sx(v[3], v[1], v[6]);
	_aria_sx(v[13], v[1], v[2]);
	_aria_sx(v[1], v[17], v[19]);
	_aria_sx(v[2], v[27], v[7]);
	_aria_sx(v[14], v[18], v[17]);
	_aria_sx(v[15], v[10], v[8]);
	_aria_sx(v[8], v[6], v[5]);
	_aria_sx(v[6], v[3], v[2]);
	_aria_sx(v[3], v[21], v[11]);
	_aria_sx(v[10], v[7], v[14]);
	_aria_sx(v[7], v[11], v[6]);
	_aria_sx(v[11], v[0], v[6]);
	_aria_sx(v[0], v[1], v[3]);
	_aria_sx(v[1], v[9], v[3]);
	_aria_sx(v[3], v[21], v[10]);
	_aria_sx(v[6], v[11], v[0]);
	_aria_sx(v[9], v[4], v[1]);
	_aria_sx(v[4], v[10], v[1]);
	_aria_sn(v[1], v[8], v[0]);
	_aria_sn(v[0], v[5], v[7]);
	_aria_sx(v[5], v[3], v[6]);
	_aria_sx(v[7], v[2], v[9]);
	_aria_sx(v[2], v[13], v[9]);
	_aria_sx(v[8], v[12], v[6]);
	_aria_sn(v[6], v[3], v[7]);
	_aria_sn(v[3], v[15], v[5]);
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


static void _aria_affine_shares(uint32_t q[8][2], const uint8_t rows[8], uint8_t c) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		a[i] = q[i][0];
		b[i] = q[i][1];
	}
	_aria_affine(a, rows, c, _ARIA_LANES);
	_aria_affine(b, rows, 0, _ARIA_LANES);
	for(i = 0; i < 8u; i++) {
		q[i][0] = a[i];
		q[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _aria_box_sca(mp_crypto_mask_rng_t *rng, uint32_t q[8][2], unsigned int kind) {
	if(kind == _ARIA_BOX_S1I)
		_aria_affine_shares(q, _aria_inv_rows, _ARIA_INV_C);
	else if(kind == _ARIA_BOX_S2I)
		_aria_affine_shares(q, _aria_s2i_rows, _ARIA_S2I_C);
	_aria_sbox_sca(rng, q);
	if(kind == _ARIA_BOX_S2)
		_aria_affine_shares(q, _aria_s2_rows, _ARIA_S2_C);
	else if(kind == _ARIA_BOX_S1I || kind == _ARIA_BOX_S2I)
		_aria_affine_shares(q, _aria_inv_rows, _ARIA_INV_C);
}

static void _aria_refresh(mp_crypto_mask_rng_t *rng, uint8_t s0[16], uint8_t s1[16]) {
	unsigned int i;

	for(i = 0; i < 16u; i += 4u) {
		uint32_t w[2];

		w[0] = (uint32_t)s0[i]
			| ((uint32_t)s0[i + 1u] << 8)
			| ((uint32_t)s0[i + 2u] << 16)
			| ((uint32_t)s0[i + 3u] << 24);
		w[1] = (uint32_t)s1[i]
			| ((uint32_t)s1[i + 1u] << 8)
			| ((uint32_t)s1[i + 2u] << 16)
			| ((uint32_t)s1[i + 3u] << 24);
		mp_crypto_mask_refresh(rng, w);
		s0[i] = (uint8_t)w[0];
		s0[i + 1u] = (uint8_t)(w[0] >> 8);
		s0[i + 2u] = (uint8_t)(w[0] >> 16);
		s0[i + 3u] = (uint8_t)(w[0] >> 24);
		s1[i] = (uint8_t)w[1];
		s1[i + 1u] = (uint8_t)(w[1] >> 8);
		s1[i + 2u] = (uint8_t)(w[1] >> 16);
		s1[i + 3u] = (uint8_t)(w[1] >> 24);
		mp_crypto_wipe(w, sizeof(w));
	}
}

static void _aria_subst_sca(mp_crypto_mask_rng_t *rng, uint8_t b[2][16], int type2) {
	unsigned int g;

	for(g = 0; g < 4u; g++) {
		unsigned int kind = type2 ? ((g + 2u) & 3u) : g;
		uint32_t q[8][2];
		uint32_t a[8], c[8];
		uint32_t w0, w1;
		unsigned int i;

		w0 = (uint32_t)b[0][g]
			| ((uint32_t)b[0][g + 4u] << 8)
			| ((uint32_t)b[0][g + 8u] << 16)
			| ((uint32_t)b[0][g + 12u] << 24);
		w1 = (uint32_t)b[1][g]
			| ((uint32_t)b[1][g + 4u] << 8)
			| ((uint32_t)b[1][g + 8u] << 16)
			| ((uint32_t)b[1][g + 12u] << 24);
		_aria_split(a, w0);
		_aria_split(c, w1);
		for(i = 0; i < 8u; i++) {
			q[i][0] = a[i];
			q[i][1] = c[i];
		}
		_aria_box_sca(rng, q, kind);
		for(i = 0; i < 8u; i++) {
			a[i] = q[i][0];
			c[i] = q[i][1];
		}
		w0 = _aria_join(a);
		w1 = _aria_join(c);
		b[0][g] = (uint8_t)w0;
		b[0][g + 4u] = (uint8_t)(w0 >> 8);
		b[0][g + 8u] = (uint8_t)(w0 >> 16);
		b[0][g + 12u] = (uint8_t)(w0 >> 24);
		b[1][g] = (uint8_t)w1;
		b[1][g + 4u] = (uint8_t)(w1 >> 8);
		b[1][g + 8u] = (uint8_t)(w1 >> 16);
		b[1][g + 12u] = (uint8_t)(w1 >> 24);
		mp_crypto_wipe(q, sizeof(q));
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(c, sizeof(c));
		mp_crypto_wipe(&w0, sizeof(w0));
		mp_crypto_wipe(&w1, sizeof(w1));
	}
}

static void _aria_xor_key_sca(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t x[2][16], unsigned int r, int inv, int final) {
	uint8_t k[2][16];
	unsigned int i;
	unsigned int idx = _aria_idx(ctx->rounds, r, inv, final);
	int mix = _aria_mix(r, inv, final);

	_aria_select(k[0], ctx->ek[idx][0], mix);
	_aria_select(k[1], ctx->ek[idx][1], mix);
	_aria_refresh(rng, k[0], k[1]);
	for(i = 0; i < 16u; i++) {
		x[0][i] ^= k[0][i];
		x[1][i] ^= k[1][i];
	}
	mp_crypto_wipe(k, sizeof(k));
}

static void _aria_expand_sca(mp_crypto_aria_t *ctx, const uint8_t *key, unsigned int keylen, mp_crypto_mask_rng_t *rng) {
	uint8_t w0[2][16], w1[2][16], w2[2][16], w3[2][16], kr[2][16];
	uint8_t one[17][16];
	const uint8_t *ck;
	unsigned int i, share;

	for(i = 0; i < 16u; i++) {
		w0[0][i] = key[i];
		w0[1][i] = 0;
		kr[0][i] = 0;
		kr[1][i] = 0;
	}
	if(keylen > 16u) {
		unsigned int n = keylen - 16u;

		for(i = 0; i < n; i++)
			kr[0][i] = key[16u + i];
	}
	_aria_refresh(rng, w0[0], w0[1]);
	_aria_refresh(rng, kr[0], kr[1]);
	MP_CRYPTO_MASK_PROBE((uint32_t)w0[0][0] | ((uint32_t)w0[0][1] << 8) | ((uint32_t)w0[0][2] << 16) | ((uint32_t)w0[0][3] << 24));

	ck = _aria_ck(keylen, 0);
	for(i = 0; i < 16u; i++) {
		w1[0][i] = (uint8_t)(w0[0][i] ^ ck[i]);
		w1[1][i] = w0[1][i];
	}
	_aria_subst_sca(rng, w1, 0);
	_aria_diffuse(w1[0]);
	_aria_diffuse(w1[1]);
	for(i = 0; i < 16u; i++) {
		w1[0][i] ^= kr[0][i];
		w1[1][i] ^= kr[1][i];
	}
	_aria_refresh(rng, w1[0], w1[1]);

	ck = _aria_ck(keylen, 1);
	for(i = 0; i < 16u; i++) {
		w2[0][i] = (uint8_t)(w1[0][i] ^ ck[i]);
		w2[1][i] = w1[1][i];
	}
	_aria_subst_sca(rng, w2, 1);
	_aria_diffuse(w2[0]);
	_aria_diffuse(w2[1]);
	for(i = 0; i < 16u; i++) {
		w2[0][i] ^= w0[0][i];
		w2[1][i] ^= w0[1][i];
	}
	_aria_refresh(rng, w2[0], w2[1]);

	ck = _aria_ck(keylen, 2);
	for(i = 0; i < 16u; i++) {
		w3[0][i] = (uint8_t)(w2[0][i] ^ ck[i]);
		w3[1][i] = w2[1][i];
	}
	_aria_subst_sca(rng, w3, 0);
	_aria_diffuse(w3[0]);
	_aria_diffuse(w3[1]);
	for(i = 0; i < 16u; i++) {
		w3[0][i] ^= w1[0][i];
		w3[1][i] ^= w1[1][i];
	}
	_aria_refresh(rng, w3[0], w3[1]);

	for(share = 0; share < 2u; share++) {
		uint8_t a[16], b[16], c[16], d[16];

		for(i = 0; i < 16u; i++) {
			a[i] = w0[share][i];
			b[i] = w1[share][i];
			c[i] = w2[share][i];
			d[i] = w3[share][i];
		}
		_aria_ek_all(one, a, b, c, d);
		for(i = 0; i < MP_CRYPTO_ARIA_KEYS; i++) {
			unsigned int j;

			for(j = 0; j < 16u; j++)
				ctx->ek[i][share][j] = one[i][j];
		}
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(b, sizeof(b));
		mp_crypto_wipe(c, sizeof(c));
		mp_crypto_wipe(d, sizeof(d));
		mp_crypto_wipe(one, sizeof(one));
	}
	for(i = 0; i < MP_CRYPTO_ARIA_KEYS; i++)
		_aria_refresh(rng, ctx->ek[i][0], ctx->ek[i][1]);
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->ek[0][0][0] | ((uint32_t)ctx->ek[0][0][1] << 8) | ((uint32_t)ctx->ek[0][0][2] << 16) | ((uint32_t)ctx->ek[0][0][3] << 24));
	mp_crypto_wipe(w0, sizeof(w0));
	mp_crypto_wipe(w1, sizeof(w1));
	mp_crypto_wipe(w2, sizeof(w2));
	mp_crypto_wipe(w3, sizeof(w3));
	mp_crypto_wipe(kr, sizeof(kr));
}

static void _aria_refresh_ek(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_ARIA_KEYS; i++)
		_aria_refresh(rng, ctx->ek[i][0], ctx->ek[i][1]);
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->ek[0][0][0] | ((uint32_t)ctx->ek[0][0][1] << 8) | ((uint32_t)ctx->ek[0][0][2] << 16) | ((uint32_t)ctx->ek[0][0][3] << 24));
}

static void _aria_crypt_sca(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1, int inv) {
	uint8_t x[2][16];
	unsigned int r, i;

	for(i = 0; i < 16u; i++) {
		x[0][i] = in0[i];
		x[1][i] = in1 ? in1[i] : 0;
	}
	_aria_refresh(rng, x[0], x[1]);
	MP_CRYPTO_MASK_PROBE((uint32_t)x[0][0] | ((uint32_t)x[0][1] << 8) | ((uint32_t)x[0][2] << 16) | ((uint32_t)x[0][3] << 24));
	_aria_refresh_ek(ctx, rng);
	for(r = 0; r < ctx->rounds; r++) {
		_aria_xor_key_sca(ctx, rng, x, r, inv, 0);
		_aria_subst_sca(rng, x, (int)(r & 1u));
		if(r + 1u < ctx->rounds) {
			_aria_diffuse(x[0]);
			_aria_diffuse(x[1]);
		}
	}
	_aria_xor_key_sca(ctx, rng, x, 0, inv, 1);
	for(i = 0; i < 16u; i++) {
		out0[i] = x[0][i];
		out1[i] = x[1][i];
	}
	mp_crypto_wipe(x, sizeof(x));
}

unsigned int mp_crypto_aria_block_shares(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!ctx || !ctx->rounds || !rng || !in0 || !out0 || !out1)
		return(0);
	_aria_crypt_sca(ctx, rng, in0, in1, out0, out1, 0);
	return(MP_CRYPTO_ARIA_BLOCK);
}

unsigned int mp_crypto_aria_block_inv_shares(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!ctx || !ctx->rounds || !rng || !in0 || !out0 || !out1)
		return(0);
	_aria_crypt_sca(ctx, rng, in0, in1, out0, out1, 1);
	return(MP_CRYPTO_ARIA_BLOCK);
}

/* Opens the block. The API publishes ciphertext and plaintext here. */
static unsigned int _aria_pub(mp_crypto_aria_t *ctx, const void *in, uint8_t *out, int inv) {
	uint8_t raw[MP_CRYPTO_ARIA_BLOCK], o0[MP_CRYPTO_ARIA_BLOCK], o1[MP_CRYPTO_ARIA_BLOCK];
	mp_crypto_mask_rng_t rng;
	unsigned int n, i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	for(i = 0; i < MP_CRYPTO_ARIA_BLOCK; i++)
		raw[i] = ((const uint8_t *)in)[i];
	n = inv ? mp_crypto_aria_block_inv_shares(ctx, &rng, raw, NULL, o0, o1)
		: mp_crypto_aria_block_shares(ctx, &rng, raw, NULL, o0, o1);
	if(n == MP_CRYPTO_ARIA_BLOCK) {
		MP_CRYPTO_MASK_PROBE((uint32_t)o0[0] | ((uint32_t)o0[1] << 8) | ((uint32_t)o0[2] << 16) | ((uint32_t)o0[3] << 24));
		for(i = 0; i < MP_CRYPTO_ARIA_BLOCK; i++)
			out[i] = (uint8_t)(o0[i] ^ o1[i]);
	}
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_mask_stop(&rng);
	return(n);
}
