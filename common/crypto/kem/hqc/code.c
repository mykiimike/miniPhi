/* Included from hqc.c. GF(2^8), Reed-Solomon and Reed-Muller. */

static uint8_t _gf_mul(uint8_t a, uint8_t b) {
	uint8_t p = 0;
	int i;

	for(i = 0; i < 8; i++) {
		uint8_t m = (uint8_t)-(b & 1u);
		uint8_t hi = (uint8_t)-(a >> 7);

		p ^= (uint8_t)(a & m);
		a = (uint8_t)((a << 1) ^ (0x1bu & hi));
		b >>= 1;
	}
	return(p);
}

static uint16_t _gf_mul16(uint16_t a, uint16_t b) {
	return(_gf_mul((uint8_t)a, (uint8_t)b));
}

static uint8_t _gf_inv(uint8_t a) {
	uint8_t inv, t1, t2;

	inv = _gf_mul(a, a);
	t1 = _gf_mul(inv, a);
	inv = _gf_mul(inv, inv);
	t2 = _gf_mul(inv, t1);
	t1 = _gf_mul(inv, t2);
	inv = _gf_mul(t1, inv);
	inv = _gf_mul(inv, inv);
	inv = _gf_mul(inv, inv);
	inv = _gf_mul(inv, inv);
	inv = _gf_mul(inv, t2);
	inv = _gf_mul(inv, inv);
	return(inv);
}

static void _gf_table(void) {
	int i;

	if(_exp_ready)
		return;
	_exp[0] = 1;
	for(i = 1; i < 255; i++)
		_exp[i] = _gf_mul(_exp[i - 1], 3);
	_exp_ready = 1;
}

static uint8_t _gf_horner(const uint16_t *poly, unsigned deg, uint8_t x) {
	uint8_t y = 0;
	unsigned i;

	for(i = deg + 1u; i-- > 0;)
		y = (uint8_t)(_gf_mul(y, x) ^ (uint8_t)poly[i]);
	return(y);
}

static void _rs_encode(uint8_t *cdw, const uint8_t *msg) {
	unsigned i, k;

	memset(cdw, 0, _N1);
	for(i = 0; i < _K; i++) {
		uint8_t gate = (uint8_t)(msg[_K - 1u - i] ^ cdw[_N1 - _K - 1u]);

		for(k = _N1 - _K - 1u; k; k--)
			cdw[k] = (uint8_t)(cdw[k - 1u] ^ _gf_mul(gate, _rs_g[k]));
		cdw[0] = _gf_mul(gate, _rs_g[0]);
	}
	memcpy(cdw + _N1 - _K, msg, _K);
}

/** 0xffff when a <= b. a and b are public loop counters. */
static uint16_t _mask_le(unsigned a, unsigned b) {
	return((uint16_t)-((uint16_t)((uint16_t)a - (uint16_t)b - 1u) >> 15));
}

static uint16_t _mask_nz(uint16_t d) {
	return((uint16_t)-((uint16_t)((uint16_t)-d >> 15)));
}

static uint8_t _is_zero(uint8_t x) {
	uint16_t t = x;

	t |= (uint16_t)-t;
	return((uint8_t)(((t >> 8) ^ 1u) & 1u));
}

static void _rs_syndrome(uint16_t *S, const uint8_t *c) {
	unsigned i, j;

	memset(S, 0, (2u * _T) * sizeof(S[0]));
	for(i = 0; i < 2u * _T; i++) {
		uint8_t x = _exp[i + 1u];
		uint8_t y = 0;

		for(j = _N1; j-- > 0;)
			y = (uint8_t)(_gf_mul(y, x) ^ c[j]);
		S[i] = y;
	}
}

static void _rs_elp(uint16_t *sigma, const uint16_t *S) {
	uint16_t sig[_T + 1u], X[_T + 1u], copy[_T + 1u];
	uint16_t deg = 0, deg_p = 0, pp = 0xffffu, d_p = 1, d;
	unsigned mu, i;

	memset(sig, 0, sizeof(sig));
	memset(X, 0, sizeof(X));
	sig[0] = 1;
	X[1] = 1;
	d = S[0];
	for(mu = 0; mu < 2u * _T; mu++) {
		uint16_t deg_copy = deg;
		uint16_t dd = _gf_mul16(d, _gf_inv((uint8_t)d_p));
		uint16_t deg_X = (uint16_t)((uint16_t)mu - pp);
		uint16_t deg_Xsp = (uint16_t)(deg_X + deg_p);
		uint16_t mask1 = _mask_nz(d);
		uint16_t mask2 = (uint16_t)-((uint16_t)(deg - deg_Xsp) >> 15);
		uint16_t mask12 = (uint16_t)(mask1 & mask2);

		memcpy(copy, sig, sizeof(sig));
		for(i = 1; i <= _T; i++) {
			uint16_t use = _mask_le(i, mu + 1u);

			sig[i] ^= (uint16_t)(_gf_mul16(dd, X[i]) & use);
		}
		deg = (uint16_t)(deg ^ (mask12 & (deg_Xsp ^ deg)));
		for(i = _T; i > 0; i--) {
			uint16_t left = (uint16_t)(mask12 & copy[i - 1u]);
			uint16_t right = (uint16_t)(((uint16_t)~mask12) & X[i - 1u]);

			X[i] = (uint16_t)(left ^ right);
		}
		deg_p = (uint16_t)(deg_p ^ (mask12 & (deg_copy ^ deg_p)));
		pp = (uint16_t)(pp ^ (mask12 & ((uint16_t)mu ^ pp)));
		d_p = (uint16_t)(d_p ^ (mask12 & (d ^ d_p)));
		if(mu + 1u < 2u * _T) {
			d = S[mu + 1u];
			for(i = 1; i <= _T; i++) {
				uint16_t use = _mask_le(i, mu + 1u);
				unsigned idx = (mu + 1u - i) & use;

				d ^= (uint16_t)(_gf_mul16(sig[i], S[idx]) & use);
			}
		}
	}
	memcpy(sigma, sig, sizeof(sig));
	mp_crypto_wipe(sig, sizeof(sig));
	mp_crypto_wipe(X, sizeof(X));
	mp_crypto_wipe(copy, sizeof(copy));
	(void)deg;
}

static void _rs_batch_inv(uint8_t *inv, const uint8_t *a) {
	uint8_t prefix[32];
	uint8_t acc = 1, inv_all, suffix = 1;
	unsigned i;

	for(i = 0; i < _K; i++) {
		uint8_t z = _is_zero(a[i]);
		uint8_t safe = (uint8_t)(a[i] | z);

		prefix[i] = acc;
		acc = _gf_mul(acc, safe);
	}
	inv_all = _gf_inv(acc);
	for(i = _K; i-- > 0;) {
		uint8_t z = _is_zero(a[i]);
		uint8_t safe = (uint8_t)(a[i] | z);
		uint8_t except = _gf_mul(prefix[i], suffix);

		inv[i] = _gf_mul(except, inv_all);
		suffix = _gf_mul(suffix, safe);
	}
	mp_crypto_wipe(prefix, sizeof(prefix));
}

static void _rs_correct(uint8_t *message, const uint8_t *cdw, const uint16_t *S, const uint16_t *sigma, const uint8_t *err) {
	uint16_t z[_T + 1u], odd[_T + 1u];
	uint8_t num[32], den[32], invden[32];
	unsigned i, j;

	memset(z, 0, sizeof(z));
	memset(odd, 0, sizeof(odd));
	z[0] = 1;
	for(i = 0; i < _T; i++) {
		z[i + 1u] = S[i];
		for(j = 0; j < i; j++)
			z[i + 1u] ^= _gf_mul16(sigma[j + 1u], S[i - 1u - j]);
		z[i + 1u] ^= sigma[i + 1u];
	}
	for(i = 1; i <= _T; i += 2u)
		odd[i] = sigma[i];
	for(i = 0; i < _K; i++) {
		unsigned pos = (_N1 - _K) + i;
		uint8_t beta = _exp[255u - pos];

		num[i] = _gf_horner(z, _T, beta);
		den[i] = _gf_horner(odd, _T, beta);
	}
	_rs_batch_inv(invden, den);
	for(i = 0; i < _K; i++) {
		uint16_t has = _mask_nz(err[i]);
		uint16_t den_nz = _mask_nz(den[i]);
		uint16_t valid = (uint16_t)(has & den_nz);
		uint8_t mag = _gf_mul(num[i], invden[i]);
		uint8_t corr = (uint8_t)(valid & mag);

		message[i] = (uint8_t)(cdw[i + (_N1 - _K)] ^ corr);
	}
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(odd, sizeof(odd));
	mp_crypto_wipe(num, sizeof(num));
	mp_crypto_wipe(den, sizeof(den));
	mp_crypto_wipe(invden, sizeof(invden));
}

static void _rs_decode(uint8_t *msg, uint8_t *cdw) {
	uint16_t S[2u * 29u];
	uint16_t sigma[30];
	uint8_t err[32];
	unsigned i;

	_gf_table();
	memset(S, 0, sizeof(S));
	memset(sigma, 0, sizeof(sigma));
	_rs_syndrome(S, cdw);
	_rs_elp(sigma, S);
	for(i = 0; i < _K; i++) {
		unsigned pos = (_N1 - _K) + i;
		uint8_t beta = _exp[255u - pos];
		uint8_t y = _gf_horner(sigma, _T, beta);

		err[i] = _is_zero(y);
	}
	_rs_correct(msg, cdw, S, sigma, err);
	mp_crypto_wipe(S, sizeof(S));
	mp_crypto_wipe(sigma, sizeof(sigma));
	mp_crypto_wipe(err, sizeof(err));
}

static void _rm_word(uint32_t w[4], uint8_t message) {
	uint32_t first = (uint32_t)-((message >> 7) & 1u);

	first ^= (uint32_t)-((message >> 0) & 1u) & 0x55555555u;
	first ^= (uint32_t)-((message >> 1) & 1u) & 0x33333333u;
	first ^= (uint32_t)-((message >> 2) & 1u) & 0x0f0f0f0fu;
	first ^= (uint32_t)-((message >> 3) & 1u) & 0xff00ff00u;
	first ^= (uint32_t)-((message >> 4) & 1u) & 0xffff0000u;
	w[0] = first;
	first ^= (uint32_t)-((message >> 5) & 1u);
	w[1] = first;
	first ^= (uint32_t)-((message >> 6) & 1u);
	w[3] = first;
	first ^= (uint32_t)-((message >> 5) & 1u);
	w[2] = first;
}

static void _hadamard(uint16_t *src, uint16_t *dst) {
	uint16_t *p1 = src, *p2 = dst, *p3;
	int pass, i;

	for(pass = 0; pass < 7; pass++) {
		for(i = 0; i < 64; i++) {
			p2[i] = (uint16_t)(p1[2 * i] + p1[2 * i + 1]);
			p2[i + 64] = (uint16_t)(p1[2 * i] - p1[2 * i + 1]);
		}
		p3 = p1;
		p1 = p2;
		p2 = p3;
	}
}

static uint8_t _peaks(const uint16_t *transform) {
	uint16_t peak_abs = 0, peak = 0, pos = 0;
	unsigned i;

	for(i = 0; i < 128u; i++) {
		uint16_t t = transform[i];
		uint16_t sign = (uint16_t)-(t >> 15);
		uint16_t abs = (uint16_t)(t ^ (sign & (t ^ (uint16_t)-t)));
		uint16_t mask = (uint16_t)-((uint16_t)(peak_abs - abs) >> 15);

		peak ^= (uint16_t)(mask & (peak ^ t));
		pos ^= (uint16_t)(mask & (pos ^ (uint16_t)i));
		peak_abs ^= (uint16_t)(mask & (peak_abs ^ abs));
	}
	{
		uint16_t gt = (uint16_t)(1u ^ ((uint16_t)(peak - 1u) >> 15));

		pos = (uint16_t)(pos | (128u & (uint16_t)-gt));
	}
	return((uint8_t)pos);
}

static void _rm_expand(uint16_t *dest, const uint64_t *src) {
	unsigned copy, part, bit;

	for(part = 0; part < 4u; part++) {
		uint32_t w = (uint32_t)(src[part >> 1] >> (32u * (part & 1u)));

		for(bit = 0; bit < 32u; bit++)
			dest[part * 32u + bit] = (uint16_t)((w >> (bit ^ 7u)) & 1u);
	}
	for(copy = 1; copy < _MULT; copy++) {
		const uint64_t *c = src + 2u * copy;

		for(part = 0; part < 4u; part++) {
			uint32_t w = (uint32_t)(c[part >> 1] >> (32u * (part & 1u)));

			for(bit = 0; bit < 32u; bit++)
				dest[part * 32u + bit] = (uint16_t)(dest[part * 32u + bit] + ((w >> (bit ^ 7u)) & 1u));
		}
	}
}

static void _rm_encode(uint64_t *cdw, const uint8_t *msg) {
	unsigned i, copy;

	memset(cdw, 0, _N1N2W * 8u);
	for(i = 0; i < _N1; i++) {
		uint32_t w[4];
		uint64_t pair0, pair1;
		unsigned pos = i * _MULT * 2u;

		_rm_word(w, msg[i]);
		pair0 = (uint64_t)w[0] | ((uint64_t)w[1] << 32);
		pair1 = (uint64_t)w[2] | ((uint64_t)w[3] << 32);
		for(copy = 0; copy < _MULT; copy++) {
			cdw[pos + 2u * copy] = pair0;
			cdw[pos + 2u * copy + 1u] = pair1;
		}
	}
}

static void _rm_decode(uint8_t *msg, const uint64_t *cdw) {
	unsigned i;

	for(i = 0; i < _N1; i++) {
		uint16_t expanded[128], transform[128];

		_rm_expand(expanded, &cdw[i * _MULT * 2u]);
		_hadamard(expanded, transform);
		transform[0] = (uint16_t)(transform[0] - (uint16_t)(64u * _MULT));
		msg[i] = _peaks(transform);
		mp_crypto_wipe(expanded, sizeof(expanded));
		mp_crypto_wipe(transform, sizeof(transform));
	}
}

static void _code_encode(uint64_t *out, const uint8_t *msg) {
	uint8_t rs[_N1];

	_rs_encode(rs, msg);
	_rm_encode(out, rs);
	mp_crypto_wipe(rs, sizeof(rs));
}

static void _code_decode(uint8_t *msg, const uint64_t *in) {
	uint8_t rs[_N1];

	_rm_decode(rs, in);
	_rs_decode(msg, rs);
	mp_crypto_wipe(rs, sizeof(rs));
}

