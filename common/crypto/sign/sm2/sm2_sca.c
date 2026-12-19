/* Included by sm2.c only when MP_CRYPTO_SCA is set.
 * Same gadgets as ECDSA P-256, on the SM2 equation: Boolean shares of the
 * scalar, mp_crypto_mask_b2a_wide into additive shares, two blinded base
 * ladders, and s from those shares. k is not recombined. A 256-bit mask is
 * below 2n, so the refresh subtracts n once. */

/* One b2a_wide holds bits + 64 + 1 in at most 24 words: 672 bits, 84 bytes. */
#define _SCA_ONE_MAX 64u

static void sc_inv(uint32_t *r, const uint32_t *a) {
	if(mp_crypto_bn_modinv(r, a, curve()->n, L) != TRUE)
		mp_crypto_bn_zero(r, L);
}

static void b_refresh(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t s[2];

		s[0] = a[i];
		s[1] = b[i];
		mp_crypto_mask_refresh(rng, s);
		a[i] = (uint8_t)s[0];
		b[i] = (uint8_t)s[1];
	}
}

static void b_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *src, unsigned int n) {
	unsigned int i;

	mp_crypto_mask_fill(rng, b, n);
	for(i = 0; i < n; i++)
		a[i] = (uint8_t)(src[i] ^ b[i]);
	b_refresh(rng, a, b, n);
}

static void shares_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t na[2], nb[2], t[2];

	na[0] = ~a[0];
	na[1] = a[1];
	nb[0] = ~b[0];
	nb[1] = b[1];
	mp_crypto_mask_and(rng, t, na, nb);
	z[0] = ~t[0];
	z[1] = t[1];
	mp_crypto_wipe(na, sizeof(na));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(t, sizeof(t));
}

static void shares_is_zero(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2]) {
	uint32_t y[2], t[2];
	unsigned int sh;

	y[0] = ~x[0];
	y[1] = x[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	z[0] = y[0] & 1u;
	z[1] = y[1] & 1u;
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
}

static uint32_t be_shares_zero(mp_crypto_mask_rng_t *rng, const uint8_t *a, const uint8_t *b) {
	uint32_t acc[2], w[2], z[2];
	uint32_t bit;
	unsigned int i;

	acc[0] = 0;
	acc[1] = 0;
	mp_crypto_mask_refresh(rng, acc);
	for(i = 0; i < B; i++) {
		w[0] = a[i];
		w[1] = b[i];
		shares_or(rng, acc, acc, w);
	}
	shares_is_zero(rng, z, acc);
	bit = mp_ct_public((mp_ct_barrier(z[0]) ^ mp_ct_barrier(z[1])) & 1u);
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(z, sizeof(z));
	return(bit);
}

/* d0 += r, d1 -= r mod n, and a Boolean refresh of the encoding. Same d.
 * The mask is 256 bits. n > 2^255, so one subtraction of n is the reduction. */
static void shares_refresh(mp_crypto_mask_rng_t *rng, uint32_t d0[L], uint32_t d1[L], uint8_t *x0, uint8_t *x1) {
	uint32_t r[L];

	mp_crypto_mask_fill(rng, (uint8_t *)r, sizeof(r));
	sc_reduce(r, r);
	sc_add(d0, d0, r);
	sc_sub(d1, d1, r);
	b_refresh(rng, x0, x1, B);
	mp_crypto_wipe(r, sizeof(r));
}

/* 1 when 1 + d0 + d1 ≡ 0 (mod n), that is d ≡ n-1. The sum is wiped.
 * Only the caller opens the bit. */
static uint32_t shares_nm1(const uint32_t d0[L], const uint32_t d1[L]) {
	uint32_t one[L], s[L], t[L], z;

	mp_crypto_bn_zero(one, L);
	one[0] = 1;
	sc_add(s, d0, one);
	sc_add(t, s, d1);
	z = limb_zero(t);
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(t, sizeof(t));
	return(z);
}

static void pow2_mod_n(uint32_t out[L], unsigned int exp) {
	unsigned int i;

	mp_crypto_bn_zero(out, L);
	out[0] = 1;
	for(i = 0; i < exp; i++)
		sc_add(out, out, out);
}

static int shares_mod_n(mp_crypto_mask_rng_t *rng, uint32_t d0[L], uint32_t d1[L], const uint32_t *b0, const uint32_t *b1, unsigned int vwords, unsigned int bits) {
	uint32_t a0[MP_CRYPTO_MASK_WIDE_MAX], a1[MP_CRYPTO_MASK_WIDE_MAX];
	uint32_t s0[L], s1[L], off[L];
	unsigned int words, i;

	words = (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) >> 5;
	if(!bits || words > MP_CRYPTO_MASK_WIDE_MAX || (words << 5) < bits + MP_CRYPTO_MASK_WIDE_PAD + 1u)
		return(0);
	for(i = 0; i < words; i++) {
		a0[i] = i < vwords ? b0[i] : 0;
		a1[i] = i < vwords ? b1[i] : 0;
	}
	if(mp_crypto_mask_b2a_wide(rng, a0, a1, bits, words) != TRUE) {
		mp_crypto_wipe(a0, sizeof(a0));
		mp_crypto_wipe(a1, sizeof(a1));
		return(0);
	}
	mp_crypto_bn_mod(s0, a0, (int)words, curve()->n, L);
	mp_crypto_bn_mod(s1, a1, (int)words, curve()->n, L);
	pow2_mod_n(off, bits + MP_CRYPTO_MASK_WIDE_PAD);
	mp_crypto_bn_copy(d0, s0, L);
	sc_sub(d1, s1, off);
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(off, sizeof(off));
	return(1);
}

static void bytes_to_limbs(uint32_t *w0, uint32_t *w1, const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int vwords) {
	unsigned int i;

	for(i = 0; i < vwords; i++) {
		w0[i] = 0;
		w1[i] = 0;
	}
	for(i = 0; i < nbytes; i++) {
		unsigned int from = nbytes - 1u - i;
		unsigned int wi = from >> 2;
		unsigned int sh = (from & 3u) << 3;

		w0[wi] |= (uint32_t)b0[i] << sh;
		w1[wi] |= (uint32_t)b1[i] << sh;
	}
}

static int reduce_chunk(mp_crypto_mask_rng_t *rng, uint32_t d0[L], uint32_t d1[L], const uint8_t *be, unsigned int nlen) {
	uint8_t s0[64], s1[64];
	uint32_t limb0[16], limb1[16];
	unsigned int vwords;
	int ok;

	if(!nlen || nlen > _SCA_ONE_MAX)
		return(0);
	b_split(rng, s0, s1, be, nlen);
	vwords = (nlen + 3u) >> 2;
	bytes_to_limbs(limb0, limb1, s0, s1, nlen, vwords);
	ok = shares_mod_n(rng, d0, d1, limb0, limb1, vwords, nlen << 3);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(limb0, sizeof(limb0));
	mp_crypto_wipe(limb1, sizeof(limb1));
	return(ok);
}

/* Big-endian integer to additive shares mod n. At most 64 bytes: one
 * b2a_wide holds a 512-bit integer. */
static int reduce_be(mp_crypto_mask_rng_t *rng, uint32_t d0[L], uint32_t d1[L], const uint8_t *be, unsigned int nlen) {
	if(nlen > _SCA_ONE_MAX)
		nlen = _SCA_ONE_MAX;
	return(reduce_chunk(rng, d0, d1, be, nlen));
}

static void limb_a2b(mp_crypto_mask_rng_t *rng, uint32_t out[2], uint32_t v) {
	out[0] = v;
	out[1] = 0;
	mp_crypto_mask_a2b(rng, out, 32);
}

static void sub_limb(mp_crypto_mask_rng_t *rng, uint32_t diff[2], uint32_t borrow[2], const uint32_t x[2], uint32_t ypub) {
	uint32_t y[2], ny[2], one[2], cin[2];
	uint64_t xs[2], ns[2], cs[2], ss[2];

	y[0] = ypub;
	y[1] = 0;
	mp_crypto_mask_refresh(rng, y);
	ny[0] = ~y[0];
	ny[1] = y[1];
	one[0] = 1u;
	one[1] = 0;
	mp_crypto_mask_sub(rng, cin, one, borrow);
	xs[0] = x[0];
	xs[1] = x[1];
	ns[0] = ny[0];
	ns[1] = ny[1];
	cs[0] = cin[0];
	cs[1] = cin[1];
	mp_crypto_mask_add64(rng, ss, xs, ns);
	mp_crypto_mask_add64(rng, ss, ss, cs);
	diff[0] = (uint32_t)ss[0];
	diff[1] = (uint32_t)ss[1];
	borrow[0] = (uint32_t)(ss[0] >> 32) ^ 1u;
	borrow[1] = (uint32_t)(ss[1] >> 32);
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(ny, sizeof(ny));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(cin, sizeof(cin));
}

/* int2octets(d0+d1 mod n) as Boolean shares. d0 and d1 are not added in the clear.
 * MP_CRYPTO_SCA_SHUFFLE picks the limb order of the arithmetic-to-Boolean step.
 * The carry chain and the subtraction of n stay in limb order. */
static void arith_to_be(mp_crypto_mask_rng_t *rng, uint8_t x0[B], uint8_t x1[B], const uint32_t d0[L], const uint32_t d1[L]) {
	uint32_t a[L][2], b[L][2], sum[L + 1][2], diff[L + 1][2];
	uint32_t borrow[2], nb[2], keep[2];
	uint16_t perm[L];
	int i;

	for(i = 0; i < L; i++)
		perm[i] = (uint16_t)i;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, L);
#endif
	for(i = 0; i < L; i++) {
		unsigned int j = perm[i];

		limb_a2b(rng, a[j], d0[j]);
		limb_a2b(rng, b[j], d1[j]);
	}
	{
		uint64_t c0 = 0, c1 = 0;

		for(i = 0; i < L; i++) {
			uint64_t x[2], y[2], s[2], cin[2];

			x[0] = a[i][0];
			x[1] = a[i][1];
			y[0] = b[i][0];
			y[1] = b[i][1];
			mp_crypto_mask_add64(rng, s, x, y);
			cin[0] = c0;
			cin[1] = c1;
			mp_crypto_mask_add64(rng, s, s, cin);
			sum[i][0] = (uint32_t)s[0];
			sum[i][1] = (uint32_t)s[1];
			c0 = s[0] >> 32;
			c1 = s[1] >> 32;
		}
		sum[L][0] = (uint32_t)c0;
		sum[L][1] = (uint32_t)c1;
	}
	borrow[0] = 0;
	borrow[1] = 0;
	for(i = 0; i < L; i++)
		sub_limb(rng, diff[i], borrow, sum[i], curve()->n[i]);
	sub_limb(rng, diff[L], borrow, sum[L], 0);
	nb[0] = borrow[0] ^ 1u;
	nb[1] = borrow[1];
	mp_crypto_mask_zero_mask(rng, keep, nb);
	for(i = 0; i < L; i++) {
		uint32_t inv[2], ks[2], kd[2];

		inv[0] = ~keep[0];
		inv[1] = keep[1];
		mp_crypto_mask_and(rng, ks, sum[i], keep);
		mp_crypto_mask_and(rng, kd, diff[i], inv);
		sum[i][0] = ks[0] ^ kd[0];
		sum[i][1] = ks[1] ^ kd[1];
		mp_crypto_wipe(inv, sizeof(inv));
		mp_crypto_wipe(ks, sizeof(ks));
		mp_crypto_wipe(kd, sizeof(kd));
	}
	for(i = 0; i < L; i++) {
		unsigned int o = (unsigned int)((B - 4) - 4 * i);

		x0[o] = (uint8_t)(sum[i][0] >> 24);
		x0[o + 1] = (uint8_t)(sum[i][0] >> 16);
		x0[o + 2] = (uint8_t)(sum[i][0] >> 8);
		x0[o + 3] = (uint8_t)sum[i][0];
		x1[o] = (uint8_t)(sum[i][1] >> 24);
		x1[o + 1] = (uint8_t)(sum[i][1] >> 16);
		x1[o + 2] = (uint8_t)(sum[i][1] >> 8);
		x1[o + 3] = (uint8_t)sum[i][1];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(sum, sizeof(sum));
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(borrow, sizeof(borrow));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(keep, sizeof(keep));
	mp_crypto_wipe(perm, sizeof(perm));
}

/* s = (1+d)^{-1} (k - r*d). t = (1+d)*b is opened; d and k are not.
 * k0 and k1 are not added. r+k ≡ 0 implies this s is 0 when 1+d is invertible. */
static void s_blinded(uint32_t s[L], const uint32_t k0[L], const uint32_t k1[L], const uint32_t r[L], const uint32_t d0[L], const uint32_t d1[L], mp_crypto_mask_rng_t *rng) {
	uint32_t b[L], t[L], db0[L], db1[L], one[L];
	uint32_t inv[L], rd0[L], rd1[L], n0[L], n1[L], s0[L], s1[L];
	uint8_t raw[B];
	unsigned int first = 0;

	mp_crypto_mask_fill(rng, raw, B);
	mp_crypto_bn_from_be(b, L, raw, B);
	sc_reduce(b, b);
	mp_crypto_bn_zero(one, L);
	one[0] = 1;
	limb_cmov(b, one, limb_zero(b));
	sc_mul(db0, d0, b);
	sc_mul(db1, d1, b);
	sc_add(t, db0, db1);
	sc_add(t, t, b);
	mp_ct_public_mem(t, sizeof(t));
	sc_inv(inv, t);
	sc_mul(inv, inv, b);
#if MP_CRYPTO_SCA_SHUFFLE
	{
		uint16_t perm[2];

		mp_crypto_mask_shuffle(rng, perm, 2);
		first = perm[0];
	}
#endif
	if(first == 0) {
		sc_mul(rd0, r, d0);
		sc_mul(rd1, r, d1);
	}
	else {
		sc_mul(rd1, r, d1);
		sc_mul(rd0, r, d0);
	}
	MP_CRYPTO_MASK_PROBE(rd0[0]);
	MP_CRYPTO_MASK_PROBE(rd1[0]);
	sc_sub(n0, k0, rd0);
	sc_sub(n1, k1, rd1);
	sc_mul(s0, inv, n0);
	sc_mul(s1, inv, n1);
	sc_add(s, s0, s1);
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(db0, sizeof(db0));
	mp_crypto_wipe(db1, sizeof(db1));
	mp_crypto_wipe(inv, sizeof(inv));
	mp_crypto_wipe(rd0, sizeof(rd0));
	mp_crypto_wipe(rd1, sizeof(rd1));
	mp_crypto_wipe(n0, sizeof(n0));
	mp_crypto_wipe(n1, sizeof(n1));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
}

#define _D0 0
#define _D1 B
#define _X0 (B + B)
#define _X1 (B + B + B)
#define _PK (B + B + B + B)

static void load_shares(const uint8_t *priv, uint32_t d0[L], uint32_t d1[L], uint8_t x0[B], uint8_t x1[B], uint8_t pub[MP_CRYPTO_SM2_PUB]) {
	memcpy(d0, priv + _D0, B);
	memcpy(d1, priv + _D1, B);
	memcpy(x0, priv + _X0, B);
	memcpy(x1, priv + _X1, B);
	memcpy(pub, priv + _PK, MP_CRYPTO_SM2_PUB);
}

static void commit_shares(uint8_t *priv, const uint32_t d0[L], const uint32_t d1[L], const uint8_t x0[B], const uint8_t x1[B], const uint8_t pub[MP_CRYPTO_SM2_PUB]) {
	uint8_t out[MP_CRYPTO_SM2_PRIV];

	memcpy(out + _D0, d0, B);
	memcpy(out + _D1, d1, B);
	memcpy(out + _X0, x0, B);
	memcpy(out + _X1, x1, B);
	memcpy(out + _PK, pub, MP_CRYPTO_SM2_PUB);
	memcpy(priv, out, sizeof(out));
	mp_crypto_wipe(out, sizeof(out));
}

static mp_ret_t seal_d(mp_crypto_lock_t *bn, mp_crypto_mask_rng_t *rng, const uint32_t d0[L], const uint32_t d1[L], uint8_t *priv, uint8_t *pub) {
	uint8_t x0[B], x1[B], pk[MP_CRYPTO_SM2_PUB];
	mp_ret_t ret = FALSE;

	arith_to_be(rng, x0, x1, d0, d1);
	if(mp_ct_public(be_shares_zero(rng, x0, x1) | shares_nm1(d0, d1)))
		goto out;
	mp_crypto_bn_leave(*bn);
	if(mp_crypto_weierstrass_base_shares(curve(), d0, d1, rng, pk, pk + B) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	mp_ct_public_mem(pk, sizeof(pk));
	commit_shares(priv, d0, d1, x0, x1, pk);
	if(pub)
		memcpy(pub, pk, MP_CRYPTO_SM2_PUB);
	ret = TRUE;
out:
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(pk, sizeof(pk));
	return(ret);
}

#undef _SCA_ONE_MAX
#undef _D0
#undef _D1
#undef _X0
#undef _X1
#undef _PK
