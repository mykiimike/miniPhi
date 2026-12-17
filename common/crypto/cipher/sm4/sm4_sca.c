/* Included from sm4.c when MP_CRYPTO_SCA is set. The linear steps are the
 * unmasked ones, run on each share. The S-box is the same Boyar-Peralta
 * circuit; each of its 32 ANDs is mp_crypto_mask_and. The affine constant
 * is xored into share 0 only. */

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
static void _sm4_aes_sbox_sca(mp_crypto_mask_rng_t *rng, uint32_t q[8][2]) {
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

static void _sm4_affine_shares(uint32_t q[8][2], const uint8_t rows[8], uint8_t c) {
	uint32_t a[8], b[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		a[i] = q[i][0];
		b[i] = q[i][1];
	}
	_sm4_affine(a, rows, c, _SM4_LANES);
	_sm4_affine(b, rows, 0, _SM4_LANES);
	for(i = 0; i < 8u; i++) {
		q[i][0] = a[i];
		q[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _sm4_tau_sca(mp_crypto_mask_rng_t *rng, uint32_t w[2]) {
	uint32_t q[8][2];
	uint32_t a[8], b[8];
	unsigned int i;

	_sm4_split(a, w[0]);
	_sm4_split(b, w[1]);
	for(i = 0; i < 8u; i++) {
		q[i][0] = a[i];
		q[i][1] = b[i];
	}
	_sm4_affine_shares(q, _sm4_pre_rows, _SM4_PRE_C);
	_sm4_aes_sbox_sca(rng, q);
	_sm4_affine_shares(q, _sm4_post_rows, _SM4_POST_C);
	for(i = 0; i < 8u; i++) {
		a[i] = q[i][0];
		b[i] = q[i][1];
	}
	w[0] = _sm4_join(a);
	w[1] = _sm4_join(b);
	mp_crypto_wipe(q, sizeof(q));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _sm4_expand_sca(mp_crypto_sm4_t *ctx, const uint8_t *key, mp_crypto_mask_rng_t *rng) {
	uint32_t k[4][2];
	uint32_t t[2];
	unsigned int i;

	for(i = 0; i < 4u; i++) {
		k[i][0] = _sm4_be(key + 4u * i) ^ _sm4_fk[i];
		k[i][1] = 0;
		mp_crypto_mask_refresh(rng, k[i]);
	}
	for(i = 0; i < MP_CRYPTO_SM4_ROUNDS; i++) {
		t[0] = k[1][0] ^ k[2][0] ^ k[3][0] ^ _sm4_ck(i);
		t[1] = k[1][1] ^ k[2][1] ^ k[3][1];
		_sm4_tau_sca(rng, t);
		t[0] = _sm4_lp(t[0]);
		t[1] = _sm4_lp(t[1]);
		t[0] ^= k[0][0];
		t[1] ^= k[0][1];
		ctx->rk[i][0] = t[0];
		ctx->rk[i][1] = t[1];
		k[0][0] = k[1][0];
		k[0][1] = k[1][1];
		k[1][0] = k[2][0];
		k[1][1] = k[2][1];
		k[2][0] = k[3][0];
		k[2][1] = k[3][1];
		k[3][0] = t[0];
		k[3][1] = t[1];
	}
	MP_CRYPTO_MASK_PROBE(ctx->rk[0][0]);
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(t, sizeof(t));
}

static void _sm4_refresh_rk(mp_crypto_sm4_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_SM4_ROUNDS; i++)
		mp_crypto_mask_refresh(rng, ctx->rk[i]);
	MP_CRYPTO_MASK_PROBE(ctx->rk[0][0]);
}

static void _sm4_crypt_sca(mp_crypto_sm4_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1, int inv) {
	uint32_t x[4][2];
	uint32_t t[2];
	unsigned int r, i;

	for(i = 0; i < 4u; i++) {
		x[i][0] = _sm4_be(in0 + 4u * i);
		x[i][1] = in1 ? _sm4_be(in1 + 4u * i) : 0;
		mp_crypto_mask_refresh(rng, x[i]);
	}
	MP_CRYPTO_MASK_PROBE(x[0][0]);
	_sm4_refresh_rk(ctx, rng);
	for(r = 0; r < MP_CRYPTO_SM4_ROUNDS; r++) {
		unsigned int ki = inv ? (MP_CRYPTO_SM4_ROUNDS - 1u - r) : r;

		t[0] = x[1][0] ^ x[2][0] ^ x[3][0] ^ ctx->rk[ki][0];
		t[1] = x[1][1] ^ x[2][1] ^ x[3][1] ^ ctx->rk[ki][1];
		_sm4_tau_sca(rng, t);
		t[0] = _sm4_l(t[0]) ^ x[0][0];
		t[1] = _sm4_l(t[1]) ^ x[0][1];
		x[0][0] = x[1][0];
		x[0][1] = x[1][1];
		x[1][0] = x[2][0];
		x[1][1] = x[2][1];
		x[2][0] = x[3][0];
		x[2][1] = x[3][1];
		x[3][0] = t[0];
		x[3][1] = t[1];
		MP_CRYPTO_MASK_PROBE(x[3][0]);
	}
	_sm4_put(out0, x[3][0]);
	_sm4_put(out0 + 4, x[2][0]);
	_sm4_put(out0 + 8, x[1][0]);
	_sm4_put(out0 + 12, x[0][0]);
	_sm4_put(out1, x[3][1]);
	_sm4_put(out1 + 4, x[2][1]);
	_sm4_put(out1 + 8, x[1][1]);
	_sm4_put(out1 + 12, x[0][1]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(t, sizeof(t));
}

unsigned int mp_crypto_sm4_block_shares(mp_crypto_sm4_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!ctx || !ctx->rounds || !rng || !in0 || !out0 || !out1)
		return(0);
	_sm4_crypt_sca(ctx, rng, in0, in1, out0, out1, 0);
	return(MP_CRYPTO_SM4_BLOCK);
}

unsigned int mp_crypto_sm4_block_inv_shares(mp_crypto_sm4_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!ctx || !ctx->rounds || !rng || !in0 || !out0 || !out1)
		return(0);
	_sm4_crypt_sca(ctx, rng, in0, in1, out0, out1, 1);
	return(MP_CRYPTO_SM4_BLOCK);
}

/* Opens the block. The API publishes ciphertext and plaintext here. */
static unsigned int _sm4_pub(mp_crypto_sm4_t *ctx, const void *in, uint8_t *out, int inv) {
	uint8_t raw[MP_CRYPTO_SM4_BLOCK], o0[MP_CRYPTO_SM4_BLOCK], o1[MP_CRYPTO_SM4_BLOCK];
	mp_crypto_mask_rng_t rng;
	unsigned int n, i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	for(i = 0; i < MP_CRYPTO_SM4_BLOCK; i++)
		raw[i] = ((const uint8_t *)in)[i];
	n = inv ? mp_crypto_sm4_block_inv_shares(ctx, &rng, raw, NULL, o0, o1)
		: mp_crypto_sm4_block_shares(ctx, &rng, raw, NULL, o0, o1);
	if(n == MP_CRYPTO_SM4_BLOCK) {
		MP_CRYPTO_MASK_PROBE((uint32_t)o0[0] | ((uint32_t)o0[1] << 8) | ((uint32_t)o0[2] << 16) | ((uint32_t)o0[3] << 24));
		for(i = 0; i < MP_CRYPTO_SM4_BLOCK; i++)
			out[i] = (uint8_t)(o0[i] ^ o1[i]);
	}
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_mask_stop(&rng);
	return(n);
}
