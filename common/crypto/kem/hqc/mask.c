/* Included from hqc.c when MP_CRYPTO_SCA is set. Not a translation unit.
 *
 * seed_kem is two Boolean shares. seed_pke, sigma and seed_dk are squeezed
 * from those shares and are not stored. y, and x at key generation, are
 * sampled on shares. s = x + h*y is one product per share; s and seed_ek
 * are opened because the public key is those bytes. Decapsulation keeps
 * v - u*y shared through the masked decoders, re-encrypts the shared
 * message, and selects K' or K_bar. Only the 32-byte shared secret is
 * opened. A mask-generator failure writes nothing.
 *
 * The stored key is seed0 || seed1 || ek. ek is a public cache and is not
 * exported. Decapsulation recomputes it from the shares and uses that
 * value; the cache is rewritten in the output slot when the bytes differ.
 * Rejection trials and Berlekamp stay in order: each step reads
 * the accept count or the previous discrepancy. MP_CRYPTO_SCA_SHUFFLE
 * reorders support2 slots before collision repair, Reed-Muller symbols,
 * syndromes, Chien positions and the ciphertext comparison.
 */

#include "mask_gadget.c"
#include "mask_sample.c"
#include "mask_decode.c"

static void _sca_squeeze(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1, unsigned len) {
	mp_crypto_mask_keccak_squeeze(ctx, rng, out0, out1, len);
}

static void _sca_dom(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, int dom) {
	uint8_t d;

	if(dom < 0)
		return;
	d = (uint8_t)dom;
	mp_crypto_mask_keccak_absorb(ctx, rng, &d, 0, 1);
}

static void _sca_shake_open(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, unsigned inlen, int dom) {
	mp_crypto_mask_keccak_init(ctx, 136, 0x1fu);
	if(inlen)
		mp_crypto_mask_keccak_absorb(ctx, rng, in0, in1, inlen);
	_sca_dom(ctx, rng, dom);
}

static void _sca_trunc_pair(uint64_t *a, uint64_t *b) {
	unsigned i;

	for(i = _N1N2W; i < _NW; i++)
		a[i] = 0;
	mp_crypto_mask_gap(0, 0);
	for(i = _N1N2W; i < _NW; i++)
		b[i] = 0;
}

static void _sca_codeword(uint64_t *out, const uint8_t *msg) {
	uint8_t rs[_N1];

	memset(out, 0, _NW * 8u);
	_rs_encode(rs, msg);
	_rm_encode(out, rs);
	out[_NW - 1] = 0;
	mp_crypto_mask_gap(rs, sizeof(rs));
}

static void _sca_absorb_vec(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, uint32_t diff[2], const uint64_t *s0, const uint64_t *s1, const uint8_t *ct, unsigned nbytes) {
	unsigned i, nwords, n, k;

	for(i = 0; i < nbytes; i++)
		ws->bytes[i] = (uint8_t)(_byte_at(s0, i) ^ ct[i]);
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < nbytes; i++)
		ws->bytes2[i] = _byte_at(s1, i);
	mp_crypto_mask_gap(0, 0);
	nwords = nbytes >> 2;
	n = nwords + ((nbytes & 3u) ? 1u : 0u);
	_sca_order(ws, rng, n);
	for(k = 0; k < n; k++) {
		unsigned off = _sca_idx(ws, k) << 2;
		uint32_t d[2], o[2];

		d[0] = _sca_pack(ws->bytes, off, nbytes);
		mp_crypto_mask_gap(0, 0);
		d[1] = _sca_pack(ws->bytes2, off, nbytes);
		mp_crypto_mask_or(rng, o, diff, d);
		diff[0] = o[0];
		mp_crypto_mask_gap(0, 0);
		diff[1] = o[1];
	}
	mp_crypto_mask_gap(ws->bytes, nbytes);
	mp_crypto_mask_gap(ws->bytes2, nbytes);
}

static void _sca_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *src, unsigned n) {
	uint8_t r[32];
	unsigned i;

	mp_crypto_mask_fill(rng, r, n);
	for(i = 0; i < n; i++)
		a[i] = (uint8_t)(src[i] ^ r[i]);
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < n; i++)
		b[i] = r[i];
	mp_crypto_mask_gap(r, n);
}

static void _sca_open_bytes(uint8_t *out, const uint8_t *a, const uint8_t *b, unsigned n) {
	unsigned i;

	for(i = 0; i < n; i++)
		out[i] = a[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < n; i++)
		out[i] ^= b[i];
}

static void _sca_open_poly(struct _hqc_ws *ws, uint8_t *out, unsigned nbytes, const uint64_t *a, const uint64_t *b) {
	unsigned w;

	for(w = 0; w < _NW; w++)
		ws->ext[w] = a[w];
	mp_crypto_mask_gap(0, 0);
	for(w = 0; w < _NW; w++)
		ws->ext[w] = mp_ct_barrier64(ws->ext[w] ^ b[w]);
	ws->ext[_NW - 1] &= (uint64_t)_RED;
	_store(out, nbytes, ws->ext);
	mp_crypto_mask_gap(ws->ext, _NW * sizeof(uint64_t));
}

static void _sca_select32(mp_crypto_mask_rng_t *rng, uint8_t *d0, uint8_t *d1, const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1, const uint32_t mask[2]) {
	uint32_t A0[8], A1[8], B0[8], B1[8], O0[8], O1[8];
	unsigned i;

	for(i = 0; i < 8u; i++) {
		A0[i] = mp_ct_load32(a0 + 4u * i);
		B0[i] = mp_ct_load32(b0 + 4u * i);
	}
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < 8u; i++) {
		A1[i] = mp_ct_load32(a1 + 4u * i);
		B1[i] = mp_ct_load32(b1 + 4u * i);
	}
	for(i = 0; i < 8u; i++) {
		uint32_t a[2], b[2], o[2];

		a[0] = A0[i];
		a[1] = A1[i];
		b[0] = B0[i];
		b[1] = B1[i];
		mp_crypto_mask_select(rng, o, mask, a, b);
		O0[i] = o[0];
		O1[i] = o[1];
	}
	for(i = 0; i < 8u; i++)
		mp_ct_store32(d0 + 4u * i, O0[i]);
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < 8u; i++)
		mp_ct_store32(d1 + 4u * i, O1[i]);
	mp_crypto_wipe(A0, sizeof(A0));
	mp_crypto_wipe(A1, sizeof(A1));
	mp_crypto_wipe(B0, sizeof(B0));
	mp_crypto_wipe(B1, sizeof(B1));
	mp_crypto_wipe(O0, sizeof(O0));
	mp_crypto_wipe(O1, sizeof(O1));
}

static void _sca_seeds(mp_crypto_mask_rng_t *rng, const uint8_t *s0, const uint8_t *s1, uint8_t *p0, uint8_t *p1, uint8_t *g0, uint8_t *g1) {
	mp_crypto_mask_keccak_t ctx;

	_sca_shake_open(&ctx, rng, s0, s1, 32, (int)_K);
	_sca_squeeze(&ctx, rng, p0, p1, 32);
	if(g0)
		_sca_squeeze(&ctx, rng, g0, g1, _K);
	mp_crypto_mask_keccak_wipe(&ctx);
}

static void _sca_hash_i(mp_crypto_mask_rng_t *rng, uint8_t *d0, uint8_t *d1, const uint8_t *p0, const uint8_t *p1, unsigned n) {
	mp_crypto_mask_keccak_t ctx;
	uint8_t dom = _DOM_I;

	mp_crypto_mask_keccak_init(&ctx, 72, 0x06u);
	mp_crypto_mask_keccak_absorb(&ctx, rng, p0, p1, 32);
	mp_crypto_mask_keccak_absorb(&ctx, rng, &dom, 0, 1);
	_sca_squeeze(&ctx, rng, d0, d1, n);
	mp_crypto_mask_keccak_wipe(&ctx);
}

static void _sca_hash_g(mp_crypto_mask_rng_t *rng, uint8_t *k0, uint8_t *k1, uint8_t *th0, uint8_t *th1, const uint8_t *H, const uint8_t *m0, const uint8_t *m1, const uint8_t *salt) {
	mp_crypto_mask_keccak_t ctx;
	uint8_t dom = _DOM_G;

	mp_crypto_mask_keccak_init(&ctx, 72, 0x06u);
	mp_crypto_mask_keccak_absorb(&ctx, rng, H, 0, 32);
	mp_crypto_mask_keccak_absorb(&ctx, rng, m0, m1, _K);
	mp_crypto_mask_keccak_absorb(&ctx, rng, salt, 0, MP_CRYPTO_HQC_SALT);
	mp_crypto_mask_keccak_absorb(&ctx, rng, &dom, 0, 1);
	_sca_squeeze(&ctx, rng, k0, k1, 32);
	_sca_squeeze(&ctx, rng, th0, th1, 32);
	mp_crypto_mask_keccak_wipe(&ctx);
}

static void _sca_hash_j(mp_crypto_mask_rng_t *rng, uint8_t *o0, uint8_t *o1, const uint8_t *H, const uint8_t *s0, const uint8_t *s1, const uint8_t *u, const uint8_t *v, const uint8_t *salt) {
	mp_crypto_mask_keccak_t ctx;
	uint8_t dom = _DOM_J;

	mp_crypto_mask_keccak_init(&ctx, 136, 0x06u);
	mp_crypto_mask_keccak_absorb(&ctx, rng, H, 0, 32);
	mp_crypto_mask_keccak_absorb(&ctx, rng, s0, s1, _K);
	mp_crypto_mask_keccak_absorb(&ctx, rng, u, 0, _VEC_N);
	mp_crypto_mask_keccak_absorb(&ctx, rng, v, 0, _VEC_N1N2);
	mp_crypto_mask_keccak_absorb(&ctx, rng, salt, 0, MP_CRYPTO_HQC_SALT);
	mp_crypto_mask_keccak_absorb(&ctx, rng, &dom, 0, 1);
	_sca_squeeze(&ctx, rng, o0, o1, 32);
	mp_crypto_mask_keccak_wipe(&ctx);
}

static void _sca_expand_dk(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *dk0, const uint8_t *dk1, unsigned nbytes) {
	mp_crypto_mask_keccak_t ctx;

	_sca_shake_open(&ctx, rng, dk0, dk1, 32, -1);
	_sca_squeeze(&ctx, rng, ws->sca_rnd[0], ws->sca_rnd[1], nbytes);
	mp_crypto_mask_keccak_wipe(&ctx);
#ifdef MP_HOST_TEST
	if(_hqc_test_stream(ws->sca_rnd[0], nbytes))
		memset(ws->sca_rnd[1], 0, nbytes);
#endif
}

static void _sca_encrypt_fix(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *m0, const uint8_t *m1, const uint8_t *ek, const uint8_t *th0, const uint8_t *th1, uint8_t *opened, const uint8_t *ct, uint32_t diff[2]) {
	mp_crypto_mask_keccak_t ctx;
	unsigned n2 = 4u * _OMEGA_R;
	unsigned ne = 4u * _OMEGA_E;
	unsigned i;

	_sca_shake_open(&ctx, rng, th0, th1, 32, -1);
	_sca_squeeze(&ctx, rng, ws->sca_rnd[0], ws->sca_rnd[1], _SCA_ENC);
	mp_crypto_mask_keccak_wipe(&ctx);
	_sca_sample(ws, rng, ws->sca_rnd[0], ws->sca_rnd[1], ws->v0, ws->v1, _OMEGA_R);
	_xof_init(ws, ek, 32);
	_random(ws, ws->ext);
	_sca_mul_pair(ws, rng, ws->sca_s0, ws->sca_s1, ws->ext, ws->v0, ws->v1);
	_load(ws->ext, ek + 32, _VEC_N);
	_sca_mul_pair(ws, rng, ws->v2, ws->v3, ws->ext, ws->v0, ws->v1);
	_sca_sample(ws, rng, ws->sca_rnd[0] + n2, ws->sca_rnd[1] + n2, ws->v0, ws->v1, _OMEGA_E);
	for(i = 0; i < _NW; i++)
		ws->v2[i] ^= ws->v0[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		ws->v3[i] ^= ws->v1[i];
	_sca_sample(ws, rng, ws->sca_rnd[0] + n2 + ne, ws->sca_rnd[1] + n2 + ne, ws->v0, ws->v1, _OMEGA_R);
	for(i = 0; i < _NW; i++)
		ws->sca_s0[i] ^= ws->v0[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		ws->sca_s1[i] ^= ws->v1[i];
	ws->sca_s0[_NW - 1] &= (uint64_t)_RED;
	mp_crypto_mask_gap(0, 0);
	ws->sca_s1[_NW - 1] &= (uint64_t)_RED;
	_sca_trunc_pair(ws->v2, ws->v3);
	_sca_codeword(ws->ext, m0);
	for(i = 0; i < _N1N2W; i++)
		ws->v2[i] ^= ws->ext[i];
	mp_crypto_mask_gap(0, 0);
	_sca_codeword(ws->ext, m1);
	for(i = 0; i < _N1N2W; i++)
		ws->v3[i] ^= ws->ext[i];
	if(opened) {
		_sca_open_poly(ws, opened, _VEC_N, ws->sca_s0, ws->sca_s1);
		_sca_open_poly(ws, opened + _VEC_N, _VEC_N1N2, ws->v2, ws->v3);
	} else {
		_sca_absorb_vec(ws, rng, diff, ws->sca_s0, ws->sca_s1, ct, _VEC_N);
		_sca_absorb_vec(ws, rng, diff, ws->v2, ws->v3, ct + _VEC_N, _VEC_N1N2);
		MP_CRYPTO_MASK_PROBE(diff[0]);
	}
}

static mp_ret_t _sca_fill_ek(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *seed0, const uint8_t *seed1, uint8_t *ek) {
	uint8_t p0[32], p1[32], d0[64], d1[64];
	uint32_t used[2], by[2], bx[2], fail[2], bad;
	unsigned i;

	_sca_seeds(rng, seed0, seed1, p0, p1, 0, 0);
	_sca_hash_i(rng, d0, d1, p0, p1, 64);
	_sca_expand_dk(ws, rng, d0, d1, _SCA_STREAM);
	_sca_sample1(ws, rng, ws->v0, ws->v1, ws->sca_rnd[0], ws->sca_rnd[1], _SCA_STREAM, 0, used, by);
	_sca_sample1(ws, rng, ws->v2, ws->v3, ws->sca_rnd[0], ws->sca_rnd[1], _SCA_STREAM, used, 0, bx);
	mp_crypto_mask_or(rng, fail, by, bx);
	/* Only the combined key generation status is public. */
	bad = mp_ct_public((fail[0] ^ fail[1]) & 1u);
	if(bad)
		goto done;
	_sca_open_bytes(ek, d0 + 32, d1 + 32, 32);
	_xof_init(ws, ek, 32);
	_random(ws, ws->ext);
	_sca_mul_pair(ws, rng, ws->sca_s0, ws->sca_s1, ws->ext, ws->v0, ws->v1);
	for(i = 0; i < _NW; i++)
		ws->sca_s0[i] ^= ws->v2[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		ws->sca_s1[i] ^= ws->v3[i];
	ws->sca_s0[_NW - 1] &= (uint64_t)_RED;
	mp_crypto_mask_gap(0, 0);
	ws->sca_s1[_NW - 1] &= (uint64_t)_RED;
	_sca_open_poly(ws, ek + 32, _VEC_N, ws->sca_s0, ws->sca_s1);
	mp_ct_public_mem(ek, MP_CRYPTO_HQC_PUB);
done:
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(used, sizeof(used));
	mp_crypto_wipe(by, sizeof(by));
	mp_crypto_wipe(bx, sizeof(bx));
	mp_crypto_wipe(fail, sizeof(fail));
	return(bad ? FALSE : TRUE);
}

static void _sca_store_key(uint8_t *dst, const uint8_t *seed0, const uint8_t *seed1, const uint8_t *ek) {
	uint8_t fresh[64];

	memcpy(fresh, seed0, 32);
	mp_crypto_mask_gap(0, 0);
	memcpy(fresh + 32, seed1, 32);
	memcpy(dst, fresh, 64);
	if(ek)
		memcpy(dst + _OFF_EK, ek, MP_CRYPTO_HQC_PUB);
	mp_crypto_mask_gap(fresh, sizeof(fresh));
}

static mp_ret_t _sca_key_from_seed(struct _hqc_ws *ws, const void *seed, uint8_t *sk, uint8_t *pk) {
	mp_crypto_mask_rng_t rng;
	uint8_t seed0[32], seed1[32];
	mp_ret_t ret;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	_sca_split(&rng, seed0, seed1, seed, 32);
	ret = _sca_fill_ek(ws, &rng, seed0, seed1, ws->bytes);
	if(ret == TRUE) {
		mp_crypto_mask_refresh_bytes(&rng, seed0, seed1, 32);
		_sca_store_key(sk, seed0, seed1, ws->bytes);
		mp_ct_public_mem(sk + _OFF_EK, MP_CRYPTO_HQC_PUB);
		if(pk)
			memcpy(pk, ws->bytes, MP_CRYPTO_HQC_PUB);
	}
	mp_crypto_wipe(seed0, sizeof(seed0));
	mp_crypto_wipe(seed1, sizeof(seed1));
	_sca_wipe_bufs(ws);
	_wipe(ws);
	mp_crypto_mask_stop(&rng);
	return(ret);
}

static mp_ret_t _hqc_keypair_sca(struct _hqc_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_HQC_SEED)
		return(FALSE);
	return(_sca_key_from_seed(ws, seed, priv, pub));
}

#if MP_CRYPTO_SCA_ENCAPS
static unsigned int _hqc_encaps_shares(struct _hqc_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *pub, const uint8_t *m0, const uint8_t *m1, const uint8_t *salt, uint8_t *ss, uint8_t *ct) {
	uint8_t H[32], k0[32], k1[32], th0[32], th1[32];

	_hash_h(H, pub);
	_sca_hash_g(rng, k0, k1, th0, th1, H, m0, m1, salt);
	_sca_encrypt_fix(ws, rng, m0, m1, pub, th0, th1, ct, 0, 0);
	memcpy(ct + _VEC_N + _VEC_N1N2, salt, MP_CRYPTO_HQC_SALT);
	mp_ct_public_mem(ct, MP_CRYPTO_HQC_CT);
	_sca_open_bytes(ss, k0, k1, 32);
	mp_crypto_wipe(H, sizeof(H));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(th0, sizeof(th0));
	mp_crypto_wipe(th1, sizeof(th1));
	return(MP_CRYPTO_HQC_CT);
}

static unsigned int _hqc_encaps_sca(struct _hqc_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	mp_crypto_mask_rng_t rng;
	const uint8_t *in = coins;
	uint8_t m0[32], m1[32];
	unsigned int n;

	if(!pub || !coins || !ss || !ct || coinslen < MP_CRYPTO_HQC_COINS)
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	_sca_split(&rng, m0, m1, in, _K);
	n = _hqc_encaps_shares(ws, &rng, pub, m0, m1, in + _K, ss, ct);
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	_sca_wipe_bufs(ws);
	_wipe(ws);
	mp_crypto_mask_stop(&rng);
	return(n);
}

static unsigned int _hqc_encaps_rng_sca(struct _hqc_ws *ws, const void *pub, uint8_t *ss, uint8_t *ct) {
	mp_crypto_mask_rng_t rng;
	uint8_t m0[32], m1[32], salt[MP_CRYPTO_HQC_SALT];
	unsigned int n = 0;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	if(mp_crypto_rng_bytes(m0, _K) != TRUE)
		goto done;
	mp_crypto_mask_fill(&rng, m1, _K);
	if(mp_crypto_rng_bytes(salt, sizeof(salt)) != TRUE)
		goto done;
	n = _hqc_encaps_shares(ws, &rng, pub, m0, m1, salt, ss, ct);
done:
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(salt, sizeof(salt));
	_sca_wipe_bufs(ws);
	_wipe(ws);
	mp_crypto_mask_stop(&rng);
	return(n);
}
#endif

static mp_bool_t _hqc_decaps_sca(struct _hqc_ws *ws, void *priv, void *priv_out, const void *ct, unsigned int ctlen, uint8_t *ss) {
	mp_crypto_mask_rng_t rng;
	uint8_t *sk = priv;
	const uint8_t *in = ct;
	uint8_t *ek;
	uint8_t seed0[32], seed1[32], p0[32], p1[32], g0[32], g1[32];
	uint8_t d0[64], d1[64], m0[32], m1[32], th0[32], th1[32];
	uint8_t k0[32], k1[32], b0[32], b1[32], o0[32], o1[32];
	uint8_t H[32], salt[MP_CRYPTO_HQC_SALT];
	uint32_t used[2], by[2], bx[2], diff[2], diff2[2];
	uint32_t acc[2], acc2[2], sel[2], mismatch;
	unsigned i;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_HQC_CT)
		return(NO);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	memcpy(seed0, sk, 32);
	mp_crypto_mask_gap(0, 0);
	memcpy(seed1, sk + _OFF_SEED1, 32);
	mp_crypto_mask_refresh_bytes(&rng, seed0, seed1, 32);
	memcpy(salt, in + _VEC_N + _VEC_N1N2, MP_CRYPTO_HQC_SALT);
	_sca_seeds(&rng, seed0, seed1, p0, p1, g0, g1);
	_sca_hash_i(&rng, d0, d1, p0, p1, 64);
#ifdef MP_HOST_TEST
	_hqc_test_full_poison = 1;
#endif
	_sca_expand_dk(ws, &rng, d0, d1, _SCA_STREAM);
#ifdef MP_HOST_TEST
	_hqc_test_full_poison = 0;
#endif
	_sca_sample1(ws, &rng, ws->v0, ws->v1, ws->sca_rnd[0], ws->sca_rnd[1], _SCA_STREAM, 0, used, by);
	_sca_sample1(ws, &rng, ws->v2, ws->v3, ws->sca_rnd[0], ws->sca_rnd[1], _SCA_STREAM, used, 0, bx);
	mp_crypto_mask_or(&rng, diff, by, bx);
	_sca_open_bytes(ws->bytes, d0 + 32, d1 + 32, 32);
	_xof_init(ws, ws->bytes, 32);
	_random(ws, ws->ext);
	_sca_mul_pair(ws, &rng, ws->sca_s0, ws->sca_s1, ws->ext, ws->v0, ws->v1);
	for(i = 0; i < _NW; i++)
		ws->sca_s0[i] ^= ws->v2[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		ws->sca_s1[i] ^= ws->v3[i];
	ws->sca_s0[_NW - 1] &= (uint64_t)_RED;
	mp_crypto_mask_gap(0, 0);
	ws->sca_s1[_NW - 1] &= (uint64_t)_RED;
	_sca_open_poly(ws, ws->bytes + 32, _VEC_N, ws->sca_s0, ws->sca_s1);
	mp_ct_public_mem(ws->bytes, MP_CRYPTO_HQC_PUB);
	/* ek is public. The branch only decides whether to heal the cache. */
	mismatch = mp_ct_public(mp_ct_memneq(ws->bytes, sk + _OFF_EK, MP_CRYPTO_HQC_PUB));
	if(priv_out) {
		ek = (uint8_t *)priv_out + _OFF_EK;
		memcpy(ek, ws->bytes, MP_CRYPTO_HQC_PUB);
	} else {
		ek = sk + _OFF_EK;
		if(mismatch)
			memcpy(ek, ws->bytes, MP_CRYPTO_HQC_PUB);
	}
	diff2[0] = diff[0];
	mp_crypto_mask_gap(0, 0);
	diff2[1] = diff[1];
	mp_crypto_mask_refresh(&rng, diff2);
	_load(ws->ext, in, _VEC_N);
	_sca_mul_pair(ws, &rng, ws->sca_s0, ws->sca_s1, ws->ext, ws->v0, ws->v1);
	_sca_trunc_pair(ws->sca_s0, ws->sca_s1);
	_load(ws->ext, in + _VEC_N, _VEC_N1N2);
	for(i = 0; i < _N1N2W; i++)
		ws->sca_s0[i] ^= ws->ext[i];
	_sca_decode(ws, &rng, m0, m1, ws->sca_s0, ws->sca_s1);
	_hash_h(H, ek);
	_sca_hash_g(&rng, k0, k1, th0, th1, H, m0, m1, salt);
	_sca_encrypt_fix(ws, &rng, m0, m1, ek, th0, th1, 0, in, diff);
	_sca_absorb_vec(ws, &rng, diff2, ws->sca_s0, ws->sca_s1, in, _VEC_N);
	_sca_absorb_vec(ws, &rng, diff2, ws->v2, ws->v3, in + _VEC_N, _VEC_N1N2);
	mp_crypto_mask_zero_mask(&rng, acc, diff);
	mp_crypto_mask_zero_mask(&rng, acc2, diff2);
	sel[0] = 0;
	sel[1] = 0;
	mp_crypto_mask_and(&rng, sel, acc, acc2);
	_sca_hash_j(&rng, b0, b1, H, g0, g1, in, in + _VEC_N, salt);
	_sca_select32(&rng, o0, o1, k0, k1, b0, b1, sel);
	_sca_open_bytes(ss, o0, o1, 32);
	if(priv_out)
		_sca_store_key(priv_out, seed0, seed1, 0);
	else
		_sca_store_key(sk, seed0, seed1, 0);
	mp_crypto_wipe(seed0, sizeof(seed0));
	mp_crypto_wipe(seed1, sizeof(seed1));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(g0, sizeof(g0));
	mp_crypto_wipe(g1, sizeof(g1));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(th0, sizeof(th0));
	mp_crypto_wipe(th1, sizeof(th1));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_wipe(H, sizeof(H));
	mp_crypto_wipe(salt, sizeof(salt));
	mp_crypto_wipe(used, sizeof(used));
	mp_crypto_wipe(by, sizeof(by));
	mp_crypto_wipe(bx, sizeof(bx));
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(diff2, sizeof(diff2));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(acc2, sizeof(acc2));
	mp_crypto_wipe(sel, sizeof(sel));
	_sca_wipe_bufs(ws);
	_wipe(ws);
	mp_crypto_mask_stop(&rng);
	return(YES);
}

mp_ret_t mp_crypto_hqc_priv_import(void *priv, unsigned int privsize, const void *plain, unsigned int plainlen) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _hqc_ws *ws;
	mp_ret_t ret;

	if(!priv || !plain || privsize < MP_CRYPTO_HQC_PRIV || plainlen < MP_CRYPTO_HQC_PRIV_PLAIN)
		return(FALSE);
	/* The seed is split into locals before priv is written, so the same
	 * pointer is the 32-byte seed followed by bytes this call overwrites. */
	if(plain != priv && _hqc_overlap(plain, MP_CRYPTO_HQC_PRIV_PLAIN, priv, MP_CRYPTO_HQC_PRIV))
		return(FALSE);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	ws = &_hqc_ws[slot];
	ret = _sca_key_from_seed(ws, plain, priv, 0);
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(ret);
}

mp_ret_t mp_crypto_hqc_priv_export(const void *priv, unsigned int privlen, void *plain, unsigned int plainsize) {
	const uint8_t *sk = priv;
	mp_crypto_lock_t key;
	unsigned int slot;

	if(!priv || !plain || privlen != MP_CRYPTO_HQC_PRIV || plainsize < MP_CRYPTO_HQC_PRIV_PLAIN)
		return(FALSE);
	if(_hqc_overlap(priv, MP_CRYPTO_HQC_PRIV, plain, MP_CRYPTO_HQC_PRIV_PLAIN))
		return(FALSE);
	key = mp_crypto_pool_take(&_hqc_pool, &slot);
	_sca_open_bytes(plain, sk, sk + _OFF_SEED1, 32);
	mp_crypto_pool_give(&_hqc_pool, slot, key);
	return(TRUE);
}

