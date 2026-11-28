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

/* Host known answer. Not linked into the firmware.
 * LMS_SHA256_M32_H5 / LMOTS_SHA256_N32_W8, seed 0x11 * 32, message "miniPhi".
 * The digest locks those bytes. persist is RAM-only: this is a test key. */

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

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../../task/task.c"
#include "../../../../task/sched/preempt.c"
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

int main(void) {
	mp_crypto_lms_priv_t sk;
	uint8_t seed[32];
	uint8_t pub[MP_CRYPTO_LMS_PUB];
	uint8_t sig[MP_CRYPTO_LMS_SIG];
	uint8_t sig2[MP_CRYPTO_LMS_SIG];
	uint8_t bad[MP_CRYPTO_LMS_SIG];
	uint8_t pk[MP_CRYPTO_LMS_PUB];
	uint8_t dig[32];
	static const uint8_t exp_pub[32] = {
		0xe9, 0x12, 0x92, 0xd0, 0x9e, 0xe5, 0x32, 0xd1,
		0xcb, 0xdc, 0x01, 0xf7, 0xf7, 0x59, 0xa2, 0x29,
		0xb8, 0x7d, 0xb2, 0xcc, 0xc8, 0x26, 0x80, 0x74,
		0x5a, 0xf9, 0xd1, 0xec, 0x3f, 0x3b, 0x96, 0xfb
	};
	static const uint8_t exp_sig[32] = {
		0xe8, 0xf8, 0xca, 0xd7, 0x57, 0xf6, 0xa1, 0x59,
		0x3c, 0x22, 0xa2, 0x63, 0xb5, 0x27, 0x00, 0x0f,
		0x74, 0x11, 0x0b, 0x6c, 0x7b, 0x73, 0x40, 0x7a,
		0x89, 0x5d, 0xad, 0x83, 0x8e, 0x62, 0x73, 0xae
	};

	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_lms_keypair(seed, 32, &sk, pub) != TRUE)
		return(host_fail("lms keypair"));
	sk.persist = _lms_testkey_persist;
	sk.user = NULL;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig) != MP_CRYPTO_LMS_SIG)
		return(host_fail("lms sign"));
	if(sk.q != 1)
		return(host_fail("lms q advance"));
	mp_crypto_sha256(pub, sizeof(pub), dig);
	if(memcmp(dig, exp_pub, 32) != 0)
		return(host_fail("lms pub bytes"));
	mp_crypto_sha256(sig, sizeof(sig), dig);
	if(memcmp(dig, exp_sig, 32) != 0)
		return(host_fail("lms sig bytes"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("lms verify"));
	host_valid_n++;
	if(mp_crypto_lms_sign(&sk, "miniPhi", 7, sig2) != MP_CRYPTO_LMS_SIG)
		return(host_fail("lms sign 2"));
	if(sk.q != 2)
		return(host_fail("lms q advance 2"));
	if(memcmp(sig, sig2, MP_CRYPTO_LMS_SIG) == 0)
		return(host_fail("lms q"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig2, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("lms verify 2"));
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) != YES)
		return(host_fail("lms verify 1"));
	memcpy(bad, sig, sizeof(bad));
	bad[20] ^= 1;
	if(mp_crypto_lms_verify(pub, "miniPhi", 7, bad, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("lms sig"));
	if(mp_crypto_lms_verify(pub, "miniPhj", 7, sig, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("lms msg"));
	memcpy(pk, pub, sizeof(pk));
	pk[30] ^= 1;
	if(mp_crypto_lms_verify(pk, "miniPhi", 7, sig, MP_CRYPTO_LMS_SIG) == YES)
		return(host_fail("lms pk"));
	host_invalid_n += 3;
	host_report("lms");
	return(0);
}
