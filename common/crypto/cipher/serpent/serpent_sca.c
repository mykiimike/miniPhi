/* Included from serpent.c when MP_CRYPTO_SCA is set. Linear steps run on
 * each share. Each S-box AND is mp_crypto_mask_and. A failed mask start
 * never reaches this file's callers with a live generator, and the plain
 * cipher is not used as a fallback. */

static void _serpent_perm_shares(uint32_t x[4][2], void (*perm)(uint32_t [4])) {
	uint32_t a[4], b[4];
	unsigned int i;

	for(i = 0u; i < 4u; i++) {
		a[i] = x[i][0];
		b[i] = x[i][1];
	}
	perm(a);
	mp_crypto_mask_gap(NULL, 0);
	perm(b);
	for(i = 0u; i < 4u; i++) {
		x[i][0] = a[i];
		x[i][1] = b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _serpent_ip_shares(uint32_t x[4][2]) { _serpent_perm_shares(x, _serpent_ip); }
static void _serpent_fp_shares(uint32_t x[4][2]) { _serpent_perm_shares(x, _serpent_fp); }
static void _serpent_lt_shares(uint32_t x[4][2]) { _serpent_perm_shares(x, _serpent_lt); }
static void _serpent_ilt_shares(uint32_t x[4][2]) { _serpent_perm_shares(x, _serpent_ilt); }

static void _serpent_monomials_sca(mp_crypto_mask_rng_t *rng, uint32_t m[16][2], uint32_t x[4][2]) {
	m[0][0] = ~0u;
	m[0][1] = 0u;
	m[1][0] = x[0][0]; m[1][1] = x[0][1];
	m[2][0] = x[1][0]; m[2][1] = x[1][1];
	m[4][0] = x[2][0]; m[4][1] = x[2][1];
	m[8][0] = x[3][0]; m[8][1] = x[3][1];
	mp_crypto_mask_and(rng, m[3], m[1], m[2]);
	mp_crypto_mask_and(rng, m[5], m[1], m[4]);
	mp_crypto_mask_and(rng, m[6], m[2], m[4]);
	mp_crypto_mask_and(rng, m[7], m[1], m[6]);
	mp_crypto_mask_and(rng, m[9], m[1], m[8]);
	mp_crypto_mask_and(rng, m[10], m[2], m[8]);
	mp_crypto_mask_and(rng, m[11], m[1], m[10]);
	mp_crypto_mask_and(rng, m[12], m[4], m[8]);
	mp_crypto_mask_and(rng, m[13], m[1], m[12]);
	mp_crypto_mask_and(rng, m[14], m[2], m[12]);
	mp_crypto_mask_and(rng, m[15], m[1], m[14]);
}

static void _serpent_sbox_sca_0(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[3][0] ^ m[4][0] ^ m[5][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[13][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[3][1] ^ m[4][1] ^ m[5][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[13][1] ^ m[14][1];
	y1[0] = m[0][0] ^ m[1][0] ^ m[5][0] ^ m[6][0] ^ m[7][0] ^ m[10][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[0][1] ^ m[1][1] ^ m[5][1] ^ m[6][1] ^ m[7][1] ^ m[10][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[2][0] ^ m[3][0] ^ m[5][0] ^ m[7][0] ^ m[8][0] ^ m[10][0] ^ m[14][0];
	y2[1] = m[2][1] ^ m[3][1] ^ m[5][1] ^ m[7][1] ^ m[8][1] ^ m[10][1] ^ m[14][1];
	y3[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[8][0] ^ m[9][0];
	y3[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[8][1] ^ m[9][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_1(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[6][0] ^ m[9][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[6][1] ^ m[9][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	y1[0] = m[0][0] ^ m[1][0] ^ m[3][0] ^ m[4][0] ^ m[5][0] ^ m[8][0] ^ m[10][0] ^ m[11][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[0][1] ^ m[1][1] ^ m[3][1] ^ m[4][1] ^ m[5][1] ^ m[8][1] ^ m[10][1] ^ m[11][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[0][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[8][0];
	y2[1] = m[0][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[8][1];
	y3[0] = m[0][0] ^ m[2][0] ^ m[5][0] ^ m[8][0] ^ m[9][0] ^ m[11][0] ^ m[13][0] ^ m[14][0];
	y3[1] = m[0][1] ^ m[2][1] ^ m[5][1] ^ m[8][1] ^ m[9][1] ^ m[11][1] ^ m[13][1] ^ m[14][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_2(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[2][0] ^ m[4][0] ^ m[5][0] ^ m[8][0];
	y0[1] = m[2][1] ^ m[4][1] ^ m[5][1] ^ m[8][1];
	y1[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[6][0] ^ m[7][0] ^ m[9][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y1[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[6][1] ^ m[7][1] ^ m[9][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y2[0] = m[1][0] ^ m[2][0] ^ m[6][0] ^ m[8][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y2[1] = m[1][1] ^ m[2][1] ^ m[6][1] ^ m[8][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y3[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[4][0] ^ m[7][0] ^ m[10][0];
	y3[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[4][1] ^ m[7][1] ^ m[10][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_3(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[1][0] ^ m[2][0] ^ m[6][0] ^ m[8][0] ^ m[9][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y0[1] = m[1][1] ^ m[2][1] ^ m[6][1] ^ m[8][1] ^ m[9][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	y1[0] = m[1][0] ^ m[2][0] ^ m[5][0] ^ m[9][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y1[1] = m[1][1] ^ m[2][1] ^ m[5][1] ^ m[9][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y2[0] = m[1][0] ^ m[3][0] ^ m[4][0] ^ m[7][0] ^ m[8][0] ^ m[10][0] ^ m[11][0];
	y2[1] = m[1][1] ^ m[3][1] ^ m[4][1] ^ m[7][1] ^ m[8][1] ^ m[10][1] ^ m[11][1];
	y3[0] = m[1][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[5][0] ^ m[7][0] ^ m[8][0] ^ m[12][0] ^ m[13][0];
	y3[1] = m[1][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[5][1] ^ m[7][1] ^ m[8][1] ^ m[12][1] ^ m[13][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_4(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[8][0] ^ m[9][0] ^ m[10][0];
	y0[1] = m[0][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[8][1] ^ m[9][1] ^ m[10][1];
	y1[0] = m[1][0] ^ m[5][0] ^ m[6][0] ^ m[8][0] ^ m[10][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[1][1] ^ m[5][1] ^ m[6][1] ^ m[8][1] ^ m[10][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[1][0] ^ m[3][0] ^ m[4][0] ^ m[6][0] ^ m[7][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[14][0];
	y2[1] = m[1][1] ^ m[3][1] ^ m[4][1] ^ m[6][1] ^ m[7][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[14][1];
	y3[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[6][0] ^ m[9][0] ^ m[10][0] ^ m[11][0];
	y3[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[6][1] ^ m[9][1] ^ m[10][1] ^ m[11][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_5(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[8][0] ^ m[9][0] ^ m[10][0];
	y0[1] = m[0][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[8][1] ^ m[9][1] ^ m[10][1];
	y1[0] = m[0][0] ^ m[1][0] ^ m[3][0] ^ m[4][0] ^ m[8][0] ^ m[10][0] ^ m[11][0] ^ m[12][0];
	y1[1] = m[0][1] ^ m[1][1] ^ m[3][1] ^ m[4][1] ^ m[8][1] ^ m[10][1] ^ m[11][1] ^ m[12][1];
	y2[0] = m[0][0] ^ m[2][0] ^ m[5][0] ^ m[8][0] ^ m[11][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y2[1] = m[0][1] ^ m[2][1] ^ m[5][1] ^ m[8][1] ^ m[11][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	y3[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[4][0] ^ m[7][0] ^ m[8][0] ^ m[9][0] ^ m[13][0];
	y3[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[4][1] ^ m[7][1] ^ m[8][1] ^ m[9][1] ^ m[13][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_6(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[4][0] ^ m[5][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[11][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[4][1] ^ m[5][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[11][1] ^ m[14][1];
	y1[0] = m[0][0] ^ m[2][0] ^ m[4][0] ^ m[9][0];
	y1[1] = m[0][1] ^ m[2][1] ^ m[4][1] ^ m[9][1];
	y2[0] = m[0][0] ^ m[1][0] ^ m[3][0] ^ m[4][0] ^ m[6][0] ^ m[7][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[14][0];
	y2[1] = m[0][1] ^ m[1][1] ^ m[3][1] ^ m[4][1] ^ m[6][1] ^ m[7][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[14][1];
	y3[0] = m[2][0] ^ m[3][0] ^ m[4][0] ^ m[5][0] ^ m[7][0] ^ m[8][0] ^ m[12][0] ^ m[14][0];
	y3[1] = m[2][1] ^ m[3][1] ^ m[4][1] ^ m[5][1] ^ m[7][1] ^ m[8][1] ^ m[12][1] ^ m[14][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca_7(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[3][0] ^ m[4][0] ^ m[9][0] ^ m[10][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[3][1] ^ m[4][1] ^ m[9][1] ^ m[10][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	y1[0] = m[2][0] ^ m[3][0] ^ m[4][0] ^ m[5][0] ^ m[6][0] ^ m[8][0] ^ m[9][0] ^ m[11][0] ^ m[13][0];
	y1[1] = m[2][1] ^ m[3][1] ^ m[4][1] ^ m[5][1] ^ m[6][1] ^ m[8][1] ^ m[9][1] ^ m[11][1] ^ m[13][1];
	y2[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[7][0] ^ m[8][0] ^ m[9][0] ^ m[10][0] ^ m[11][0] ^ m[14][0];
	y2[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[7][1] ^ m[8][1] ^ m[9][1] ^ m[10][1] ^ m[11][1] ^ m[14][1];
	y3[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[5][0] ^ m[7][0] ^ m[9][0];
	y3[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[5][1] ^ m[7][1] ^ m[9][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_sbox_sca(mp_crypto_mask_rng_t *rng, uint32_t x[4][2], unsigned int which) {
	switch(which & 7u) {
	case 0: _serpent_sbox_sca_0(rng, x); break;
	case 1: _serpent_sbox_sca_1(rng, x); break;
	case 2: _serpent_sbox_sca_2(rng, x); break;
	case 3: _serpent_sbox_sca_3(rng, x); break;
	case 4: _serpent_sbox_sca_4(rng, x); break;
	case 5: _serpent_sbox_sca_5(rng, x); break;
	case 6: _serpent_sbox_sca_6(rng, x); break;
	case 7: _serpent_sbox_sca_7(rng, x); break;
	}
}

static void _serpent_isbox_sca_0(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[3][0] ^ m[4][0] ^ m[6][0] ^ m[9][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[3][1] ^ m[4][1] ^ m[6][1] ^ m[9][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	y1[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[5][0] ^ m[10][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[5][1] ^ m[10][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[8][0];
	y2[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[8][1];
	y3[0] = m[0][0] ^ m[1][0] ^ m[6][0] ^ m[8][0] ^ m[11][0] ^ m[12][0] ^ m[13][0] ^ m[14][0];
	y3[1] = m[0][1] ^ m[1][1] ^ m[6][1] ^ m[8][1] ^ m[11][1] ^ m[12][1] ^ m[13][1] ^ m[14][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_1(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[3][0] ^ m[7][0] ^ m[10][0] ^ m[13][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[3][1] ^ m[7][1] ^ m[10][1] ^ m[13][1] ^ m[14][1];
	y1[0] = m[2][0] ^ m[4][0] ^ m[7][0] ^ m[8][0] ^ m[9][0] ^ m[10][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[2][1] ^ m[4][1] ^ m[7][1] ^ m[8][1] ^ m[9][1] ^ m[10][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[5][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[13][0];
	y2[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[5][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[13][1];
	y3[0] = m[1][0] ^ m[4][0] ^ m[8][0] ^ m[10][0];
	y3[1] = m[1][1] ^ m[4][1] ^ m[8][1] ^ m[10][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_2(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[6][0] ^ m[10][0];
	y0[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[6][1] ^ m[10][1];
	y1[0] = m[2][0] ^ m[3][0] ^ m[4][0] ^ m[9][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y1[1] = m[2][1] ^ m[3][1] ^ m[4][1] ^ m[9][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y2[0] = m[0][0] ^ m[1][0] ^ m[3][0] ^ m[4][0] ^ m[8][0] ^ m[9][0] ^ m[10][0] ^ m[11][0] ^ m[13][0];
	y2[1] = m[0][1] ^ m[1][1] ^ m[3][1] ^ m[4][1] ^ m[8][1] ^ m[9][1] ^ m[10][1] ^ m[11][1] ^ m[13][1];
	y3[0] = m[0][0] ^ m[3][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[13][0];
	y3[1] = m[0][1] ^ m[3][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[13][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_3(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[1][0] ^ m[4][0] ^ m[6][0] ^ m[8][0] ^ m[9][0] ^ m[10][0] ^ m[14][0];
	y0[1] = m[1][1] ^ m[4][1] ^ m[6][1] ^ m[8][1] ^ m[9][1] ^ m[10][1] ^ m[14][1];
	y1[0] = m[2][0] ^ m[4][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[9][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[2][1] ^ m[4][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[9][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[3][0] ^ m[5][0] ^ m[6][0] ^ m[9][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y2[1] = m[3][1] ^ m[5][1] ^ m[6][1] ^ m[9][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y3[0] = m[1][0] ^ m[2][0] ^ m[4][0] ^ m[5][0] ^ m[7][0] ^ m[9][0] ^ m[11][0] ^ m[12][0];
	y3[1] = m[1][1] ^ m[2][1] ^ m[4][1] ^ m[5][1] ^ m[7][1] ^ m[9][1] ^ m[11][1] ^ m[12][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_4(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[4][0] ^ m[8][0] ^ m[9][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[4][1] ^ m[8][1] ^ m[9][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y1[0] = m[3][0] ^ m[4][0] ^ m[5][0] ^ m[8][0] ^ m[9][0] ^ m[13][0];
	y1[1] = m[3][1] ^ m[4][1] ^ m[5][1] ^ m[8][1] ^ m[9][1] ^ m[13][1];
	y2[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[5][0] ^ m[7][0] ^ m[8][0] ^ m[10][0] ^ m[11][0];
	y2[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[5][1] ^ m[7][1] ^ m[8][1] ^ m[10][1] ^ m[11][1];
	y3[0] = m[2][0] ^ m[3][0] ^ m[4][0] ^ m[9][0] ^ m[11][0] ^ m[12][0];
	y3[1] = m[2][1] ^ m[3][1] ^ m[4][1] ^ m[9][1] ^ m[11][1] ^ m[12][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_5(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[1][0] ^ m[6][0] ^ m[8][0] ^ m[11][0];
	y0[1] = m[1][1] ^ m[6][1] ^ m[8][1] ^ m[11][1];
	y1[0] = m[1][0] ^ m[2][0] ^ m[5][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[9][0] ^ m[11][0];
	y1[1] = m[1][1] ^ m[2][1] ^ m[5][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[9][1] ^ m[11][1];
	y2[0] = m[1][0] ^ m[3][0] ^ m[4][0] ^ m[10][0] ^ m[11][0] ^ m[13][0];
	y2[1] = m[1][1] ^ m[3][1] ^ m[4][1] ^ m[10][1] ^ m[11][1] ^ m[13][1];
	y3[0] = m[0][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[7][0] ^ m[9][0];
	y3[1] = m[0][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[7][1] ^ m[9][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_6(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[3][0] ^ m[5][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[11][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[3][1] ^ m[5][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[11][1] ^ m[14][1];
	y1[0] = m[0][0] ^ m[2][0] ^ m[4][0] ^ m[5][0] ^ m[8][0];
	y1[1] = m[0][1] ^ m[2][1] ^ m[4][1] ^ m[5][1] ^ m[8][1];
	y2[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[6][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[14][0];
	y2[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[6][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[14][1];
	y3[0] = m[0][0] ^ m[2][0] ^ m[3][0] ^ m[4][0] ^ m[6][0] ^ m[7][0] ^ m[8][0] ^ m[9][0] ^ m[11][0] ^ m[12][0] ^ m[14][0];
	y3[1] = m[0][1] ^ m[2][1] ^ m[3][1] ^ m[4][1] ^ m[6][1] ^ m[7][1] ^ m[8][1] ^ m[9][1] ^ m[11][1] ^ m[12][1] ^ m[14][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca_7(mp_crypto_mask_rng_t *rng, uint32_t x[4][2]) {
	uint32_t m[16][2];
	uint32_t y0[2], y1[2], y2[2], y3[2];
	_serpent_monomials_sca(rng, m, x);
	y0[0] = m[0][0] ^ m[1][0] ^ m[2][0] ^ m[6][0] ^ m[10][0] ^ m[11][0] ^ m[12][0] ^ m[14][0];
	y0[1] = m[0][1] ^ m[1][1] ^ m[2][1] ^ m[6][1] ^ m[10][1] ^ m[11][1] ^ m[12][1] ^ m[14][1];
	y1[0] = m[0][0] ^ m[1][0] ^ m[4][0] ^ m[6][0] ^ m[8][0] ^ m[9][0] ^ m[10][0] ^ m[13][0] ^ m[14][0];
	y1[1] = m[0][1] ^ m[1][1] ^ m[4][1] ^ m[6][1] ^ m[8][1] ^ m[9][1] ^ m[10][1] ^ m[13][1] ^ m[14][1];
	y2[0] = m[2][0] ^ m[5][0] ^ m[8][0] ^ m[11][0] ^ m[12][0] ^ m[13][0];
	y2[1] = m[2][1] ^ m[5][1] ^ m[8][1] ^ m[11][1] ^ m[12][1] ^ m[13][1];
	y3[0] = m[3][0] ^ m[4][0] ^ m[7][0] ^ m[9][0] ^ m[10][0] ^ m[11][0];
	y3[1] = m[3][1] ^ m[4][1] ^ m[7][1] ^ m[9][1] ^ m[10][1] ^ m[11][1];
	x[0][0] = y0[0]; x[0][1] = y0[1];
	x[1][0] = y1[0]; x[1][1] = y1[1];
	x[2][0] = y2[0]; x[2][1] = y2[1];
	x[3][0] = y3[0]; x[3][1] = y3[1];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(y2, sizeof(y2));
	mp_crypto_wipe(y3, sizeof(y3));
}

static void _serpent_isbox_sca(mp_crypto_mask_rng_t *rng, uint32_t x[4][2], unsigned int which) {
	switch(which & 7u) {
	case 0: _serpent_isbox_sca_0(rng, x); break;
	case 1: _serpent_isbox_sca_1(rng, x); break;
	case 2: _serpent_isbox_sca_2(rng, x); break;
	case 3: _serpent_isbox_sca_3(rng, x); break;
	case 4: _serpent_isbox_sca_4(rng, x); break;
	case 5: _serpent_isbox_sca_5(rng, x); break;
	case 6: _serpent_isbox_sca_6(rng, x); break;
	case 7: _serpent_isbox_sca_7(rng, x); break;
	}
}

static void _serpent_xor_hat_shares(uint32_t x[4][2], uint32_t k[4][2]) {
	uint32_t a[4], b[4];
	unsigned int i;

	for(i = 0u; i < 4u; i++) {
		a[i] = k[i][0];
		b[i] = k[i][1];
	}
	_serpent_ip(a);
	mp_crypto_mask_gap(NULL, 0);
	_serpent_ip(b);
	for(i = 0u; i < 4u; i++) {
		x[i][0] ^= a[i];
		x[i][1] ^= b[i];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _serpent_sbox_hat_shares(mp_crypto_mask_rng_t *rng, uint32_t x[4][2], unsigned int which) {
	_serpent_fp_shares(x);
	_serpent_sbox_sca(rng, x, which);
	_serpent_ip_shares(x);
}

static void _serpent_isbox_hat_shares(mp_crypto_mask_rng_t *rng, uint32_t x[4][2], unsigned int which) {
	_serpent_fp_shares(x);
	_serpent_isbox_sca(rng, x, which);
	_serpent_ip_shares(x);
}

static void _serpent_lt_hat_shares(uint32_t x[4][2]) {
	_serpent_fp_shares(x);
	_serpent_lt_shares(x);
	_serpent_ip_shares(x);
}

static void _serpent_ilt_hat_shares(uint32_t x[4][2]) {
	_serpent_fp_shares(x);
	_serpent_ilt_shares(x);
	_serpent_ip_shares(x);
}

static void _serpent_expand_sca(mp_crypto_serpent_t *ctx, const uint8_t *key, unsigned int keylen, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[32];
	uint32_t w[8][2], p[4][2];
	unsigned int i, round, j;

	for(i = 0u; i < 32u; i++)
		raw[i] = 0u;
	for(i = 0u; i < keylen; i++)
		raw[i] = key[keylen - 1u - i];
	if(keylen < 32u)
		raw[keylen] = 1u;
	for(i = 0u; i < 8u; i++) {
		w[i][0] = mp_ct_load32(raw + (i << 2));
		w[i][1] = 0u;
		mp_crypto_mask_refresh(rng, w[i]);
	}
	mp_crypto_wipe(raw, sizeof(raw));
	for(round = 0u; round < MP_CRYPTO_SERPENT_KEYS; round++) {
		for(j = 0u; j < 4u; j++) {
			unsigned int n = (round << 2) + j;
			uint32_t t0 = w[0][0] ^ w[3][0] ^ w[5][0] ^ w[7][0] ^ 0x9e3779b9u ^ (uint32_t)n;
			uint32_t t1 = w[0][1] ^ w[3][1] ^ w[5][1] ^ w[7][1];
			unsigned int s;

			t0 = _SERPENT_ROTL(t0, 11);
			t1 = _SERPENT_ROTL(t1, 11);
			for(s = 0u; s < 7u; s++) {
				w[s][0] = w[s + 1u][0];
				w[s][1] = w[s + 1u][1];
			}
			w[7][0] = t0;
			w[7][1] = t1;
			p[j][0] = t0;
			p[j][1] = t1;
		}
		_serpent_sbox_sca(rng, p, (3u - round) & 7u);
		for(j = 0u; j < 4u; j++) {
			ctx->k[round][j][0] = p[j][0];
			ctx->k[round][j][1] = p[j][1];
		}
	}
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(p, sizeof(p));
}

static void _serpent_refresh_keys(mp_crypto_serpent_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int i, j;

	for(i = 0u; i < MP_CRYPTO_SERPENT_KEYS; i++) {
		for(j = 0u; j < 4u; j++)
			mp_crypto_mask_refresh(rng, ctx->k[i][j]);
	}
}

static unsigned int _serpent_block_sca(mp_crypto_serpent_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1, unsigned int inv) {
	uint32_t x[4][2], a[4], b[4];
	unsigned int i, r;

	if(!ctx || !ctx->rounds || !rng || !in0 || !out0 || !out1)
		return(0);
	_serpent_load(in0, a);
	if(in1)
		_serpent_load(in1, b);
	else {
		b[0] = 0u;
		b[1] = 0u;
		b[2] = 0u;
		b[3] = 0u;
	}
	for(i = 0u; i < 4u; i++) {
		x[i][0] = a[i];
		x[i][1] = b[i];
		mp_crypto_mask_refresh(rng, x[i]);
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	_serpent_refresh_keys(ctx, rng);
	/* One share only. The other share of this word is not probed. */
	MP_CRYPTO_MASK_PROBE(x[0][0]);
	_serpent_ip_shares(x);
	if(!inv) {
		for(r = 0u; r < 31u; r++) {
			_serpent_xor_hat_shares(x, ctx->k[r]);
			_serpent_sbox_hat_shares(rng, x, r & 7u);
			_serpent_lt_hat_shares(x);
		}
		_serpent_xor_hat_shares(x, ctx->k[31]);
		_serpent_sbox_hat_shares(rng, x, 7u);
		_serpent_xor_hat_shares(x, ctx->k[32]);
	} else {
		_serpent_xor_hat_shares(x, ctx->k[32]);
		_serpent_isbox_hat_shares(rng, x, 7u);
		_serpent_xor_hat_shares(x, ctx->k[31]);
		r = 31u;
		while(r-- != 0u) {
			_serpent_ilt_hat_shares(x);
			_serpent_isbox_hat_shares(rng, x, r & 7u);
			_serpent_xor_hat_shares(x, ctx->k[r]);
		}
	}
	_serpent_fp_shares(x);
	for(i = 0u; i < 4u; i++) {
		a[i] = x[i][0];
		b[i] = x[i][1];
	}
	_serpent_store(out0, a);
	_serpent_store(out1, b);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	return(MP_CRYPTO_SERPENT_BLOCK);
}

static unsigned int _serpent_pub(mp_crypto_serpent_t *ctx, const uint8_t *in, uint8_t *out, unsigned int inv) {
	mp_crypto_mask_rng_t rng;
	uint8_t o0[MP_CRYPTO_SERPENT_BLOCK], o1[MP_CRYPTO_SERPENT_BLOCK];
	unsigned int i, n;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	n = _serpent_block_sca(ctx, &rng, in, NULL, o0, o1, inv);
	if(n == MP_CRYPTO_SERPENT_BLOCK) {
		for(i = 0u; i < MP_CRYPTO_SERPENT_BLOCK; i++)
			out[i] = (uint8_t)(o0[i] ^ o1[i]);
	}
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_mask_stop(&rng);
	return(n);
}

unsigned int mp_crypto_serpent_block_shares(mp_crypto_serpent_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	return(_serpent_block_sca(ctx, rng, in0, in1, out0, out1, 0u));
}

unsigned int mp_crypto_serpent_block_inv_shares(mp_crypto_serpent_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	return(_serpent_block_sca(ctx, rng, in0, in1, out0, out1, 1u));
}
