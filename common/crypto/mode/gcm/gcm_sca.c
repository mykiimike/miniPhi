/* Included from gcm.c when MP_CRYPTO_SCA is set. H and the GHASH
 * accumulator are Boolean shares. Their product is an ISW multiplication
 * in GF(2^128): each cross term is masked by a fresh block from
 * mp_crypto_mask_fill before it meets another share. */

static mp_crypto_aes_t *_gcm_aes(mp_crypto_cipher_t *c) {
	const char *n;

	if(!c || !c->algo || !c->algo->name)
		return(NULL);
	n = c->algo->name;
	if(n[0] != 'A' || n[1] != 'E' || n[2] != 'S' || n[3] != 0)
		return(NULL);
	return(&c->ctx.aes);
}

static void _gcm_xor16(uint8_t *d, const uint8_t *s) {
	unsigned int i;

	for(i = 0; i < 16; i++)
		d[i] = (uint8_t)mp_ct_barrier((uint32_t)(d[i] ^ s[i]));
}

static void _gcm_refresh16(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b) {
	unsigned int i;

	for(i = 0; i < 16; i += 4) {
		uint32_t w[2];

		w[0] = (uint32_t)a[i] | ((uint32_t)a[i + 1] << 8) | ((uint32_t)a[i + 2] << 16) | ((uint32_t)a[i + 3] << 24);
		w[1] = (uint32_t)b[i] | ((uint32_t)b[i + 1] << 8) | ((uint32_t)b[i + 2] << 16) | ((uint32_t)b[i + 3] << 24);
		mp_crypto_mask_refresh(rng, w);
		a[i] = (uint8_t)w[0];
		a[i + 1] = (uint8_t)(w[0] >> 8);
		a[i + 2] = (uint8_t)(w[0] >> 16);
		a[i + 3] = (uint8_t)(w[0] >> 24);
		b[i] = (uint8_t)w[1];
		b[i + 1] = (uint8_t)(w[1] >> 8);
		b[i + 2] = (uint8_t)(w[1] >> 16);
		b[i + 3] = (uint8_t)(w[1] >> 24);
	}
	MP_CRYPTO_MASK_PROBE((uint32_t)a[0] | ((uint32_t)a[1] << 8) | ((uint32_t)a[2] << 16) | ((uint32_t)a[3] << 24));
}

/* z = x * y in GF(2^128), both operands shared. z0/z1 must not alias the inputs. */
static void _gmul_shares(mp_crypto_mask_rng_t *rng, const uint8_t *x0in, const uint8_t *x1in, const uint8_t *y0in, const uint8_t *y1in, uint8_t *z0, uint8_t *z1) {
	uint8_t x0[16], x1[16], y0[16], y1[16], r[16], t[16], p[16];

	memcpy(x0, x0in, 16);
	memcpy(x1, x1in, 16);
	memcpy(y0, y0in, 16);
	memcpy(y1, y1in, 16);
	_gcm_refresh16(rng, x0, x1);
	_gcm_refresh16(rng, y0, y1);
	_mp_crypto_gmul(x0, y0, z0);
	mp_crypto_mask_fill(rng, r, 16);
	_gcm_xor16(z0, r);
	_mp_crypto_gmul(x0, y1, t);
	_gcm_xor16(t, r);
	_mp_crypto_gmul(x1, y0, p);
	_gcm_xor16(t, p);
	_mp_crypto_gmul(x1, y1, z1);
	_gcm_xor16(z1, t);
	MP_CRYPTO_MASK_PROBE((uint32_t)z0[0] | ((uint32_t)z0[1] << 8) | ((uint32_t)z0[2] << 16) | ((uint32_t)z0[3] << 24));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(y0, sizeof(y0));
	mp_crypto_wipe(y1, sizeof(y1));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(p, sizeof(p));
}

static int _ghash_block_sca(mp_crypto_cipher_mode_t *m, mp_crypto_mask_rng_t *rng, const uint8_t *B) {
	uint8_t x0[16], x1[16], z0[16], z1[16];
	mp_crypto_aes_t *aes = _gcm_aes(m->cipher);
	unsigned int i;

	if(!aes)
		return(0);
	for(i = 0; i < 16; i++) {
		x0[i] = (uint8_t)(m->auth[i] ^ B[i]);
		x1[i] = aes->blockShare[1][i];
	}
	_gmul_shares(rng, x0, x1, m->tag, aes->blockShare[0], z0, z1);
	memcpy(m->auth, z0, 16);
	memcpy(aes->blockShare[1], z1, 16);
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(z0, sizeof(z0));
	mp_crypto_wipe(z1, sizeof(z1));
	return(1);
}

static int _gcm_absorb_sca(mp_crypto_cipher_mode_t *m, const uint8_t *p, unsigned int n) {
	mp_crypto_mask_rng_t rng;
	int started = 0;

	while(n--) {
		m->buf[m->leftover++] = *p++;
		if(m->leftover == MP_CRYPTO_MODE_BLOCK_MAX) {
			if(!started) {
				if(mp_crypto_mask_start(&rng) != TRUE)
					return(0);
				started = 1;
			}
			if(!_ghash_block_sca(m, &rng, m->buf)) {
				mp_crypto_mask_stop(&rng);
				return(0);
			}
			m->leftover = 0;
		}
	}
	if(started)
		mp_crypto_mask_stop(&rng);
	return(1);
}

static mp_ret_t _gcm_prime(mp_crypto_cipher_mode_t *m, mp_crypto_cipher_t *cipher, const uint8_t *iv) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_aes_t *aes;
	uint8_t zero[16], h0[16], h1[16];
	unsigned int i;

	aes = _gcm_aes(cipher);
	if(!aes)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	for(i = 0; i < 16; i++)
		zero[i] = 0;
	if(mp_crypto_aes_block_shares(aes, &rng, zero, NULL, h0, h1) != 16) {
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(zero, sizeof(zero));
		mp_crypto_wipe(h0, sizeof(h0));
		mp_crypto_wipe(h1, sizeof(h1));
		return(FALSE);
	}
	memcpy(m->tag, h0, 16);
	memcpy(aes->blockShare[0], h1, 16);
	for(i = 0; i < 16; i += 4) {
		uint32_t w[2];

		w[0] = 0;
		w[1] = 0;
		mp_crypto_mask_refresh(&rng, w);
		m->auth[i] = (uint8_t)w[0];
		m->auth[i + 1] = (uint8_t)(w[0] >> 8);
		m->auth[i + 2] = (uint8_t)(w[0] >> 16);
		m->auth[i + 3] = (uint8_t)(w[0] >> 24);
		aes->blockShare[1][i] = (uint8_t)w[1];
		aes->blockShare[1][i + 1] = (uint8_t)(w[1] >> 8);
		aes->blockShare[1][i + 2] = (uint8_t)(w[1] >> 16);
		aes->blockShare[1][i + 3] = (uint8_t)(w[1] >> 24);
		MP_CRYPTO_MASK_PROBE(w[0]);
	}
	memcpy(m->j0, iv, 12);
	m->j0[12] = 0;
	m->j0[13] = 0;
	m->j0[14] = 0;
	m->j0[15] = 1;
	memcpy(m->iv, m->j0, MP_CRYPTO_MODE_BLOCK_MAX);
	_mp_crypto_gcm_inc32(m->iv);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(zero, sizeof(zero));
	mp_crypto_wipe(h0, sizeof(h0));
	mp_crypto_wipe(h1, sizeof(h1));
	return(TRUE);
}

/* The tag is public. E(J0) and the accumulator stay shared until this XOR. */
static mp_ret_t _gcm_finish(mp_crypto_cipher_mode_t *m, uint8_t *tag) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_aes_t *aes;
	uint8_t lb[MP_CRYPTO_MODE_BLOCK_MAX], e0[16], e1[16];
	unsigned int i;

	aes = _gcm_aes(m->cipher);
	if(!aes)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	if(m->leftover) {
		while(m->leftover < MP_CRYPTO_MODE_BLOCK_MAX)
			m->buf[m->leftover++] = 0;
		if(!_ghash_block_sca(m, &rng, m->buf)) {
			mp_crypto_mask_stop(&rng);
			return(FALSE);
		}
		m->leftover = 0;
	}
	_mp_crypto_gcm_lenblock(lb, m->aadLen, m->ctrLen);
	if(!_ghash_block_sca(m, &rng, lb)) {
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(lb, sizeof(lb));
		return(FALSE);
	}
	mp_crypto_wipe(lb, sizeof(lb));
	if(mp_crypto_aes_block_shares(aes, &rng, m->j0, NULL, e0, e1) != 16) {
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(e0, sizeof(e0));
		mp_crypto_wipe(e1, sizeof(e1));
		return(FALSE);
	}
	if(tag) {
		for(i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++) {
			uint8_t s0 = (uint8_t)(e0[i] ^ m->auth[i]);
			uint8_t s1 = (uint8_t)(e1[i] ^ aes->blockShare[1][i]);

			MP_CRYPTO_MASK_PROBE(s0);
			tag[i] = (uint8_t)(s0 ^ s1);
		}
	}
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(e0, sizeof(e0));
	mp_crypto_wipe(e1, sizeof(e1));
	return(TRUE);
}
