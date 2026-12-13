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
 * The stored key is seed0 || seed1 || ek. ek is the public key and is not
 * exported. Rejection trials and Berlekamp stay in order: each step reads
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

static void _sca_absorb_vec(mp_crypto_mask_rng_t *rng, uint32_t diff[2], const uint64_t *s0, const uint64_t *s1, const uint8_t *ct, unsigned nbytes) {
	unsigned i, nwords, n, k;

	for(i = 0; i < nbytes; i++)
		_bytes[i] = (uint8_t)(_byte_at(s0, i) ^ ct[i]);
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < nbytes; i++)
		_bytes2[i] = _byte_at(s1, i);
	mp_crypto_mask_gap(0, 0);
	nwords = nbytes >> 2;
	n = nwords + ((nbytes & 3u) ? 1u : 0u);
	_sca_order(rng, n);
	for(k = 0; k < n; k++) {
		unsigned off = _sca_idx(k) << 2;
		uint32_t d[2], o[2];

		d[0] = _sca_pack(_bytes, off, nbytes);
		mp_crypto_mask_gap(0, 0);
		d[1] = _sca_pack(_bytes2, off, nbytes);
		mp_crypto_mask_or(rng, o, diff, d);
		diff[0] = o[0];
		mp_crypto_mask_gap(0, 0);
		diff[1] = o[1];
	}
	mp_crypto_mask_gap(_bytes, nbytes);
	mp_crypto_mask_gap(_bytes2, nbytes);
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

static void _sca_open_poly(uint8_t *out, unsigned nbytes, const uint64_t *a, const uint64_t *b) {
	unsigned w;

	for(w = 0; w < _NW; w++)
		_ext[w] = a[w];
	mp_crypto_mask_gap(0, 0);
	for(w = 0; w < _NW; w++)
		_ext[w] = mp_ct_barrier64(_ext[w] ^ b[w]);
	_ext[_NW - 1] &= (uint64_t)_RED;
	_store(out, nbytes, _ext);
	mp_crypto_mask_gap(_ext, _NW * sizeof(uint64_t));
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

static void _sca_expand_dk(mp_crypto_mask_rng_t *rng, const uint8_t *dk0, const uint8_t *dk1, unsigned nbytes) {
	mp_crypto_mask_keccak_t ctx;

	_sca_shake_open(&ctx, rng, dk0, dk1, 32, -1);
	_sca_squeeze(&ctx, rng, _sca_rnd[0], _sca_rnd[1], nbytes);
	mp_crypto_mask_keccak_wipe(&ctx);
#ifdef MP_HOST_TEST
	if(_hqc_test_stream(_sca_rnd[0], nbytes))
		memset(_sca_rnd[1], 0, nbytes);
#endif
}

static void _sca_encrypt_fix(mp_crypto_mask_rng_t *rng, const uint8_t *m0, const uint8_t *m1, const uint8_t *ek, const uint8_t *th0, const uint8_t *th1, uint8_t *opened, const uint8_t *ct, uint32_t diff[2]) {
	mp_crypto_mask_keccak_t ctx;
	unsigned n2 = 4u * _OMEGA_R;
	unsigned ne = 4u * _OMEGA_E;
	unsigned i;

	_sca_shake_open(&ctx, rng, th0, th1, 32, -1);
	_sca_squeeze(&ctx, rng, _sca_rnd[0], _sca_rnd[1], _SCA_ENC);
	mp_crypto_mask_keccak_wipe(&ctx);
	_sca_sample(rng, _sca_rnd[0], _sca_rnd[1], _v0, _v1, _OMEGA_R);
	_xof_init(ek, 32);
	_random(_ext);
	_sca_mul_pair(rng, _sca_s0, _sca_s1, _ext, _v0, _v1);
	_load(_ext, ek + 32, _VEC_N);
	_sca_mul_pair(rng, _v2, _v3, _ext, _v0, _v1);
	_sca_sample(rng, _sca_rnd[0] + n2, _sca_rnd[1] + n2, _v0, _v1, _OMEGA_E);
	for(i = 0; i < _NW; i++)
		_v2[i] ^= _v0[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		_v3[i] ^= _v1[i];
	_sca_sample(rng, _sca_rnd[0] + n2 + ne, _sca_rnd[1] + n2 + ne, _v0, _v1, _OMEGA_R);
	for(i = 0; i < _NW; i++)
		_sca_s0[i] ^= _v0[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		_sca_s1[i] ^= _v1[i];
	_sca_s0[_NW - 1] &= (uint64_t)_RED;
	mp_crypto_mask_gap(0, 0);
	_sca_s1[_NW - 1] &= (uint64_t)_RED;
	_sca_trunc_pair(_v2, _v3);
	_sca_codeword(_ext, m0);
	for(i = 0; i < _N1N2W; i++)
		_v2[i] ^= _ext[i];
	mp_crypto_mask_gap(0, 0);
	_sca_codeword(_ext, m1);
	for(i = 0; i < _N1N2W; i++)
		_v3[i] ^= _ext[i];
	if(opened) {
		_sca_open_poly(opened, _VEC_N, _sca_s0, _sca_s1);
		_sca_open_poly(opened + _VEC_N, _VEC_N1N2, _v2, _v3);
	} else {
		_sca_absorb_vec(rng, diff, _sca_s0, _sca_s1, ct, _VEC_N);
		_sca_absorb_vec(rng, diff, _v2, _v3, ct + _VEC_N, _VEC_N1N2);
		MP_CRYPTO_MASK_PROBE(diff[0]);
	}
}

static mp_ret_t _sca_fill_ek(mp_crypto_mask_rng_t *rng, const uint8_t *seed0, const uint8_t *seed1, uint8_t *ek) {
	uint8_t p0[32], p1[32], d0[64], d1[64];
	uint32_t used[2], by[2], bx[2], fail[2], bad;
	unsigned i;

	_sca_seeds(rng, seed0, seed1, p0, p1, 0, 0);
	_sca_hash_i(rng, d0, d1, p0, p1, 64);
	_sca_expand_dk(rng, d0, d1, _SCA_STREAM);
	_sca_sample1(rng, _v0, _v1, _sca_rnd[0], _sca_rnd[1], _SCA_STREAM, 0, used, by);
	_sca_sample1(rng, _v2, _v3, _sca_rnd[0], _sca_rnd[1], _SCA_STREAM, used, 0, bx);
	mp_crypto_mask_or(rng, fail, by, bx);
	/* Only the combined key generation status is public. */
	bad = mp_ct_public((fail[0] ^ fail[1]) & 1u);
	if(bad)
		goto done;
	_sca_open_bytes(ek, d0 + 32, d1 + 32, 32);
	_xof_init(ek, 32);
	_random(_ext);
	_sca_mul_pair(rng, _sca_s0, _sca_s1, _ext, _v0, _v1);
	for(i = 0; i < _NW; i++)
		_sca_s0[i] ^= _v2[i];
	mp_crypto_mask_gap(0, 0);
	for(i = 0; i < _NW; i++)
		_sca_s1[i] ^= _v3[i];
	_sca_s0[_NW - 1] &= (uint64_t)_RED;
	mp_crypto_mask_gap(0, 0);
	_sca_s1[_NW - 1] &= (uint64_t)_RED;
	_sca_open_poly(ek + 32, _VEC_N, _sca_s0, _sca_s1);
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

static mp_ret_t _sca_key_from_seed(const void *seed, uint8_t *sk, uint8_t *pk) {
	mp_crypto_mask_rng_t rng;
	uint8_t seed0[32], seed1[32];
	mp_ret_t ret;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	_sca_split(&rng, seed0, seed1, seed, 32);
	ret = _sca_fill_ek(&rng, seed0, seed1, _bytes);
	if(ret == TRUE) {
		mp_crypto_mask_refresh_bytes(&rng, seed0, seed1, 32);
		_sca_store_key(sk, seed0, seed1, _bytes);
		mp_ct_public_mem(sk + _OFF_EK, MP_CRYPTO_HQC_PUB);
		if(pk)
			memcpy(pk, _bytes, MP_CRYPTO_HQC_PUB);
	}
	mp_crypto_wipe(seed0, sizeof(seed0));
	mp_crypto_wipe(seed1, sizeof(seed1));
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
	return(ret);
}

static mp_ret_t _hqc_keypair_sca(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_HQC_SEED)
		return(FALSE);
	return(_sca_key_from_seed(seed, priv, pub));
}

#if MP_CRYPTO_SCA_ENCAPS
static unsigned int _hqc_encaps_shares(mp_crypto_mask_rng_t *rng, const uint8_t *pub, const uint8_t *m0, const uint8_t *m1, const uint8_t *salt, uint8_t *ss, uint8_t *ct) {
	uint8_t H[32], k0[32], k1[32], th0[32], th1[32];

	_hash_h(H, pub);
	_sca_hash_g(rng, k0, k1, th0, th1, H, m0, m1, salt);
	_sca_encrypt_fix(rng, m0, m1, pub, th0, th1, ct, 0, 0);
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

static unsigned int _hqc_encaps_sca(const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	mp_crypto_mask_rng_t rng;
	const uint8_t *in = coins;
	uint8_t m0[32], m1[32];
	unsigned int n;

	if(!pub || !coins || !ss || !ct || coinslen < MP_CRYPTO_HQC_COINS)
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	_sca_split(&rng, m0, m1, in, _K);
	n = _hqc_encaps_shares(&rng, pub, m0, m1, in + _K, ss, ct);
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
	return(n);
}

static unsigned int _hqc_encaps_rng_sca(const void *pub, uint8_t *ss, uint8_t *ct) {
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
	n = _hqc_encaps_shares(&rng, pub, m0, m1, salt, ss, ct);
done:
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(salt, sizeof(salt));
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
	return(n);
}
#endif

static mp_bool_t _hqc_decaps_sca(void *priv, void *priv_out, const void *ct, unsigned int ctlen, uint8_t *ss) {
	mp_crypto_mask_rng_t rng;
	uint8_t *sk = priv;
	const uint8_t *in = ct;
	const uint8_t *ek;
	uint8_t seed0[32], seed1[32], p0[32], p1[32], g0[32], g1[32];
	uint8_t dk0[32], dk1[32], m0[32], m1[32], th0[32], th1[32];
	uint8_t k0[32], k1[32], b0[32], b1[32], o0[32], o1[32];
	uint8_t H[32], salt[MP_CRYPTO_HQC_SALT];
	uint32_t diff[2], sel[2];
	unsigned i;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_HQC_CT)
		return(NO);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(NO);
	ek = sk + _OFF_EK;
	memcpy(seed0, sk, 32);
	mp_crypto_mask_gap(0, 0);
	memcpy(seed1, sk + _OFF_SEED1, 32);
	mp_crypto_mask_refresh_bytes(&rng, seed0, seed1, 32);
	memcpy(salt, in + _VEC_N + _VEC_N1N2, MP_CRYPTO_HQC_SALT);
	_sca_seeds(&rng, seed0, seed1, p0, p1, g0, g1);
	_sca_hash_i(&rng, dk0, dk1, p0, p1, 32);
	_sca_expand_dk(&rng, dk0, dk1, _TRIALS * 3u);
	_sca_sample1(&rng, _v0, _v1, _sca_rnd[0], _sca_rnd[1], _TRIALS * 3u, 0, 0, diff);
	_load(_ext, in, _VEC_N);
	_sca_mul_pair(&rng, _sca_s0, _sca_s1, _ext, _v0, _v1);
	_sca_trunc_pair(_sca_s0, _sca_s1);
	_load(_ext, in + _VEC_N, _VEC_N1N2);
	for(i = 0; i < _N1N2W; i++)
		_sca_s0[i] ^= _ext[i];
	_sca_decode(&rng, m0, m1, _sca_s0, _sca_s1);
	_hash_h(H, ek);
	_sca_hash_g(&rng, k0, k1, th0, th1, H, m0, m1, salt);
	_sca_encrypt_fix(&rng, m0, m1, ek, th0, th1, 0, in, diff);
	mp_crypto_mask_nz_mask(&rng, sel, diff);
	_sca_hash_j(&rng, b0, b1, H, g0, g1, in, in + _VEC_N, salt);
	_sca_select32(&rng, o0, o1, b0, b1, k0, k1, sel);
	_sca_open_bytes(ss, o0, o1, 32);
	if(priv_out)
		_sca_store_key(priv_out, seed0, seed1, ek);
	else
		_sca_store_key(sk, seed0, seed1, 0);
	mp_crypto_wipe(seed0, sizeof(seed0));
	mp_crypto_wipe(seed1, sizeof(seed1));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(g0, sizeof(g0));
	mp_crypto_wipe(g1, sizeof(g1));
	mp_crypto_wipe(dk0, sizeof(dk0));
	mp_crypto_wipe(dk1, sizeof(dk1));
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
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(sel, sizeof(sel));
	_sca_wipe_bufs();
	_wipe();
	mp_crypto_mask_stop(&rng);
	return(YES);
}

mp_ret_t mp_crypto_hqc_priv_import(void *priv, unsigned int privsize, const void *plain, unsigned int plainlen) {
	mp_crypto_lock_t key;
	mp_ret_t ret;

	if(!priv || !plain || privsize < MP_CRYPTO_HQC_PRIV || plainlen < MP_CRYPTO_HQC_PRIV_PLAIN)
		return(FALSE);
	key = mp_crypto_lock();
	ret = _sca_key_from_seed(plain, priv, 0);
	mp_crypto_unlock(key);
	return(ret);
}

mp_ret_t mp_crypto_hqc_priv_export(const void *priv, unsigned int privlen, void *plain, unsigned int plainsize) {
	const uint8_t *sk = priv;

	if(!priv || !plain || privlen != MP_CRYPTO_HQC_PRIV || plainsize < MP_CRYPTO_HQC_PRIV_PLAIN)
		return(FALSE);
	_sca_open_bytes(plain, sk, sk + _OFF_SEED1, 32);
	return(TRUE);
}

