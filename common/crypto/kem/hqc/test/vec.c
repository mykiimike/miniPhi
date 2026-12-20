/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host round-trip. Not linked into the firmware.
 * A modified ciphertext decapsulates to the implicit-rejection secret;
 * this checks it is stable and not the honest one. */

#ifndef MP_CRYPTO_HQC_LEVEL
#define MP_CRYPTO_HQC_LEVEL 1
#endif

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_HQC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/hqc.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#ifdef MP_CRYPTO_SCA
/* Observe the workspace take through the host's no-op task lock. */
static unsigned _hqc_lock_calls, _hqc_unlock_calls;
#undef mp_task_lock
#undef mp_task_unlock
#define mp_task_lock(ceiling) ((void)(ceiling), ++_hqc_lock_calls, (mp_task_lock_t)0)
#define mp_task_unlock(key) ((void)(key), (void)++_hqc_unlock_calls)
#endif
#include "../../../lock/lock.c"
#define MP_HOST_TEST
#include "../hqc.c"
#ifdef MP_CRYPTO_SCA
#include "mask_check.inc"
#endif

static int _all_bytes(const uint8_t *buf, unsigned n, uint8_t val) {
	unsigned i;

	for(i = 0; i < n; i++)
		if(buf[i] != val)
			return(0);
	return(1);
}

static uint8_t _slab[MP_CRYPTO_HQC_CT + MP_CRYPTO_HQC_PUB + MP_CRYPTO_HQC_PRIV + 32u];

static int _slab_set(void) {
	memset(_slab, 0xa5, sizeof(_slab));
	return(1);
}

static int _slab_ok(void) {
	return(_all_bytes(_slab, sizeof(_slab), 0xa5));
}

/* Overlap refuses the call and leaves every byte of the slab alone.
 * pub and coins may alias: that encaps must still write a ciphertext. */
static int _api_ranges(const uint8_t *pub) {
	uint8_t ss[MP_CRYPTO_HQC_SS], ct[MP_CRYPTO_HQC_CT];
	unsigned n = 0;

	_slab_set();
	if(mp_crypto_hqc_keypair(_slab, MP_CRYPTO_HQC_SEED, _slab, MP_CRYPTO_HQC_PRIV, _slab + MP_CRYPTO_HQC_PRIV + 8u, MP_CRYPTO_HQC_PUB) != FALSE || !_slab_ok())
		return(host_fail("hqc keypair seed/priv"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_keypair(_slab, MP_CRYPTO_HQC_SEED, _slab + 1, MP_CRYPTO_HQC_PRIV, _slab + MP_CRYPTO_HQC_PRIV + 8u, MP_CRYPTO_HQC_PUB) != FALSE || !_slab_ok())
		return(host_fail("hqc keypair seed/priv off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_keypair(_slab, MP_CRYPTO_HQC_SEED, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_PRIV, _slab, MP_CRYPTO_HQC_PUB) != FALSE || !_slab_ok())
		return(host_fail("hqc keypair seed/pub"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_keypair(_slab, MP_CRYPTO_HQC_SEED, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_PRIV, _slab + 1, MP_CRYPTO_HQC_PUB) != FALSE || !_slab_ok())
		return(host_fail("hqc keypair seed/pub off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_keypair(_slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_SEED, _slab, MP_CRYPTO_HQC_PRIV, _slab, MP_CRYPTO_HQC_PUB) != FALSE || !_slab_ok())
		return(host_fail("hqc keypair priv/pub"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_keypair(_slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_SEED, _slab, MP_CRYPTO_HQC_PRIV, _slab + 1, MP_CRYPTO_HQC_PUB) != FALSE || !_slab_ok())
		return(host_fail("hqc keypair priv/pub off"));
	n++;

	_slab_set();
	if(mp_crypto_hqc_encaps(_slab, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_COINS, _slab, MP_CRYPTO_HQC_SS, _slab + MP_CRYPTO_HQC_PUB + MP_CRYPTO_HQC_COINS + 16u, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps pub/ss"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_COINS, _slab + 1, MP_CRYPTO_HQC_SS, _slab + MP_CRYPTO_HQC_PUB + MP_CRYPTO_HQC_COINS + 16u, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps pub/ss off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_COINS, _slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps pub/ct"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_COINS, _slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_SS, _slab + 1, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps pub/ct off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab + MP_CRYPTO_HQC_COINS + 8u, MP_CRYPTO_HQC_PUB, _slab, MP_CRYPTO_HQC_COINS, _slab, MP_CRYPTO_HQC_SS, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps coins/ss"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab + MP_CRYPTO_HQC_COINS + 8u, MP_CRYPTO_HQC_PUB, _slab, MP_CRYPTO_HQC_COINS, _slab + 1, MP_CRYPTO_HQC_SS, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps coins/ss off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PUB, _slab, MP_CRYPTO_HQC_COINS, _slab + MP_CRYPTO_HQC_SS + 8u, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps coins/ct"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PUB, _slab, MP_CRYPTO_HQC_COINS, _slab + MP_CRYPTO_HQC_SS + 8u, MP_CRYPTO_HQC_SS, _slab + 1, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps coins/ct off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_SS + 8u, MP_CRYPTO_HQC_COINS, _slab, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps ss/ct"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_SS + 8u, MP_CRYPTO_HQC_COINS, _slab + 1, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc encaps ss/ct off"));
	n++;

	_slab_set();
	if(mp_crypto_hqc_encaps_rng(_slab, MP_CRYPTO_HQC_PUB, _slab, MP_CRYPTO_HQC_SS, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc rng pub/ss"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps_rng(_slab, MP_CRYPTO_HQC_PUB, _slab + 1, MP_CRYPTO_HQC_SS, _slab + MP_CRYPTO_HQC_PUB + 8u, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc rng pub/ss off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps_rng(_slab, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc rng pub/ct"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps_rng(_slab, MP_CRYPTO_HQC_PUB, _slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_SS, _slab + 1, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc rng pub/ct off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps_rng(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PUB, _slab, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc rng ss/ct"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_encaps_rng(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PUB, _slab + 1, MP_CRYPTO_HQC_SS, _slab, MP_CRYPTO_HQC_CT) != 0 || !_slab_ok())
		return(host_fail("hqc rng ss/ct off"));
	n++;

	_slab_set();
	if(mp_crypto_hqc_decaps(_slab, MP_CRYPTO_HQC_PRIV, _slab, MP_CRYPTO_HQC_CT, _slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_SS) != NO || !_slab_ok())
		return(host_fail("hqc decaps priv/ct"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_decaps(_slab, MP_CRYPTO_HQC_PRIV, _slab + 1, MP_CRYPTO_HQC_CT, _slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_SS) != NO || !_slab_ok())
		return(host_fail("hqc decaps priv/ct off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_decaps(_slab, MP_CRYPTO_HQC_PRIV, _slab + MP_CRYPTO_HQC_PRIV + 8u, MP_CRYPTO_HQC_CT, _slab, MP_CRYPTO_HQC_SS) != NO || !_slab_ok())
		return(host_fail("hqc decaps priv/ss"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_decaps(_slab, MP_CRYPTO_HQC_PRIV, _slab + MP_CRYPTO_HQC_PRIV + 8u, MP_CRYPTO_HQC_CT, _slab + 1, MP_CRYPTO_HQC_SS) != NO || !_slab_ok())
		return(host_fail("hqc decaps priv/ss off"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_decaps(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PRIV, _slab, MP_CRYPTO_HQC_CT, _slab, MP_CRYPTO_HQC_SS) != NO || !_slab_ok())
		return(host_fail("hqc decaps ct/ss"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_decaps(_slab + MP_CRYPTO_HQC_CT + 8u, MP_CRYPTO_HQC_PRIV, _slab, MP_CRYPTO_HQC_CT, _slab + 1, MP_CRYPTO_HQC_SS) != NO || !_slab_ok())
		return(host_fail("hqc decaps ct/ss off"));
	n++;

	memset(ss, 0xa5, sizeof(ss));
	if(mp_crypto_hqc_decaps_fuse(0, 0, 0, ct, 0, ss, sizeof(ss)) != NO || ss[0] != 0xa5)
		return(host_fail("hqc fuse zero"));
	n++;
	if(mp_crypto_hqc_decaps_fuse(0, 0, 0, ct, MP_CRYPTO_HQC_CT - 1u, ss, sizeof(ss)) != NO || ss[0] != 0xa5)
		return(host_fail("hqc fuse short"));
	n++;
	if(mp_crypto_hqc_decaps_fuse(0, 0, 0, 0, MP_CRYPTO_HQC_CT, ss, sizeof(ss)) != NO || ss[0] != 0xa5)
		return(host_fail("hqc fuse null"));
	n++;
#ifdef MP_CRYPTO_SCA
	_slab_set();
	if(mp_crypto_hqc_priv_import(_slab, MP_CRYPTO_HQC_PRIV, _slab + 1, MP_CRYPTO_HQC_PRIV_PLAIN) != FALSE || !_slab_ok())
		return(host_fail("hqc import overlap"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_priv_export(_slab, MP_CRYPTO_HQC_PRIV, _slab, MP_CRYPTO_HQC_PRIV_PLAIN) != FALSE || !_slab_ok())
		return(host_fail("hqc export overlap"));
	n++;
	_slab_set();
	if(mp_crypto_hqc_priv_export(_slab, MP_CRYPTO_HQC_PRIV, _slab + 1, MP_CRYPTO_HQC_PRIV_PLAIN) != FALSE || !_slab_ok())
		return(host_fail("hqc export overlap off"));
	n++;
#endif
	if(mp_crypto_hqc_encaps(pub, MP_CRYPTO_HQC_PUB, pub, MP_CRYPTO_HQC_COINS, ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
		return(host_fail("hqc encaps coins alias pub"));
	host_invalid_n += n;
	host_valid_n++;
	return(0);
}

static int _failure_paths(const uint8_t *seed, uint8_t *priv, const uint8_t *pub, const uint8_t *ct, const uint8_t *ss) {
	uint8_t slots[2u * MP_CRYPTO_HQC_PRIV + 1u];
	uint8_t pk[MP_CRYPTO_HQC_PUB], back[MP_CRYPTO_HQC_SS], expected[MP_CRYPTO_HQC_SS];
	uint8_t seed_pke[32], sigma[_K], h[32];
	uint8_t *src = slots + 1, *dst = src + MP_CRYPTO_HQC_PRIV;

	memset(slots, 0xa5, sizeof(slots));
	memset(pk, 0xa5, sizeof(pk));
	for(_hqc_test_exhaust = _HQC_EXHAUST_Y; _hqc_test_exhaust <= _HQC_EXHAUST_X; _hqc_test_exhaust++) {
		if(mp_crypto_hqc_keypair(seed, MP_CRYPTO_HQC_SEED, slots, MP_CRYPTO_HQC_PRIV, pk, sizeof(pk)) != FALSE
			|| !_all_bytes(slots, sizeof(slots), 0xa5) || !_all_bytes(pk, sizeof(pk), 0xa5))
			return(host_fail("hqc exhausted keypair"));
		host_invalid_n++;
#ifdef MP_CRYPTO_SCA
		if(mp_crypto_hqc_priv_import(slots, MP_CRYPTO_HQC_PRIV, seed, MP_CRYPTO_HQC_SEED) != FALSE
			|| !_all_bytes(slots, sizeof(slots), 0xa5))
			return(host_fail("hqc exhausted import"));
		host_invalid_n++;
#endif
	}
	_xof_dom(&_hqc_ws[0], seed, 32, (uint8_t)_K);
	_squeeze(&_hqc_ws[0], seed_pke, sizeof(seed_pke));
	_squeeze(&_hqc_ws[0], sigma, sizeof(sigma));
	_hqc_test_exhaust = _HQC_EXHAUST_DECRYPT;
	if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, sizeof(back)) != YES
		|| memcmp(back, ss, sizeof(back)) == 0)
		return(host_fail("hqc exhausted decaps"));
#ifdef MP_CRYPTO_SCA
	/* y is exhausted inside the same stream that rebuilds ek, so J is
	 * taken under that public polynomial, which replaced the cache. */
	_hash_h(h, priv + _OFF_EK);
#else
	_hash_h(h, pub);
#endif
	_hash_j(expected, h, sigma, ct, ct + _VEC_N, ct + _VEC_N + _VEC_N1N2);
	if(memcmp(back, expected, sizeof(back)) != 0)
		return(host_fail("hqc exhausted decaps"));
	_hqc_test_exhaust = _HQC_EXHAUST_NONE;
	host_valid_n++;

	memcpy(src, priv, MP_CRYPTO_HQC_PRIV);
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_hqc_decaps_to(src, MP_CRYPTO_HQC_PRIV, src, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, sizeof(back)) != NO
		|| mp_crypto_hqc_decaps_to(src, MP_CRYPTO_HQC_PRIV, slots, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, sizeof(back)) != NO
		|| mp_crypto_hqc_decaps_to(src, MP_CRYPTO_HQC_PRIV, src + 1, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, sizeof(back)) != NO
		|| mp_crypto_hqc_decaps_to(src, MP_CRYPTO_HQC_PRIV, dst, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, src, sizeof(back)) != NO
		|| mp_crypto_hqc_decaps_to(src, MP_CRYPTO_HQC_PRIV, dst, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, dst, sizeof(back)) != NO
		|| memcmp(src, priv, MP_CRYPTO_HQC_PRIV) != 0 || slots[0] != 0xa5
		|| !_all_bytes(dst, MP_CRYPTO_HQC_PRIV, 0xa5) || !_all_bytes(back, sizeof(back), 0xa5))
		return(host_fail("hqc decaps_to overlap"));
	host_invalid_n += 5;
	if(mp_crypto_hqc_decaps_to(src, MP_CRYPTO_HQC_PRIV, dst, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, sizeof(back)) != YES
		|| memcmp(back, ss, sizeof(back)) != 0 || memcmp(src, priv, MP_CRYPTO_HQC_PRIV) != 0)
		return(host_fail("hqc decaps_to adjacent"));
	host_valid_n++;
	return(_api_ranges(pub));
}

int main(void) {
	uint8_t seed[MP_CRYPTO_HQC_SEED];
	uint8_t coins[MP_CRYPTO_HQC_COINS];
	uint8_t priv[MP_CRYPTO_HQC_PRIV];
	uint8_t pub[MP_CRYPTO_HQC_PUB];
	uint8_t ct[MP_CRYPTO_HQC_CT];
	uint8_t ss[MP_CRYPTO_HQC_SS];
	uint8_t back[MP_CRYPTO_HQC_SS];
	uint8_t rej[MP_CRYPTO_HQC_SS];

	memset(seed, 0x11, sizeof(seed));
	memset(coins, 0x22, sizeof(coins));
#ifdef MP_CRYPTO_SCA
	if(_sca_algebra_ok() != YES)
		return(host_fail("hqc sca algebra"));
	{
		uint8_t plain[MP_CRYPTO_HQC_PRIV_PLAIN];
		uint8_t imported[MP_CRYPTO_HQC_PRIV];
		uint8_t copy[MP_CRYPTO_HQC_PRIV];
		uint8_t slot[MP_CRYPTO_HQC_PRIV];
		uint8_t scratch[MP_CRYPTO_HQC_PRIV];
		uint8_t upub[MP_CRYPTO_HQC_PUB];
		uint8_t refsk[MP_CRYPTO_HQC_PRIV_PLAIN];
		uint8_t refpk[MP_CRYPTO_HQC_PUB];

		if(mp_crypto_hqc_keypair(seed, sizeof(seed), priv, MP_CRYPTO_HQC_PRIV, pub, MP_CRYPTO_HQC_PUB) != TRUE)
			return(host_fail("hqc keypair"));
		_hqc_lock_calls = _hqc_unlock_calls = 0;
		if(mp_crypto_hqc_priv_export(priv, MP_CRYPTO_HQC_PRIV, plain, sizeof(plain)) != TRUE)
			return(host_fail("hqc export"));
		if(_hqc_lock_calls != 1 || _hqc_unlock_calls != 1)
			return(host_fail("hqc export lock"));
		if(memcmp(plain, seed, MP_CRYPTO_HQC_SEED) != 0)
			return(host_fail("hqc export bytes"));
		if(_hqc_keypair_locked(&_hqc_ws[0], seed, sizeof(seed), refsk, refpk) != TRUE)
			return(host_fail("hqc ref key"));
		if(memcmp(refpk, pub, sizeof(pub)) != 0 || memcmp(refsk, plain, sizeof(plain)) != 0)
			return(host_fail("hqc masked kat"));
		_hqc_lock_calls = _hqc_unlock_calls = 0;
		if(mp_crypto_hqc_priv_import(imported, sizeof(imported), plain, sizeof(plain)) != TRUE)
			return(host_fail("hqc import"));
		if(_hqc_lock_calls != 1 || _hqc_unlock_calls != 1)
			return(host_fail("hqc import lock"));
		{
			uint8_t inplace[MP_CRYPTO_HQC_PRIV];
			uint8_t out[MP_CRYPTO_HQC_PRIV_PLAIN];
			uint8_t image[MP_CRYPTO_HQC_PRIV + 1u];
			uint8_t saved[MP_CRYPTO_HQC_PRIV + 1u];

			memset(inplace, 0x5a, sizeof(inplace));
			memcpy(inplace, plain, sizeof(plain));
			if(mp_crypto_hqc_priv_import(inplace, sizeof(inplace), inplace, sizeof(plain)) != TRUE)
				return(host_fail("hqc import inplace"));
			if(mp_crypto_hqc_priv_export(inplace, sizeof(inplace), out, sizeof(out)) != TRUE || memcmp(out, plain, sizeof(plain)) != 0)
				return(host_fail("hqc import inplace export"));
			memset(image, 0xa5, sizeof(image));
			memcpy(image + 1, plain, sizeof(plain));
			memcpy(saved, image, sizeof(image));
			if(mp_crypto_hqc_priv_import(image, MP_CRYPTO_HQC_PRIV, image + 1, sizeof(plain)) != FALSE || memcmp(image, saved, sizeof(image)) != 0)
				return(host_fail("hqc import partial"));
		}
		if(mp_crypto_hqc_encaps(pub, MP_CRYPTO_HQC_PUB, coins, sizeof(coins), ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
			return(host_fail("hqc encaps"));
		if(_failure_paths(seed, priv, pub, ct, ss))
			return(1);
#if MP_CRYPTO_SCA_ENCAPS
		{
			uint8_t cts[MP_CRYPTO_HQC_CT];
			uint8_t sss[MP_CRYPTO_HQC_SS];

			if(_hqc_encaps_locked(&_hqc_ws[0], pub, coins, sizeof(coins), sss, cts) != MP_CRYPTO_HQC_CT)
				return(host_fail("hqc ref encaps"));
			if(memcmp(cts, ct, sizeof(ct)) != 0 || memcmp(sss, ss, sizeof(ss)) != 0)
				return(host_fail("hqc masked encaps"));
		}
#endif
		memcpy(copy, imported, sizeof(imported));
		if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != YES || memcmp(back, ss, sizeof(ss)) != 0)
			return(host_fail("hqc import decaps"));
		if(memcmp(copy, imported, _OFF_EK) == 0)
			return(host_fail("hqc shares stuck"));
		memcpy(copy, imported, sizeof(imported));
		memset(slot, 0xa5, sizeof(slot));
		if(mp_crypto_hqc_decaps_to(imported, MP_CRYPTO_HQC_PRIV, slot, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != YES || memcmp(back, ss, sizeof(ss)) != 0)
			return(host_fail("hqc decaps_to"));
		if(memcmp(imported, copy, sizeof(imported)) != 0)
			return(host_fail("hqc decaps_to touched"));
		if(memcmp(slot, copy, _OFF_EK) == 0)
			return(host_fail("hqc decaps_to stuck"));
		if(memcmp(slot + _OFF_EK, copy + _OFF_EK, MP_CRYPTO_HQC_PUB) != 0)
			return(host_fail("hqc decaps_to pk"));
		if(mp_crypto_hqc_decaps(slot, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, rej, MP_CRYPTO_HQC_SS) != YES || memcmp(rej, ss, sizeof(ss)) != 0)
			return(host_fail("hqc decaps_to use"));
		memcpy(copy, imported, sizeof(imported));
		if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, rej, MP_CRYPTO_HQC_SS) != YES || memcmp(rej, ss, sizeof(ss)) != 0)
			return(host_fail("hqc decaps again"));
		if(memcmp(copy, imported, _OFF_EK) == 0)
			return(host_fail("hqc shares stuck again"));
		{
			uint8_t ct2[MP_CRYPTO_HQC_CT];
			uint8_t ss2[MP_CRYPTO_HQC_SS];
			uint8_t back2[MP_CRYPTO_HQC_SS];

			if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB, ss2, MP_CRYPTO_HQC_SS, ct2, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
				return(host_fail("hqc encaps_rng"));
			if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct2, MP_CRYPTO_HQC_CT, back2, MP_CRYPTO_HQC_SS) != YES || memcmp(back2, ss2, sizeof(ss2)) != 0)
				return(host_fail("hqc encaps_rng decaps"));
			memset(ct2, 0xa5, sizeof(ct2));
			memset(ss2, 0xa5, sizeof(ss2));
			if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB - 1, ss2, MP_CRYPTO_HQC_SS, ct2, MP_CRYPTO_HQC_CT) != 0 || ct2[0] != 0xa5 || ss2[0] != 0xa5)
				return(host_fail("hqc encaps_rng short"));
			_hqc_rng_fail = 1;
			if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB, ss2, MP_CRYPTO_HQC_SS, ct2, MP_CRYPTO_HQC_CT) != 0 || ct2[0] != 0xa5 || ss2[0] != 0xa5)
				return(host_fail("hqc rng"));
			_hqc_rng_fail = 0;
		}
		{
			uint8_t key[MP_CRYPTO_HQC_PRIV];
			uint8_t good[MP_CRYPTO_HQC_PUB];
			uint8_t seed2[MP_CRYPTO_HQC_SEED];
			uint8_t priv2[MP_CRYPTO_HQC_PRIV];
			uint8_t pub2[MP_CRYPTO_HQC_PUB];
			uint8_t badct[MP_CRYPTO_HQC_CT];
			uint8_t expect[MP_CRYPTO_HQC_SS];
			uint8_t hh[32], sigma[32], seed_pke[32];

			memcpy(key, imported, sizeof(key));
			memcpy(good, key + _OFF_EK, sizeof(good));
			key[_OFF_EK + MP_CRYPTO_HQC_PUB - 1u] ^= 1u;
			if(mp_crypto_hqc_decaps(key, sizeof(key), ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
				return(host_fail("hqc ek corrupt"));
			if(memcmp(key + _OFF_EK, good, sizeof(good)) != 0)
				return(host_fail("hqc ek heal"));
			memset(seed2, 0x3c, sizeof(seed2));
			if(mp_crypto_hqc_keypair(seed2, sizeof(seed2), priv2, sizeof(priv2), pub2, sizeof(pub2)) != TRUE)
				return(host_fail("hqc other key"));
			memcpy(key, imported, sizeof(key));
			memcpy(key + _OFF_EK, pub2, sizeof(pub2));
			if(mp_crypto_hqc_decaps(key, sizeof(key), ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
				return(host_fail("hqc ek substitute"));
			if(memcmp(key + _OFF_EK, good, sizeof(good)) != 0)
				return(host_fail("hqc ek substitute heal"));
			memcpy(key, imported, sizeof(key));
			memcpy(key + _OFF_EK, pub2, sizeof(pub2));
			memcpy(badct, ct, sizeof(ct));
			badct[80] ^= 1u;
			if(mp_crypto_hqc_decaps(key, sizeof(key), badct, sizeof(badct), rej, sizeof(rej)) != YES || memcmp(rej, ss, sizeof(ss)) == 0)
				return(host_fail("hqc ek substitute flip"));
			_xof_dom(&_hqc_ws[0], seed, 32, (uint8_t)_K);
			_squeeze(&_hqc_ws[0], seed_pke, sizeof(seed_pke));
			_squeeze(&_hqc_ws[0], sigma, _K);
			_hash_h(hh, pub);
			_hash_j(expect, hh, sigma, badct, badct + _VEC_N, badct + _VEC_N + _VEC_N1N2);
			if(memcmp(rej, expect, sizeof(expect)) != 0)
				return(host_fail("hqc ek substitute J"));
			memcpy(key, imported, sizeof(key));
			_hqc_test_exhaust = _HQC_EXHAUST_X;
			if(mp_crypto_hqc_decaps(key, sizeof(key), ct, sizeof(ct), rej, sizeof(rej)) != YES || memcmp(rej, ss, sizeof(ss)) == 0)
				return(host_fail("hqc exhaust x"));
			_hash_h(hh, key + _OFF_EK);
			_hash_j(expect, hh, sigma, ct, ct + _VEC_N, ct + _VEC_N + _VEC_N1N2);
			if(memcmp(rej, expect, sizeof(expect)) != 0)
				return(host_fail("hqc exhaust x J"));
			if(mp_crypto_hqc_decaps(key, sizeof(key), ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, rej, sizeof(rej)) != 0)
				return(host_fail("hqc exhaust x again"));
			_hqc_test_exhaust = _HQC_EXHAUST_NONE;
		}
		ct[100] ^= 1;
		if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, rej, MP_CRYPTO_HQC_SS) != YES || memcmp(rej, ss, sizeof(ss)) == 0)
			return(host_fail("hqc flip"));
		if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != YES || memcmp(back, rej, sizeof(ss)) != 0)
			return(host_fail("hqc flip again"));
		memset(back, 0xa5, sizeof(back));
		if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT - 1, back, MP_CRYPTO_HQC_SS) != NO || back[0] != 0xa5)
			return(host_fail("hqc short"));
		memcpy(copy, imported, sizeof(imported));
		memset(back, 0xa5, sizeof(back));
		test_mask_entropy_fail = 1;
		if(mp_crypto_hqc_decaps(imported, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != NO || back[0] != 0xa5)
			return(host_fail("hqc entropy decaps"));
		if(memcmp(copy, imported, sizeof(imported)) != 0)
			return(host_fail("hqc entropy key"));
		memset(slot, 0xa5, sizeof(slot));
		memset(back, 0xa5, sizeof(back));
		if(mp_crypto_hqc_decaps_to(imported, MP_CRYPTO_HQC_PRIV, slot, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != NO || back[0] != 0xa5 || slot[0] != 0xa5)
			return(host_fail("hqc entropy decaps_to"));
		if(memcmp(copy, imported, sizeof(imported)) != 0)
			return(host_fail("hqc entropy key to"));
		memset(scratch, 0x5a, sizeof(scratch));
		memset(upub, 0x5a, sizeof(upub));
		if(mp_crypto_hqc_keypair(seed, sizeof(seed), scratch, sizeof(scratch), upub, sizeof(upub)) != FALSE)
			return(host_fail("hqc entropy keypair"));
		if(scratch[0] != 0x5a || upub[0] != 0x5a)
			return(host_fail("hqc entropy wrote"));
		memcpy(scratch, imported, sizeof(scratch));
		_hqc_lock_calls = _hqc_unlock_calls = 0;
		if(mp_crypto_hqc_priv_import(imported, sizeof(imported), plain, sizeof(plain)) != FALSE ||
		   memcmp(imported, scratch, sizeof(imported)) != 0)
			return(host_fail("hqc entropy import"));
		if(_hqc_lock_calls != 1 || _hqc_unlock_calls != 1)
			return(host_fail("hqc entropy import lock"));
#if MP_CRYPTO_SCA_ENCAPS
		memset(ct, 0x5a, sizeof(ct));
		memset(ss, 0x5a, sizeof(ss));
		if(mp_crypto_hqc_encaps(pub, MP_CRYPTO_HQC_PUB, coins, sizeof(coins), ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != 0)
			return(host_fail("hqc entropy encaps"));
		if(ct[0] != 0x5a || ss[0] != 0x5a)
			return(host_fail("hqc entropy encaps wrote"));
		if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB, ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != 0)
			return(host_fail("hqc entropy encaps_rng"));
		if(ct[0] != 0x5a || ss[0] != 0x5a)
			return(host_fail("hqc entropy encaps_rng wrote"));
#endif
		test_mask_entropy_fail = 0;
		host_valid_n++;
		host_invalid_n += 3;
		host_report("hqc");
		return(0);
	}
#else
	if(mp_crypto_hqc_keypair(seed, sizeof(seed), priv, MP_CRYPTO_HQC_PRIV, pub, MP_CRYPTO_HQC_PUB) != TRUE)
		return(host_fail("hqc keypair"));
	if(mp_crypto_hqc_encaps(pub, MP_CRYPTO_HQC_PUB, coins, sizeof(coins), ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
		return(host_fail("hqc encaps"));
	if(_failure_paths(seed, priv, pub, ct, ss))
		return(1);
	if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != YES || memcmp(back, ss, sizeof(ss)) != 0)
		return(host_fail("hqc decaps"));
	{
		uint8_t ct2[MP_CRYPTO_HQC_CT];
		uint8_t ss2[MP_CRYPTO_HQC_SS];
		uint8_t back2[MP_CRYPTO_HQC_SS];

		if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB, ss2, MP_CRYPTO_HQC_SS, ct2, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
			return(host_fail("hqc encaps_rng"));
		if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct2, MP_CRYPTO_HQC_CT, back2, MP_CRYPTO_HQC_SS) != YES || memcmp(back2, ss2, sizeof(ss2)) != 0)
			return(host_fail("hqc encaps_rng decaps"));
		memset(ct2, 0xa5, sizeof(ct2));
		memset(ss2, 0xa5, sizeof(ss2));
		if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB - 1, ss2, MP_CRYPTO_HQC_SS, ct2, MP_CRYPTO_HQC_CT) != 0 || ct2[0] != 0xa5 || ss2[0] != 0xa5)
			return(host_fail("hqc encaps_rng short"));
		_hqc_rng_fail = 1;
		if(mp_crypto_hqc_encaps_rng(pub, MP_CRYPTO_HQC_PUB, ss2, MP_CRYPTO_HQC_SS, ct2, MP_CRYPTO_HQC_CT) != 0 || ct2[0] != 0xa5 || ss2[0] != 0xa5)
			return(host_fail("hqc rng"));
		_hqc_rng_fail = 0;
	}
	{
		uint8_t slot[MP_CRYPTO_HQC_PRIV];
		uint8_t saved[MP_CRYPTO_HQC_PRIV];

		memcpy(saved, priv, sizeof(priv));
		if(mp_crypto_hqc_decaps_to(priv, sizeof(priv), slot, sizeof(slot), ct, sizeof(ct), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
			return(host_fail("hqc decaps_to"));
		if(memcmp(slot, saved, sizeof(saved)) != 0 || memcmp(priv, saved, sizeof(saved)) != 0)
			return(host_fail("hqc decaps_to copy"));
		memset(slot, 0xa5, sizeof(slot));
		memset(back, 0xa5, sizeof(back));
		if(mp_crypto_hqc_decaps_to(priv, sizeof(priv), slot, sizeof(slot), ct, sizeof(ct) - 1, back, sizeof(back)) != NO || back[0] != 0xa5 || slot[0] != 0xa5)
			return(host_fail("hqc decaps_to short"));
	}
	host_valid_n++;
	memset(back, 0xa5, sizeof(back));
	if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT - 1, back, MP_CRYPTO_HQC_SS) != NO || back[0] != 0xa5)
		return(host_fail("hqc short"));
	host_invalid_n++;
	host_invalid_n++;
	ct[100] ^= 1;
	if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, rej, MP_CRYPTO_HQC_SS) != YES || memcmp(rej, ss, sizeof(ss)) == 0)
		return(host_fail("hqc flip"));
	if(mp_crypto_hqc_decaps(priv, MP_CRYPTO_HQC_PRIV, ct, MP_CRYPTO_HQC_CT, back, MP_CRYPTO_HQC_SS) != YES || memcmp(back, rej, sizeof(ss)) != 0)
		return(host_fail("hqc flip again"));
	host_invalid_n++;
	host_report("hqc");
	return(0);
#endif
}
