/* Included by ecdsa_p521.c only when MP_CRYPTO_SCA is set.
 * Boolean shares through HMAC-SHA-512,
 * mp_crypto_mask_b2a_wide into additive shares, two blinded base ladders,
 * and s from those shares. k and d are not recombined. */

/* Octet width of a scalar. The order itself is 521 bits; the top seven bits of a reduced encoding are zero. */
#define NB (Q * 8)
#define HBLOCK 128
/* One b2a_wide holds bits + 64 + 1 in at most 24 words: 672 bits, 84 bytes. */
#define _SCA_ONE_MAX 84u

static void sc_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_sub_mod(r, a, b, curve()->n, L);
}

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

/* H((K^opad) || H((K^ipad) || m)). K and m stay two shares; so does the tag. */
static void hmac512(mp_crypto_mask_rng_t *rng, const uint8_t k0[H], const uint8_t k1[H], const uint8_t *m0, const uint8_t *m1, unsigned int mlen, uint8_t o0[H], uint8_t o1[H]) {
	mp_crypto_mask_sha512_t st;
	uint8_t ip0[HBLOCK], ip1[HBLOCK], op0[HBLOCK], op1[HBLOCK];
	uint8_t in0[H], in1[H];
	unsigned int i;

	for(i = 0; i < H; i++) {
		ip0[i] = (uint8_t)(k0[i] ^ 0x36);
		ip1[i] = k1[i];
		op0[i] = (uint8_t)(k0[i] ^ 0x5c);
		op1[i] = k1[i];
	}
	mp_crypto_mask_fill(rng, ip1 + H, HBLOCK - H);
	mp_crypto_mask_fill(rng, op1 + H, HBLOCK - H);
	for(i = H; i < HBLOCK; i++) {
		ip0[i] = (uint8_t)(0x36 ^ ip1[i]);
		op0[i] = (uint8_t)(0x5c ^ op1[i]);
	}
	b_refresh(rng, ip0, ip1, HBLOCK);
	b_refresh(rng, op0, op1, HBLOCK);
	mp_crypto_mask_sha512_init(&st, H);
	mp_crypto_mask_sha512_update(&st, rng, ip0, ip1, HBLOCK);
	if(mlen)
		mp_crypto_mask_sha512_update(&st, rng, m0, m1, mlen);
	mp_crypto_mask_sha512_final(&st, rng, in0, in1);
	b_refresh(rng, in0, in1, H);
	mp_crypto_mask_sha512_init(&st, H);
	mp_crypto_mask_sha512_update(&st, rng, op0, op1, HBLOCK);
	mp_crypto_mask_sha512_update(&st, rng, in0, in1, H);
	mp_crypto_mask_sha512_final(&st, rng, o0, o1);
	mp_crypto_wipe(ip0, sizeof(ip0));
	mp_crypto_wipe(ip1, sizeof(ip1));
	mp_crypto_wipe(op0, sizeof(op0));
	mp_crypto_wipe(op1, sizeof(op1));
	mp_crypto_wipe(in0, sizeof(in0));
	mp_crypto_wipe(in1, sizeof(in1));
}

static void put_pub(mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, unsigned int off, const uint8_t *src, unsigned int n) {
	b_split(rng, m0 + off, m1 + off, src, n);
}

static void put_sec(mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, unsigned int off, uint8_t *a, uint8_t *b, unsigned int n) {
	b_refresh(rng, a, b, n);
	memcpy(m0 + off, a, n);
	memcpy(m1 + off, b, n);
}

static void bytes_to_limbs(uint32_t *w0, uint32_t *w1, const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int vwords);

/* Leftmost 521 bits of two HMAC blocks: (int(a) << 9) | top 9 bits of b.
 * The shares are Boolean. A shift and a disjoint-bit or stay linear. */
static void cand_limbs(uint32_t limb[L][2], const uint8_t *a0, const uint8_t *a1, const uint8_t *b0, const uint8_t *b1) {
	uint32_t w0[L], w1[L];
	uint32_t t0, t1;
	int i;

	bytes_to_limbs(w0, w1, a0, a1, H, L);
	for(i = L - 1; i > 0; i--) {
		w0[i] = (w0[i] << 9) | (w0[i - 1] >> 23);
		w1[i] = (w1[i] << 9) | (w1[i - 1] >> 23);
	}
	w0[0] <<= 9;
	w1[0] <<= 9;
	t0 = ((uint32_t)b0[0] << 1) | (uint32_t)(b0[1] >> 7);
	t1 = ((uint32_t)b1[0] << 1) | (uint32_t)(b1[1] >> 7);
	w0[0] ^= t0;
	w1[0] ^= t1;
	for(i = 0; i < L; i++) {
		limb[i][0] = w0[i];
		limb[i][1] = w1[i];
	}
	mp_crypto_wipe(w0, sizeof(w0));
	mp_crypto_wipe(w1, sizeof(w1));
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

static void bit_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t na[2], nb[2], t[2];

	na[0] = a[0] ^ 1u;
	na[1] = a[1];
	nb[0] = b[0] ^ 1u;
	nb[1] = b[1];
	mp_crypto_mask_and(rng, t, na, nb);
	z[0] = t[0] ^ 1u;
	z[1] = t[1];
	mp_crypto_wipe(na, sizeof(na));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(t, sizeof(t));
}

/* 1 when 0 < value < n. Only this bit is unmasked. */
static uint32_t k_accept(mp_crypto_mask_rng_t *rng, uint32_t limb[L][2]) {
	uint32_t eq[2], lt[2], acc[2], zbit[2], nz[2], okb[2];
	uint32_t ok;
	int bit, i;

	eq[0] = 1u;
	eq[1] = 0u;
	lt[0] = 0u;
	lt[1] = 0u;
	mp_crypto_mask_refresh(rng, eq);
	mp_crypto_mask_refresh(rng, lt);
	for(bit = NB - 1; bit >= 0; bit--) {
		uint32_t sb[2], nb[2], lt_bit[2], gt_bit[2], t[2];
		unsigned int li = (unsigned int)bit >> 5;
		unsigned int sh = (unsigned int)bit & 31u;
		uint32_t pb = (curve()->n[li] >> sh) & 1u;

		sb[0] = (limb[li][0] >> sh) & 1u;
		sb[1] = (limb[li][1] >> sh) & 1u;
		nb[0] = pb;
		nb[1] = 0u;
		mp_crypto_mask_refresh(rng, nb);
		t[0] = sb[0] ^ 1u;
		t[1] = sb[1];
		mp_crypto_mask_and(rng, lt_bit, t, nb);
		mp_crypto_mask_and(rng, lt_bit, lt_bit, eq);
		t[0] = nb[0] ^ 1u;
		t[1] = nb[1];
		mp_crypto_mask_and(rng, gt_bit, sb, t);
		mp_crypto_mask_and(rng, gt_bit, gt_bit, eq);
		bit_or(rng, lt, lt, lt_bit);
		t[0] = lt_bit[0] ^ 1u;
		t[1] = lt_bit[1];
		mp_crypto_mask_and(rng, eq, eq, t);
		t[0] = gt_bit[0] ^ 1u;
		t[1] = gt_bit[1];
		mp_crypto_mask_and(rng, eq, eq, t);
		mp_crypto_wipe(sb, sizeof(sb));
		mp_crypto_wipe(nb, sizeof(nb));
		mp_crypto_wipe(lt_bit, sizeof(lt_bit));
		mp_crypto_wipe(gt_bit, sizeof(gt_bit));
		mp_crypto_wipe(t, sizeof(t));
	}
	acc[0] = limb[0][0];
	acc[1] = limb[0][1];
	mp_crypto_mask_refresh(rng, acc);
	for(i = 1; i < L; i++)
		shares_or(rng, acc, acc, limb[i]);
	shares_is_zero(rng, zbit, acc);
	nz[0] = zbit[0] ^ 1u;
	nz[1] = zbit[1];
	mp_crypto_mask_and(rng, okb, lt, nz);
	ok = mp_ct_public((mp_ct_barrier(okb[0]) ^ mp_ct_barrier(okb[1])) & 1u);
	mp_crypto_wipe(eq, sizeof(eq));
	mp_crypto_wipe(lt, sizeof(lt));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(zbit, sizeof(zbit));
	mp_crypto_wipe(nz, sizeof(nz));
	mp_crypto_wipe(okb, sizeof(okb));
	return(ok);
}

static void share_cmov(uint32_t dst[L][2], const uint32_t src[L][2], uint32_t bit) {
	uint32_t m = mp_ct_mask(bit);
	int i;

	for(i = 0; i < L; i++) {
		dst[i][0] = mp_ct_select(m, src[i][0], dst[i][0]);
		dst[i][1] = mp_ct_select(m, src[i][1], dst[i][1]);
	}
}

static void shares_refresh(mp_crypto_mask_rng_t *rng, uint32_t d0[L], uint32_t d1[L], uint8_t *x0, uint8_t *x1) {
	uint32_t r[L], red[L];

	/* 17 limbs are 544 bits. One subtraction of n leaves the mask above 2n,
	 * and the add wraps at 2^544, which is not 0 mod n. */
	mp_crypto_mask_fill(rng, (uint8_t *)r, sizeof(r));
	mp_crypto_bn_mod(red, r, L, curve()->n, L);
	mp_crypto_bn_copy(r, red, L);
	mp_crypto_wipe(red, sizeof(red));
	sc_add(d0, d0, r);
	sc_sub(d1, d1, r);
	b_refresh(rng, x0, x1, B);
	mp_crypto_wipe(r, sizeof(r));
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
	uint8_t s0[96], s1[96];
	uint32_t limb0[24], limb1[24];
	unsigned int vwords;
	int ok;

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

/* Big-endian seed to additive shares mod n. Above 84 bytes the integer does
 * not fit one b2a_wide, so the low 66 bytes and the leading bytes are
 * converted separately and joined by 2^528 mod n. */
static int reduce_be(mp_crypto_mask_rng_t *rng, uint32_t d0[L], uint32_t d1[L], const uint8_t *be, unsigned int nlen) {
	if(nlen <= _SCA_ONE_MAX)
		return(reduce_chunk(rng, d0, d1, be, nlen));
	{
		uint32_t h0[L], h1[L], l0[L], l1[L], pw[L];
		unsigned int high = nlen - B;
		int ok;

		ok = reduce_chunk(rng, h0, h1, be, high);
		ok = ok && reduce_chunk(rng, l0, l1, be + high, B);
		if(ok) {
			pow2_mod_n(pw, B << 3);
			sc_mul(d0, h0, pw);
			sc_add(d0, d0, l0);
			sc_mul(d1, h1, pw);
			sc_add(d1, d1, l1);
		}
		mp_crypto_wipe(h0, sizeof(h0));
		mp_crypto_wipe(h1, sizeof(h1));
		mp_crypto_wipe(l0, sizeof(l0));
		mp_crypto_wipe(l1, sizeof(l1));
		mp_crypto_wipe(pw, sizeof(pw));
		return(ok);
	}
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
	for(i = 0; i < Q; i++) {
		unsigned int at = (unsigned int)Q - 1u - (unsigned int)i;
		unsigned int word = (unsigned int)i >> 2;
		unsigned int sh = ((unsigned int)i & 3u) << 3;

		x0[at] = (uint8_t)(sum[word][0] >> sh);
		x1[at] = (uint8_t)(sum[word][1] >> sh);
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

/* s = k^{-1}(e + r*d). t = (k0+k1)*b is opened; k and d are not. */
static void s_blinded(uint32_t s[L], const uint32_t k0[L], const uint32_t k1[L], const uint32_t r[L], const uint32_t d0[L], const uint32_t d1[L], const uint32_t e[L], mp_crypto_mask_rng_t *rng) {
	uint32_t b[L], t[L], kb0[L], kb1[L], rd0[L], rd1[L], inv[L], acc[L], one[L];
	uint8_t raw[Q];
	unsigned int first = 0;

	/* A 66-octet draw can exceed 2n. */
	mp_crypto_mask_fill(rng, raw, Q);
	mp_crypto_bn_from_be(b, L, raw, Q);
	{
		uint32_t red[L];

		mp_crypto_bn_mod(red, b, L, curve()->n, L);
		mp_crypto_bn_copy(b, red, L);
		mp_crypto_wipe(red, sizeof(red));
	}
	mp_crypto_bn_zero(one, L);
	one[0] = 1;
	limb_cmov(b, one, limb_zero(b));
	sc_mul(kb0, k0, b);
	sc_mul(kb1, k1, b);
	sc_add(t, kb0, kb1);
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
	sc_add(acc, rd0, rd1);
	sc_add(acc, acc, e);
	sc_mul(s, inv, acc);
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(kb0, sizeof(kb0));
	mp_crypto_wipe(kb1, sizeof(kb1));
	mp_crypto_wipe(rd0, sizeof(rd0));
	mp_crypto_wipe(rd1, sizeof(rd1));
	mp_crypto_wipe(inv, sizeof(inv));
	mp_crypto_wipe(acc, sizeof(acc));
}

static int rfc6979_sca(uint32_t k0[L], uint32_t k1[L], const uint8_t xshare0[Q], const uint8_t xshare1[Q], const uint8_t digest[H], const uint8_t *extra, unsigned int extralen, mp_crypto_mask_rng_t *rng) {
	uint8_t v0[H], v1[H], K0[H], K1[H], x0[Q], x1[Q], h1[Q];
	uint8_t a0[H], a1[H];
	uint8_t m0[H + 1 + Q + Q + H], m1[H + 1 + Q + Q + H];
	uint8_t t0[H], t1[H], ones[H], sep;
	uint32_t acc[L][2], cand[L][2], words[L];
	uint32_t b0[L], b1[L];
	uint32_t taken = 0;
	unsigned int blen, elen;
	int guard, i, accepted = 0;

	mp_crypto_bn_zero(k0, L);
	mp_crypto_bn_zero(k1, L);
	if(!rng)
		return(0);
	if(extralen > H)
		extralen = H;
	elen = (extra && extralen) ? extralen : 0;
	mp_crypto_bn_from_be(words, L, digest, H);
	sc_reduce(words, words);
	mp_crypto_bn_to_be(h1, Q, words, L);
	memcpy(x0, xshare0, Q);
	memcpy(x1, xshare1, Q);
	memset(ones, 0x01, H);
	b_split(rng, v0, v1, ones, H);
	memset(K0, 0, H);
	mp_crypto_mask_fill(rng, K1, H);
	for(i = 0; i < H; i++)
		K0[i] = K1[i];
	b_refresh(rng, K0, K1, H);
	sep = 0x00;
	put_sec(rng, m0, m1, 0, v0, v1, H);
	put_pub(rng, m0, m1, H, &sep, 1);
	put_sec(rng, m0, m1, H + 1, x0, x1, Q);
	put_pub(rng, m0, m1, H + 1 + Q, h1, Q);
	blen = H + 1 + Q + Q;
	if(elen) {
		put_pub(rng, m0, m1, blen, extra, elen);
		blen += elen;
	}
	hmac512(rng, K0, K1, m0, m1, blen, t0, t1);
	memcpy(K0, t0, H);
	memcpy(K1, t1, H);
	b_refresh(rng, v0, v1, H);
	hmac512(rng, K0, K1, v0, v1, H, t0, t1);
	memcpy(v0, t0, H);
	memcpy(v1, t1, H);
	sep = 0x01;
	put_sec(rng, m0, m1, 0, v0, v1, H);
	put_pub(rng, m0, m1, H, &sep, 1);
	put_sec(rng, m0, m1, H + 1, x0, x1, Q);
	put_pub(rng, m0, m1, H + 1 + Q, h1, Q);
	if(elen)
		put_pub(rng, m0, m1, H + 1 + Q + Q, extra, elen);
	hmac512(rng, K0, K1, m0, m1, blen, t0, t1);
	memcpy(K0, t0, H);
	memcpy(K1, t1, H);
	b_refresh(rng, v0, v1, H);
	hmac512(rng, K0, K1, v0, v1, H, t0, t1);
	memcpy(v0, t0, H);
	memcpy(v1, t1, H);
	for(i = 0; i < L; i++) {
		acc[i][0] = 0;
		acc[i][1] = 0;
	}
	sep = 0x00;
	for(guard = 0; guard < 8; guard++) {
		uint32_t ok;

		b_refresh(rng, v0, v1, H);
		hmac512(rng, K0, K1, v0, v1, H, t0, t1);
		memcpy(v0, t0, H);
		memcpy(v1, t1, H);
		memcpy(a0, v0, H);
		memcpy(a1, v1, H);
		b_refresh(rng, v0, v1, H);
		hmac512(rng, K0, K1, v0, v1, H, t0, t1);
		memcpy(v0, t0, H);
		memcpy(v1, t1, H);
		cand_limbs(cand, a0, a1, v0, v1);
		ok = k_accept(rng, cand);
		share_cmov(acc, cand, ok & (taken ^ 1u));
		taken |= ok;
		put_sec(rng, m0, m1, 0, v0, v1, H);
		put_pub(rng, m0, m1, H, &sep, 1);
		hmac512(rng, K0, K1, m0, m1, H + 1, t0, t1);
		memcpy(K0, t0, H);
		memcpy(K1, t1, H);
		b_refresh(rng, v0, v1, H);
		hmac512(rng, K0, K1, v0, v1, H, t0, t1);
		memcpy(v0, t0, H);
		memcpy(v1, t1, H);
		mp_crypto_wipe(cand, sizeof(cand));
	}
	if(mp_ct_public(taken)) {
		for(i = 0; i < L; i++) {
			b0[i] = acc[i][0];
			b1[i] = acc[i][1];
		}
		if(shares_mod_n(rng, k0, k1, b0, b1, L, NB))
			accepted = 1;
	}
	if(!accepted) {
		mp_crypto_bn_zero(k0, L);
		mp_crypto_bn_zero(k1, L);
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(v0, sizeof(v0));
	mp_crypto_wipe(v1, sizeof(v1));
	mp_crypto_wipe(K0, sizeof(K0));
	mp_crypto_wipe(K1, sizeof(K1));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(ones, sizeof(ones));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(words, sizeof(words));
	return(accepted);
}

/* d0 || d1 are native limbs. x0 || x1 are the 66-byte encoding, then x||y. */
#define _D0 0
#define _D1 DS
#define _X0 (DS + DS)
#define _X1 (DS + DS + Q)
#define _PK (DS + DS + Q + Q)

static void load_shares(const uint8_t *priv, uint32_t d0[L], uint32_t d1[L], uint8_t x0[Q], uint8_t x1[Q], uint8_t pub[MP_CRYPTO_ECDSA_P521_PUB]) {
	memcpy(d0, priv + _D0, DS);
	memcpy(d1, priv + _D1, DS);
	memcpy(x0, priv + _X0, Q);
	memcpy(x1, priv + _X1, Q);
	memcpy(pub, priv + _PK, MP_CRYPTO_ECDSA_P521_PUB);
}

static void commit_shares(uint8_t *priv, const uint32_t d0[L], const uint32_t d1[L], const uint8_t x0[Q], const uint8_t x1[Q], const uint8_t pub[MP_CRYPTO_ECDSA_P521_PUB]) {
	uint8_t out[MP_CRYPTO_ECDSA_P521_PRIV];

	memcpy(out + _D0, d0, DS);
	memcpy(out + _D1, d1, DS);
	memcpy(out + _X0, x0, Q);
	memcpy(out + _X1, x1, Q);
	memcpy(out + _PK, pub, MP_CRYPTO_ECDSA_P521_PUB);
	memcpy(priv, out, sizeof(out));
	mp_crypto_wipe(out, sizeof(out));
}

static mp_ret_t seal_d(mp_crypto_lock_t *bn, mp_crypto_mask_rng_t *rng, const uint32_t d0[L], const uint32_t d1[L], uint8_t *priv, uint8_t *pub) {
	uint8_t x0[B], x1[B], pk[MP_CRYPTO_ECDSA_P521_PUB];
	mp_ret_t ret = FALSE;

	arith_to_be(rng, x0, x1, d0, d1);
	if(mp_ct_public(be_shares_zero(rng, x0, x1)))
		goto out;
	mp_crypto_bn_leave(*bn);
	if(mp_crypto_weierstrass_base_shares(curve(), d0, d1, rng, pk, pk + B) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	commit_shares(priv, d0, d1, x0, x1, pk);
	if(pub)
		memcpy(pub, pk, MP_CRYPTO_ECDSA_P521_PUB);
	ret = TRUE;
out:
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(pk, sizeof(pk));
	return(ret);
}

#undef NB
#undef HBLOCK
#undef _SCA_ONE_MAX
#undef _D0
#undef _D1
#undef _X0
#undef _X1
#undef _PK
