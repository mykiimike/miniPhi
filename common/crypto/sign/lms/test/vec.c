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

/* Host vectors. Not linked into the firmware.
 * LMS_SHA256_M32_H5 / LMOTS_SHA256_N32_W8.
 * A 48-byte keygen seed is SEED then I. persist is RAM-only: a test key. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

/* The crypto lock reads the task ceiling. Same host scheduler as state.c. */
#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_LMS
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/lms.h>
#include <hostcrypto.h>
#include "rfc8554.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#include "../../../lock/lock.c"
#include "../lms.c"

/* Throwaway test key. Acknowledges q in RAM. No non-volatile store. */
static mp_ret_t _lms_testkey_persist(const mp_crypto_lms_priv_t *priv, void *user) {
	(void)priv;
	(void)user;
	return(TRUE);
}

static int _eq(const char *what, const void *a, const void *b, unsigned int n) {
	if(memcmp(a, b, n) != 0)
		return(host_fail(what));
	host_valid_n++;
	return(0);
}

static int _yes(const char *what, mp_bool_t v) {
	if(v != YES)
		return(host_fail(what));
	host_valid_n++;
	return(0);
}

static int _no(const char *what, mp_bool_t v) {
	if(v == YES)
		return(host_fail(what));
	host_invalid_n++;
	return(0);
}

/* seed48 is SEED || I. */
static int _key48(const char *what, const uint8_t seed[32], const uint8_t I[16], const uint8_t *pub_exp, mp_crypto_lms_priv_t *sk, uint8_t *pub) {
	uint8_t in[48];

	memcpy(in, seed, 32);
	memcpy(in + 32, I, 16);
	if(mp_crypto_lms_keypair(in, sizeof(in), sk, pub) != TRUE)
		return(host_fail(what));
	if(memcmp(sk->seed, seed, 32) != 0 || memcmp(sk->I, I, 16) != 0 || sk->q != 0)
		return(host_fail(what));
	return(_eq(what, pub, pub_exp, MP_CRYPTO_LMS_PUB));
}

static int _sign_at(const char *what, mp_crypto_lms_priv_t *sk, uint32_t q, const void *msg, unsigned int len, const uint8_t *sig_exp, uint8_t *sig) {
	sk->q = q;
	sk->persist = _lms_testkey_persist;
	sk->load = NULL;
	sk->user = NULL;
	if(mp_crypto_lms_sign(sk, msg, len, sig) != MP_CRYPTO_LMS_SIG)
		return(host_fail(what));
	if(sk->q != q + 1)
		return(host_fail(what));
	return(_eq(what, sig, sig_exp, MP_CRYPTO_LMS_SIG));
}

static int _flips(const char *what, const uint8_t *pub, const uint8_t *msg, unsigned int len, const uint8_t *sig) {
	uint8_t bad[MP_CRYPTO_LMS_SIG];
	uint8_t pk[MP_CRYPTO_LMS_PUB];
	uint8_t mcopy[256];

	if(!len || len > sizeof(mcopy))
		return(host_fail(what));
	memcpy(bad, sig, sizeof(bad));
	bad[20] ^= 1;
	if(_no(what, mp_crypto_lms_verify(pub, msg, len, bad, MP_CRYPTO_LMS_SIG)))
		return(1);
	memcpy(mcopy, msg, len);
	mcopy[len - 1] ^= 1;
	if(_no(what, mp_crypto_lms_verify(pub, mcopy, len, sig, MP_CRYPTO_LMS_SIG)))
		return(1);
	memcpy(pk, pub, sizeof(pk));
	pk[30] ^= 1;
	if(_no(what, mp_crypto_lms_verify(pk, msg, len, sig, MP_CRYPTO_LMS_SIG)))
		return(1);
	if(_no(what, mp_crypto_lms_verify(pub, msg, len, sig, MP_CRYPTO_LMS_SIG - 1)))
		return(1);
	if(_no(what, mp_crypto_lms_verify(pub, msg, len, sig, MP_CRYPTO_LMS_SIG + 1)))
		return(1);
	if(_no(what, mp_crypto_lms_verify(pub, msg, len, sig, 0)))
		return(1);
	return(0);
}

/* A 32-byte seed must not publish any 16-byte window of SEED as I. */
static int _i32(void) {
	mp_crypto_lms_priv_t sk;
	uint8_t pub[MP_CRYPTO_LMS_PUB];
	uint8_t pre[35];
	uint8_t dig[32];
	unsigned int off;

	if(mp_crypto_lms_keypair(rfc8554_tc2_l1_seed, 32, &sk, pub) != TRUE)
		return(host_fail("lms i32 keypair"));
	memcpy(pre, rfc8554_tc2_l1_seed, 32);
	pre[32] = 0xff;
	pre[33] = 0xff;
	pre[34] = 0xff;
	mp_crypto_sha256(pre, sizeof(pre), dig);
	if(memcmp(sk.I, dig, 16) != 0 || memcmp(pub + 8, dig, 16) != 0)
		return(host_fail("lms i32 derive"));
	if(memcmp(sk.seed, rfc8554_tc2_l1_seed, 32) != 0)
		return(host_fail("lms i32 seed"));
	for(off = 0; off + 16 <= 32; off++) {
		if(memcmp(rfc8554_tc2_l1_seed + off, pub + 8, 16) == 0)
			return(host_fail("lms i32 window"));
	}
	host_valid_n++;
	return(0);
}

static int _ots(void) {
	uint8_t K[MP_CRYPTO_LMS_N];
	unsigned int slot;
	mp_crypto_lock_t key;
	struct _lms_ws *ws;
	int rc;

	key = mp_crypto_pool_take(&_lms_pool, &slot);
	ws = &_lms_ws[slot];
#ifdef MP_CRYPTO_SCA
	if(_sca_begin(ws, rfc8554_nist_ots_I, rfc8554_nist_ots_seed) != TRUE) {
		mp_crypto_pool_give(&_lms_pool, slot, key);
		return(host_fail("lms ots sca"));
	}
#endif
	_lmots_pub(ws, K, rfc8554_nist_ots_I, rfc8554_nist_ots_q, rfc8554_nist_ots_seed);
#ifdef MP_CRYPTO_SCA
	_sca_end(ws);
#endif
	mp_crypto_pool_give(&_lms_pool, slot, key);
	rc = _eq("lms ots K", K, rfc8554_nist_ots_K, sizeof(K));
	mp_crypto_wipe(K, sizeof(K));
	return(rc);
}

int main(void) {
	mp_crypto_lms_priv_t sk;
	uint8_t pub[MP_CRYPTO_LMS_PUB];
	uint8_t sig[MP_CRYPTO_LMS_SIG];
	uint8_t sig2[MP_CRYPTO_LMS_SIG];

	if(_key48("lms tc2 pub", rfc8554_tc2_l1_seed, rfc8554_tc2_l1_I, rfc8554_tc2_l1_pub, &sk, pub))
		return(1);
	if(_sign_at("lms tc2 sig", &sk, rfc8554_tc2_l1_q, rfc8554_tc2_l1_msg, sizeof(rfc8554_tc2_l1_msg), rfc8554_tc2_l1_sig, sig))
		return(1);
	if(_yes("lms tc2 verify", mp_crypto_lms_verify(pub, rfc8554_tc2_l1_msg, sizeof(rfc8554_tc2_l1_msg), sig, MP_CRYPTO_LMS_SIG)))
		return(1);

	if(_key48("lms nist pub", rfc8554_nist_zero_seed, rfc8554_nist_zero_I, rfc8554_nist_zero_pub, &sk, pub))
		return(1);

	if(_key48("lms hs pub", rfc8554_hs_seed, rfc8554_hs_I, rfc8554_hs_pub, &sk, pub))
		return(1);
	if(_sign_at("lms hs sig", &sk, rfc8554_hs_q, rfc8554_hs_msg, sizeof(rfc8554_hs_msg), rfc8554_hs_sig, sig))
		return(1);
	if(mp_crypto_lms_sign(&sk, rfc8554_hs_msg, sizeof(rfc8554_hs_msg), sig2) != MP_CRYPTO_LMS_SIG)
		return(host_fail("lms sign 2"));
	if(sk.q != rfc8554_hs_q + 2 || memcmp(sig, sig2, MP_CRYPTO_LMS_SIG) == 0)
		return(host_fail("lms q"));
	if(_yes("lms verify 2", mp_crypto_lms_verify(pub, rfc8554_hs_msg, sizeof(rfc8554_hs_msg), sig2, MP_CRYPTO_LMS_SIG)))
		return(1);
	if(_yes("lms verify 1", mp_crypto_lms_verify(pub, rfc8554_hs_msg, sizeof(rfc8554_hs_msg), sig, MP_CRYPTO_LMS_SIG)))
		return(1);

	if(_yes("lms tc1 l0", mp_crypto_lms_verify(rfc8554_tc1_l0_pub, rfc8554_tc1_l0_msg, sizeof(rfc8554_tc1_l0_msg), rfc8554_tc1_l0_sig, sizeof(rfc8554_tc1_l0_sig))))
		return(1);
	if(_yes("lms tc1 l1", mp_crypto_lms_verify(rfc8554_tc1_l1_pub, rfc8554_tc1_l1_msg, sizeof(rfc8554_tc1_l1_msg), rfc8554_tc1_l1_sig, sizeof(rfc8554_tc1_l1_sig))))
		return(1);
	if(_yes("lms tc2 ext", mp_crypto_lms_verify(rfc8554_tc2_l1_pub, rfc8554_tc2_l1_msg, sizeof(rfc8554_tc2_l1_msg), rfc8554_tc2_l1_sig, sizeof(rfc8554_tc2_l1_sig))))
		return(1);
	if(_yes("lms hs ext", mp_crypto_lms_verify(rfc8554_hs_pub, rfc8554_hs_msg, sizeof(rfc8554_hs_msg), rfc8554_hs_sig, sizeof(rfc8554_hs_sig))))
		return(1);

	if(_flips("lms tc1 l0", rfc8554_tc1_l0_pub, rfc8554_tc1_l0_msg, sizeof(rfc8554_tc1_l0_msg), rfc8554_tc1_l0_sig))
		return(1);
	if(_flips("lms tc1 l1", rfc8554_tc1_l1_pub, rfc8554_tc1_l1_msg, sizeof(rfc8554_tc1_l1_msg), rfc8554_tc1_l1_sig))
		return(1);
	if(_flips("lms tc2", rfc8554_tc2_l1_pub, rfc8554_tc2_l1_msg, sizeof(rfc8554_tc2_l1_msg), rfc8554_tc2_l1_sig))
		return(1);
	if(_flips("lms hs", rfc8554_hs_pub, rfc8554_hs_msg, sizeof(rfc8554_hs_msg), rfc8554_hs_sig))
		return(1);

	if(_ots())
		return(1);
	if(_i32())
		return(1);
	host_report("lms");
	return(0);
}
