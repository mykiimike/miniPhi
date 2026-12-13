/* Fixed-vs-random leakage of masked HQC-1. The secret is fixed in one class
 * and redrawn in the other. Public inputs are fresh in both. Each hook draws
 * new masks from the mask generator. hqc1-open probes an unmasked word and
 * must be reported; every other harness probes one share and must not.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_HQC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/hqc.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../hqc.c"
#include "tvla_hooks.inc"

#define N_OPEN 200u
#define N_SEED 200u
#define N_SUPPORT 160u
#define N_MUL 120u
#define N_RM 100u
#define N_SYN 200u
#define N_ELP 200u
#define N_FORNEY 200u
#define N_REENC 120u
#define N_FO 200u
#define N_G 200u

static uint64_t _hr = 0xA5A5F00D12345678ull;

static uint64_t _yfix[_NW];
static uint64_t _cfix[_NW];
static uint8_t _seedfix[32];
static uint8_t _streamfix[_SCA_STREAM];
static uint8_t _rsfix[_N1];
static uint8_t _synfix[2u * _T];
static uint8_t _elpfix[_T + 1u];
static uint8_t _mfix[32];
static uint8_t _thfix[32];
static uint8_t _kpfix[32];
static uint8_t _sigfix[32];
static uint8_t _deltafix[MP_CRYPTO_HQC_VEC_N + MP_CRYPTO_HQC_VEC_N1N2];

static uint64_t _y[_NW];
static uint64_t _u[_NW];
static uint64_t _v[_NW];
static uint64_t _c[_NW];
static uint8_t _seed[32];
static uint8_t _stream[_SCA_STREAM];
static uint8_t _rs[_N1];
static uint8_t _syn[2u * _T];
static uint8_t _elp[_T + 1u];
static uint8_t _m[32];
static uint8_t _th[32];
static uint8_t _ek[MP_CRYPTO_HQC_PUB];
static uint8_t _ct[MP_CRYPTO_HQC_CT];
static uint8_t _delta[MP_CRYPTO_HQC_VEC_N + MP_CRYPTO_HQC_VEC_N1N2];
static uint8_t _kp[32];
static uint8_t _sigma[32];
static uint8_t _H[32];
static uint8_t _salt[16];

static uint32_t _r32(void) {
	_hr ^= _hr << 13;
	_hr ^= _hr >> 7;
	_hr ^= _hr << 17;
	return((uint32_t)(_hr >> 32));
}

static uint64_t _r64(void) {
	return(((uint64_t)_r32() << 32) | _r32());
}

static void _rbytes(uint8_t *p, unsigned n) {
	unsigned i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)_r32();
}

static void _rvec(uint64_t *o) {
	unsigned i;

	for(i = 0; i < _NW; i++)
		o[i] = _r64();
	o[_NW - 1] &= (uint64_t)_RED;
}

static void _secret(void *dst, const void *fix, unsigned n, int fixed) {
	if(fixed)
		memcpy(dst, fix, n);
	else
		_rbytes(dst, n);
}

static int _fixture(void) {
	uint8_t msg[32];
	uint16_t S[2u * _T];
	uint16_t sigma[_T + 1u];
	unsigned i, n;

	_gf_table();
	for(i = 0; i < _K; i++)
		msg[i] = (uint8_t)(0x11u + i);
	for(n = 0; n < 8u; n++) {
		_rs_encode(_rsfix, msg);
		for(i = 0; i < _T; i++)
			_rsfix[i] ^= (uint8_t)(1u + i + n);
		_rs_syndrome(S, _rsfix);
		_rs_elp(sigma, S);
		if(S[0] != 0 && sigma[1] != 0)
			break;
	}
	if(S[0] == 0 || sigma[1] == 0)
		return(0);
	for(i = 0; i < 2u * _T; i++)
		_synfix[i] = (uint8_t)S[i];
	for(i = 0; i <= _T; i++)
		_elpfix[i] = (uint8_t)sigma[i];
	memset(_cfix, 0, sizeof(_cfix));
	_rm_encode(_cfix, _rsfix);
	return(1);
}

static void op_open(int fixed, void *ctx) {
	(void)ctx;
	if(fixed)
		memcpy(_y, _yfix, sizeof(_y));
	else
		_rvec(_y);
	_sca_tvla_open(_y);
}

static void op_seed(int fixed, void *ctx) {
	(void)ctx;
	_secret(_seed, _seedfix, 32, fixed);
	_sca_tvla_seed(_seed);
}

static void op_support1(int fixed, void *ctx) {
	(void)ctx;
	_secret(_stream, _streamfix, _SCA_STREAM, fixed);
	_sca_tvla_support1(_stream);
}

static void op_mul(int fixed, void *ctx) {
	unsigned i;

	(void)ctx;
	_rvec(_u);
	_rvec(_v);
	for(i = _N1N2W; i < _NW; i++)
		_v[i] = 0;
	if(fixed)
		memcpy(_y, _yfix, sizeof(_y));
	else
		_rvec(_y);
	_sca_tvla_mul(_u, _v, _y);
}

static void op_rm(int fixed, void *ctx) {
	(void)ctx;
	if(fixed)
		memcpy(_c, _cfix, sizeof(_c));
	else
		_rvec(_c);
	_sca_tvla_rm(_c);
}

static void op_syn(int fixed, void *ctx) {
	(void)ctx;
	_secret(_rs, _rsfix, _N1, fixed);
	_sca_tvla_syn(_rs);
}

static void op_elp(int fixed, void *ctx) {
	(void)ctx;
	_secret(_syn, _synfix, 2u * _T, fixed);
	_sca_tvla_elp(_syn);
}

static void op_forney(int fixed, void *ctx) {
	(void)ctx;
	_secret(_rs, _rsfix, _N1, fixed);
	_secret(_elp, _elpfix, _T + 1u, fixed);
	_sca_tvla_forney(_rs, _elp);
}

static void op_reenc(int fixed, void *ctx) {
	(void)ctx;
	_rbytes(_ek, sizeof(_ek));
	_secret(_m, _mfix, _K, fixed);
	_secret(_th, _thfix, 32, fixed);
	_sca_tvla_reenc(_ek, _m, _th);
}

static void op_fo(int fixed, void *ctx) {
	(void)ctx;
	_rbytes(_ct, sizeof(_ct));
	_rbytes(_H, 32);
	_rbytes(_salt, sizeof(_salt));
	_secret(_delta, _deltafix, sizeof(_delta), fixed);
	_secret(_kp, _kpfix, 32, fixed);
	_secret(_sigma, _sigfix, _K, fixed);
	_sca_tvla_fo(_ct, _delta, _kp, _sigma, _H, _salt);
}

static void op_g(int fixed, void *ctx) {
	(void)ctx;
	_rbytes(_H, 32);
	_rbytes(_salt, sizeof(_salt));
	_secret(_m, _mfix, _K, fixed);
	_sca_tvla_g(_H, _m, _salt);
}

static int run(const char *name, tvla_op_t op, void *ctx, int expect, unsigned traces) {
	struct timespec a, b;
	double sec;
	int got;

	clock_gettime(CLOCK_MONOTONIC, &a);
	got = tvla_check(name, op, ctx, traces);
	clock_gettime(CLOCK_MONOTONIC, &b);
	sec = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9;
	fprintf(stderr, "tvla %s time %.1fs\n", name, sec);
	if(got == expect)
		return(0);
	fprintf(stderr, "tvla: %s returned %d, expected %d\n", name, got, expect);
	return(1);
}

int main(void) {
	unsigned i;
	int rc = 0;

	if(!_fixture()) {
		fprintf(stderr, "tvla: fixture\n");
		return(1);
	}
	memset(_yfix, 0, sizeof(_yfix));
	_yfix[0] = 1;
	memset(_seedfix, 0x5A, sizeof(_seedfix));
	_seedfix[0] = 1;
	for(i = 0; i < _SCA_STREAM; i++)
		_streamfix[i] = (uint8_t)(3u * i + 1u);
	memset(_mfix, 0x3C, sizeof(_mfix));
	_mfix[0] = 1;
	memset(_thfix, 0xC3, sizeof(_thfix));
	_thfix[0] = 1;
	memset(_kpfix, 0x11, sizeof(_kpfix));
	_kpfix[0] = 0xFF;
	memset(_sigfix, 0x22, sizeof(_sigfix));
	_sigfix[0] = 1;
	memset(_deltafix, 0, sizeof(_deltafix));
	_deltafix[0] = 1;
	rc |= run("hqc1-open", op_open, 0, 1, N_OPEN);
	rc |= run("hqc1-seed", op_seed, 0, 0, N_SEED);
	rc |= run("hqc1-support1", op_support1, 0, 0, N_SUPPORT);
	rc |= run("hqc1-mul", op_mul, 0, 0, N_MUL);
	rc |= run("hqc1-rm", op_rm, 0, 0, N_RM);
	rc |= run("hqc1-syn", op_syn, 0, 0, N_SYN);
	rc |= run("hqc1-elp", op_elp, 0, 0, N_ELP);
	rc |= run("hqc1-forney", op_forney, 0, 0, N_FORNEY);
	rc |= run("hqc1-reenc", op_reenc, 0, 0, N_REENC);
	rc |= run("hqc1-fo", op_fo, 0, 0, N_FO);
	rc |= run("hqc1-g", op_g, 0, 0, N_G);
	return(rc ? 1 : 0);
}
