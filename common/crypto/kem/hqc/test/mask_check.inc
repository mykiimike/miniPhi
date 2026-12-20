/* Included by test/vec.c. Checks the masked gadgets against the unmasked ones. */
#ifdef MP_HOST_TEST

static uint32_t _mix32(uint32_t *s) {
	*s = *s * 1664525u + 1013904223u;
	return(*s);
}

static mp_bool_t _words_eq(const uint64_t *a, const uint64_t *b) {
	return(memcmp(a, b, _NW * sizeof(uint64_t)) == 0 ? YES : NO);
}

static void _set_bit(uint64_t *v, uint32_t bit) {
	memset(v, 0, _NW * sizeof(uint64_t));
	v[bit >> 6] = 1ull << (bit & 63u);
}

static mp_bool_t _sca_vec_eq(const uint64_t *a, const uint64_t *b0, const uint64_t *b1) {
	unsigned i;

	for(i = 0; i < _NW; i++) {
		if((b0[i] ^ b1[i]) != a[i])
			return(NO);
	}
	return(YES);
}

static mp_bool_t _sca_algebra_ok(void) {
	struct _hqc_ws *ws = &_hqc_ws[0];
	mp_crypto_mask_rng_t rng;
	uint8_t msg[32], m0[32], m1[32], back0[32], back1[32], refm[32];
	uint8_t seed[32];
	uint32_t pos[4], start[2], used[2], bad[2];
	uint32_t mix = 0xA5A5A5A5u;
	unsigned i, base;
	mp_bool_t ok = NO;

	for(i = 0; i < 64u; i++)
		if(_onehot_pub(i) != (UINT64_C(1) << i))
			return(NO);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	for(i = 0; i < 32u; i++)
		seed[i] = (uint8_t)(0x30u + i);
	_xof_init(ws, seed, 32);
	_sample2(ws, ws->v0, ws->sup, _OMEGA_R);
	_xof_init(ws, seed, 32);
	_squeeze(ws, ws->samp, 4u * _OMEGA_R);
	memset(ws->bytes2, 0, 4u * _OMEGA_R);
	_sca_sample(ws, &rng, ws->samp, ws->bytes2, ws->v1, ws->v2, _OMEGA_R);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES) {
		mp_printk("HQC SCA algebra: support2\n");
		goto done;
	}
	for(i = 0; i < 4u * _OMEGA_R; i++) {
		uint8_t m = (uint8_t)_mix32(&mix);

		ws->bytes[i] = (uint8_t)(ws->samp[i] ^ m);
		ws->bytes2[i] = m;
	}
	_sca_sample(ws, &rng, ws->bytes, ws->bytes2, ws->v1, ws->v2, _OMEGA_R);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES) {
		mp_printk("HQC SCA algebra: support2 shares\n");
		goto done;
	}
	_xof_init(ws, seed, 32);
	_squeeze(ws, ws->samp, sizeof(ws->samp));
	if(_take1(ws->sup, _OMEGA, ws->samp, &base))
		goto done;
	memset(ws->v0, 0, sizeof(ws->v0));
	_xor_support(ws->v0, ws->sup, _OMEGA);
	memset(ws->bytes2, 0, sizeof(ws->samp));
	_sca_sample1(ws, &rng, ws->v1, ws->v2, ws->samp, ws->bytes2, sizeof(ws->samp), 0, used, bad);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES || (used[0] ^ used[1]) != base || (bad[0] ^ bad[1])) {
		mp_printk("HQC SCA algebra: support1 y\n");
		goto done;
	}
	for(i = 0; i < sizeof(ws->samp); i++) {
		uint8_t m = (uint8_t)_mix32(&mix);

		ws->bytes[i] = (uint8_t)(ws->samp[i] ^ m);
		ws->bytes2[i] = m;
	}
	_sca_sample1(ws, &rng, ws->v1, ws->v2, ws->bytes, ws->bytes2, sizeof(ws->samp), 0, used, bad);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES || (used[0] ^ used[1]) != base || (bad[0] ^ bad[1])) {
		mp_printk("HQC SCA algebra: support1 y shares\n");
		goto done;
	}
	if(_take1_from(ws->sup2, _OMEGA, ws->samp, sizeof(ws->samp), base))
		goto done;
	memset(ws->v0, 0, sizeof(ws->v0));
	_xor_support(ws->v0, ws->sup2, _OMEGA);
	start[0] = base;
	start[1] = 0;
	memset(ws->bytes2, 0, sizeof(ws->samp));
	_sca_sample1(ws, &rng, ws->v1, ws->v2, ws->samp, ws->bytes2, sizeof(ws->samp), start, 0, bad);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES || (bad[0] ^ bad[1])) {
		mp_printk("HQC SCA algebra: support1 x\n");
		goto done;
	}
	start[0] = base ^ 0x13579bdu;
	start[1] = 0x13579bdu;
	for(i = 0; i < sizeof(ws->samp); i++) {
		uint8_t m = (uint8_t)_mix32(&mix);

		ws->bytes[i] = (uint8_t)(ws->samp[i] ^ m);
		ws->bytes2[i] = m;
	}
	_sca_sample1(ws, &rng, ws->v1, ws->v2, ws->bytes, ws->bytes2, sizeof(ws->samp), start, 0, bad);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES || (bad[0] ^ bad[1])) {
		mp_printk("HQC SCA algebra: support1 x shares\n");
		goto done;
	}
	for(i = 0; i < _K; i++) {
		msg[i] = (uint8_t)(0x10u + i);
		m0[i] = (uint8_t)(msg[i] ^ (uint8_t)(i * 3u));
		m1[i] = (uint8_t)(i * 3u);
	}
	memset(ws->v0, 0, sizeof(ws->v0));
	_code_encode(ws->v0, msg);
	_sca_codeword(ws->v1, m0);
	_sca_codeword(ws->v2, m1);
	if(_sca_vec_eq(ws->v0, ws->v1, ws->v2) != YES) {
		mp_printk("HQC SCA algebra: codeword\n");
		goto done;
	}
	memset(ws->v3, 0, sizeof(ws->v3));
	_sca_rm_symbol(ws, &rng, &back0[0], &back1[0], ws->v0, ws->v3, 0);
	{
		uint8_t ref[_N1];

		_rm_decode(ref, ws->v0);
		if((uint8_t)(back0[0] ^ back1[0]) != ref[0]) {
			mp_printk("HQC SCA algebra: rm symbol %02x %02x\n", (unsigned)(back0[0] ^ back1[0]), (unsigned)ref[0]);
			goto done;
		}
		mp_crypto_wipe(ref, sizeof(ref));
	}
	for(i = 0; i < _NW; i++)
		ws->v3[i] = ((uint64_t)_mix32(&mix) << 32) | _mix32(&mix);
	ws->v3[_NW - 1] &= (uint64_t)_RED;
	_set_bit(ws->sca_s0, 0);
	pos[0] = 0;
	_mul(ws, ws->v0, ws->v3, pos, 1);
	_sca_mul_vec(ws, ws->sca_acc, ws->v3, ws->sca_s0);
	if(_words_eq(ws->sca_acc, ws->v0) != YES) {
		mp_printk("HQC SCA algebra: mul bit0\n");
		goto done;
	}
	_set_bit(ws->sca_s0, _N - 1u);
	pos[0] = _N - 1u;
	_mul(ws, ws->v0, ws->v3, pos, 1);
	_sca_mul_vec(ws, ws->sca_acc, ws->v3, ws->sca_s0);
	if(_words_eq(ws->sca_acc, ws->v0) != YES) {
		mp_printk("HQC SCA algebra: mul last\n");
		goto done;
	}
	_set_bit(ws->sca_s0, 0);
	ws->sca_s0[0] |= 2ull;
	ws->sca_s0[1] |= 1ull << 16;
	pos[0] = 0;
	pos[1] = 1;
	pos[2] = 80;
	_mul(ws, ws->v0, ws->v3, pos, 3);
	for(i = 0; i < _NW; i++) {
		uint64_t r = ((uint64_t)_mix32(&mix) << 32) | _mix32(&mix);

		ws->v1[i] = ws->sca_s0[i] ^ r;
		ws->v2[i] = r;
	}
	ws->v1[_NW - 1] &= (uint64_t)_RED;
	ws->v2[_NW - 1] &= (uint64_t)_RED;
	_sca_mul_vec(ws, ws->sca_s1, ws->v3, ws->v1);
	_sca_mul_vec(ws, ws->sca_acc, ws->v3, ws->v2);
	for(i = 0; i < _NW; i++)
		ws->sca_s1[i] ^= ws->sca_acc[i];
	if(_words_eq(ws->sca_s1, ws->v0) != YES) {
		mp_printk("HQC SCA algebra: mul shares\n");
		goto done;
	}
	for(i = 0; i < _K; i++)
		msg[i] = (uint8_t)(0x40u + i);
	memset(ws->v0, 0, sizeof(ws->v0));
	_code_encode(ws->v0, msg);
	memset(ws->v3, 0, sizeof(ws->v3));
	_sca_decode(ws, &rng, back0, back1, ws->v0, ws->v3);
	for(i = 0; i < _K; i++) {
		if((uint8_t)(back0[i] ^ back1[i]) != msg[i]) {
			mp_printk("HQC SCA algebra: decode\n");
			goto done;
		}
	}
	ws->v0[0] ^= 0x0101010101010101ull;
	ws->v0[1] ^= 0xffull;
	_code_decode(refm, ws->v0);
	for(i = 0; i < _NW; i++) {
		uint64_t r = ((uint64_t)_mix32(&mix) << 32) | _mix32(&mix);

		ws->v1[i] = ws->v0[i] ^ r;
		ws->v2[i] = r;
	}
	_sca_decode(ws, &rng, back0, back1, ws->v1, ws->v2);
	for(i = 0; i < _K; i++) {
		if((uint8_t)(back0[i] ^ back1[i]) != refm[i]) {
			mp_printk("HQC SCA algebra: decode noise\n");
			goto done;
		}
	}
	ok = YES;
done:
	mp_crypto_mask_stop(&rng);
	_sca_wipe_bufs(ws);
	_wipe(ws);
	mp_crypto_wipe(msg, sizeof(msg));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(back0, sizeof(back0));
	mp_crypto_wipe(back1, sizeof(back1));
	mp_crypto_wipe(refm, sizeof(refm));
	mp_crypto_wipe(seed, sizeof(seed));
	return(ok);
}

#endif

