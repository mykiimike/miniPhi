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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host state machine. Not linked into the firmware.
 * This build is LMS_SHA256_M32_H5 only, so exhaustion is q >= 2^5.
 * persist is RAM-only and names a throwaway test key.
 * The preemptive scheduler is up so a callback can see the kernel ceiling. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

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

#define EV_PERSIST 1
#define EV_DONE 2

typedef struct lms_watch_s {
	int events[4];
	int n;
	int calls;
	int load_calls;
	int intact;
	int ceiling;
	int skip_store;
	int load_fail;
	/* stands in for a second core: persist signs again before it stores */
	mp_crypto_lms_priv_t *nest;
	uint8_t *nest_sig;
	unsigned int nest_ret;
	uint32_t q_seen;
	uint32_t nv;
	uint8_t *sig;
	unsigned siglen;
	uint8_t fill;
	int fail;
} lms_watch_t;

static mp_kernel_t _lms_kernel;
static mp_task_handler_t _lms_hdl;

static int _lms_saw_ceiling(void) {
	return(mp_task_sched_runpri(0) == MP_TASK_CEILING_KERNEL);
}

/* Throwaway test key. Records call order and whether sig was still
 * untouched. No non-volatile store: do not publish these signatures. */
static mp_ret_t _lms_testkey_persist(const mp_crypto_lms_priv_t *priv, void *user) {
	lms_watch_t *w = user;
	unsigned int i;

	w->calls++;
	if(_lms_saw_ceiling())
		w->ceiling = 1;
	if(w->n < 4)
		w->events[w->n++] = EV_PERSIST;
	w->q_seen = priv->q;
	w->intact = 1;
	if(w->sig) {
		for(i = 0; i < w->siglen; i++) {
			if(w->sig[i] != w->fill) {
				w->intact = 0;
				break;
			}
		}
	}
	if(w->fail)
		return(FALSE);
	if(w->nest) {
		mp_crypto_lms_priv_t *sk = w->nest;

		w->nest = NULL;
		w->nest_ret = mp_crypto_lms_sign(sk, "second", 6, w->nest_sig);
	}
	if(!w->skip_store)
		w->nv = priv->q;
	return(TRUE);
}

static mp_ret_t _lms_testkey_load(mp_crypto_lms_priv_t *stored, void *user) {
	lms_watch_t *w = user;

	w->load_calls++;
	if(_lms_saw_ceiling())
		w->ceiling = 1;
	if(w->load_fail)
		return(FALSE);
	memset(stored, 0, sizeof(*stored));
	stored->q = w->nv;
	return(TRUE);
}

static int _filled(const uint8_t *p, unsigned int n, uint8_t v) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i] != v)
			return(0);
	return(1);
}

static uint32_t _be32(const uint8_t *p) {
	return((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
}

static void _arm(mp_crypto_lms_priv_t *sk, lms_watch_t *w, uint8_t *sig, int fail) {
	memset(w, 0, sizeof(*w));
	w->sig = sig;
	w->siglen = MP_CRYPTO_LMS_SIG;
	w->fill = 0xa5;
	w->fail = fail;
	memset(sig, 0xa5, MP_CRYPTO_LMS_SIG);
	sk->persist = _lms_testkey_persist;
	sk->load = _lms_testkey_load;
	sk->user = w;
}

int main(void) {
	mp_crypto_lms_priv_t sk;
	lms_watch_t w;
	uint8_t seed[32];
	uint8_t pub[MP_CRYPTO_LMS_PUB];
	uint8_t pk[MP_CRYPTO_LMS_PUB];
	uint8_t sig[MP_CRYPTO_LMS_SIG];
	uint8_t sig2[MP_CRYPTO_LMS_SIG];
	uint8_t bad[MP_CRYPTO_LMS_SIG];
	uint32_t q0, q1, q2, burned;
	unsigned int type_at;
	mp_crypto_lock_t held;

	memset(&_lms_kernel, 0, sizeof(_lms_kernel));
	mp_task_init(&_lms_kernel, &_lms_hdl);
	held = mp_crypto_lock();
	if(!_lms_saw_ceiling())
		return(host_fail("state ceiling"));
	mp_crypto_unlock(held);
	if(_lms_saw_ceiling())
		return(host_fail("state ceiling drop"));

	memset(seed, 0x22, sizeof(seed));
	if(mp_crypto_lms_keypair(seed, 32, &sk, pub) != TRUE)
		return(host_fail("state keypair"));
	if(sk.persist != NULL || sk.load != NULL || sk.user != NULL || sk.q != 0)
		return(host_fail("state init"));
	if((unsigned)((uint8_t *)&sk.q - (uint8_t *)&sk) != 48)
		return(host_fail("state layout"));
	if(sizeof(sk.I) + sizeof(sk.seed) + sizeof(sk.q) != MP_CRYPTO_LMS_PRIV)
		return(host_fail("state secret"));
	if(mp_crypto_lms_remaining(&sk) != MP_CRYPTO_LMS_LEAVES)
		return(host_fail("state remaining"));
	if(mp_crypto_lms_remaining(NULL) != 0)
		return(host_fail("state remaining null"));
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, NULL) != 0 || sk.q != 0)
		return(host_fail("state null sig"));
	memset(sig, 0xa5, sizeof(sig));
	if(mp_crypto_lms_sign(&sk, NULL, 7, sig) != 0 || sk.q != 0)
		return(host_fail("state bad msg"));
	if(!_filled(sig, sizeof(sig), 0))
		return(host_fail("state bad msg wipe"));

	/* NULL persist reserves the leaf and releases nothing. */
	memset(sig, 0xa5, sizeof(sig));
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0)
		return(host_fail("state null persist"));
	if(sk.q != 1 || !_filled(sig, sizeof(sig), 0))
		return(host_fail("state null persist q"));
	if(mp_crypto_lms_remaining(&sk) != (uint32_t)MP_CRYPTO_LMS_LEAVES - 1)
		return(host_fail("state null left"));

	_arm(&sk, &w, sig, 1);
	burned = sk.q;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0)
		return(host_fail("state persist fail"));
	if(w.calls != 1 || w.load_calls != 0 || w.ceiling || w.intact != 1 || w.events[0] != EV_PERSIST)
		return(host_fail("state persist order"));
	if(w.q_seen != burned + 1 || sk.q != burned + 1)
		return(host_fail("state persist q"));
	if(!_filled(sig, sizeof(sig), 0))
		return(host_fail("state persist wipe"));

	_arm(&sk, &w, sig, 0);
	q0 = sk.q;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != MP_CRYPTO_LMS_SIG)
		return(host_fail("state sign"));
	if(w.n < 4)
		w.events[w.n++] = EV_DONE;
	if(w.events[0] != EV_PERSIST || w.events[1] != EV_DONE || w.intact != 1)
		return(host_fail("state order"));
	if(w.load_calls != 1 || w.ceiling)
		return(host_fail("state persist locked"));
	if(w.q_seen != q0 + 1 || sk.q != q0 + 1 || _be32(sig) != q0 || _be32(sig) == burned)
		return(host_fail("state advance"));
	if(mp_crypto_lms_remaining(&sk) != (uint32_t)MP_CRYPTO_LMS_LEAVES - sk.q)
		return(host_fail("state left"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("state verify"));

	_arm(&sk, &w, sig2, 0);
	q1 = sk.q;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig2) != MP_CRYPTO_LMS_SIG)
		return(host_fail("state sign 2"));
	if(w.intact != 1 || w.ceiling || w.load_calls != 1 || sk.q != q1 + 1 || _be32(sig2) != q1)
		return(host_fail("state advance 2"));
	if(_be32(sig) == _be32(sig2) || memcmp(sig, sig2, MP_CRYPTO_LMS_SIG) == 0)
		return(host_fail("state shared q"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig2, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("state verify 2"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("state verify 1"));
	host_valid_n += 2;

	/* TRUE without storing the new q. The read-back is the previous counter. */
	_arm(&sk, &w, sig, 0);
	w.nv = sk.q;
	w.skip_store = 1;
	q0 = sk.q;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0)
		return(host_fail("state stale"));
	if(w.calls != 1 || w.load_calls != 1 || w.ceiling || w.intact != 1 || sk.q != q0 + 1)
		return(host_fail("state stale q"));
	if(!_filled(sig, sizeof(sig), 0))
		return(host_fail("state stale wipe"));
	_arm(&sk, &w, sig, 0);
	w.load_fail = 1;
	q1 = sk.q;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0)
		return(host_fail("state load fail"));
	if(w.calls != 1 || w.load_calls != 1 || w.ceiling || sk.q != q1 + 1)
		return(host_fail("state load q"));
	if(!_filled(sig, sizeof(sig), 0))
		return(host_fail("state load wipe"));
	host_invalid_n += 2;

	/* Out of order: the second signer stores q2+2, then the first stores
	 * q2+1 over it. The first one must write q2+2 back. */
	_arm(&sk, &w, sig, 0);
	w.sig = NULL;
	w.nest = &sk;
	w.nest_sig = sig2;
	q2 = sk.q;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != MP_CRYPTO_LMS_SIG || w.nest_ret != MP_CRYPTO_LMS_SIG)
		return(host_fail("state race sign"));
	if(w.nv != q2 + 2 || sk.q != q2 + 2 || w.calls != 3 || w.load_calls != 3 || w.ceiling)
		return(host_fail("state race persist"));
	if(_be32(sig) != q2 || _be32(sig2) != q2 + 1)
		return(host_fail("state race leaves"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES || mp_crypto_lms_verify(pub, "second", 6, sig2, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("state race verify"));
	host_valid_n += 2;

	_arm(&sk, &w, sig, 0);
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != MP_CRYPTO_LMS_SIG)
		return(host_fail("state after burn"));
	if(w.ceiling || w.load_calls != 1 || _be32(sig) == q0 || _be32(sig) == q1 || _be32(sig) != sk.q - 1)
		return(host_fail("state reused"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("state after burn verify"));
	host_valid_n++;

	memcpy(bad, sig, sizeof(bad));
	bad[3] ^= 1;
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, bad, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("state tamper q"));
	memcpy(bad, sig, sizeof(bad));
	bad[0] = 0;
	bad[1] = 0;
	bad[2] = 0;
	bad[3] = (uint8_t)MP_CRYPTO_LMS_LEAVES;
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, bad, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("state q range"));
	memcpy(bad, sig, sizeof(bad));
	bad[4] ^= 1;
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, bad, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("state ots type"));
	type_at = 8 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N;
	memcpy(bad, sig, sizeof(bad));
	bad[type_at] ^= 1;
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, bad, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("state lms type"));
	memcpy(pk, pub, sizeof(pk));
	pk[0] ^= 1;
	if(mp_crypto_lms_verify(pk, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("state pub type"));
	pk[0] ^= 1;
	pk[4] ^= 1;
	if(mp_crypto_lms_verify(pk, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("state pub ots"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG - 1) == YES)
		return(host_fail("state short"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG + 1) == YES)
		return(host_fail("state long"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, 0) == YES)
		return(host_fail("state empty"));
	host_invalid_n += 8;

	/* Last legal leaf, then permanent exhaustion at 2^h. */
	sk.q = MP_CRYPTO_LMS_LEAVES - 1;
	if(mp_crypto_lms_remaining(&sk) != 1)
		return(host_fail("state one left"));
	_arm(&sk, &w, sig, 0);
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != MP_CRYPTO_LMS_SIG)
		return(host_fail("state last"));
	if(w.intact != 1 || w.ceiling || sk.q != MP_CRYPTO_LMS_LEAVES || _be32(sig) != MP_CRYPTO_LMS_LEAVES - 1)
		return(host_fail("state last q"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("state last verify"));
	host_valid_n++;
	w.calls = 0;
	w.load_calls = 0;
	memset(sig, 0xa5, sizeof(sig));
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0)
		return(host_fail("state exhausted"));
	if(sk.q != MP_CRYPTO_LMS_LEAVES || w.calls != 0 || w.load_calls != 0 || mp_crypto_lms_remaining(&sk) != 0)
		return(host_fail("state exhausted stayed"));
	if(!_filled(sig, sizeof(sig), 0))
		return(host_fail("state exhausted wipe"));
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0 || sk.q != MP_CRYPTO_LMS_LEAVES)
		return(host_fail("state permanent"));
	sk.q = 0xffffffffu;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0 || sk.q != 0xffffffffu)
		return(host_fail("state no wrap"));
	host_invalid_n += 3;
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_lms_priv_t sk2;
		uint8_t pub2[MP_CRYPTO_LMS_PUB];
		uint32_t qe;

		memset(&sk2, 0x5a, sizeof(sk2));
		memset(pub2, 0x5a, sizeof(pub2));
		test_mask_entropy_fail = 1;
		if(mp_crypto_lms_keypair(seed, 32, &sk2, pub2) != FALSE)
			return(host_fail("state entropy keypair"));
		if(((uint8_t *)&sk2)[0] != 0x5a || pub2[0] != 0x5a)
			return(host_fail("state entropy keypair wrote"));
		qe = 4;
		sk.q = qe;
		_arm(&sk, &w, sig, 0);
		if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != 0 || sk.q != qe || w.calls != 0 || w.load_calls != 0)
			return(host_fail("state entropy sign"));
		if(!_filled(sig, sizeof(sig), 0))
			return(host_fail("state entropy wipe"));
		test_mask_entropy_fail = 0;
	}
#endif
	host_report("lms-state");
	return(0);
}
