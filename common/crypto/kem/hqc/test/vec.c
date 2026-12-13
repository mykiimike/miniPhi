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
/* Observe the crypto lock through the host's no-op task lock. */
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
		if(mp_crypto_hqc_priv_export(priv, MP_CRYPTO_HQC_PRIV, plain, sizeof(plain)) != TRUE)
			return(host_fail("hqc export"));
		if(memcmp(plain, seed, MP_CRYPTO_HQC_SEED) != 0)
			return(host_fail("hqc export bytes"));
		if(_hqc_keypair_locked(seed, sizeof(seed), refsk, refpk) != TRUE)
			return(host_fail("hqc ref key"));
		if(memcmp(refpk, pub, sizeof(pub)) != 0 || memcmp(refsk, plain, sizeof(plain)) != 0)
			return(host_fail("hqc masked kat"));
		_hqc_lock_calls = _hqc_unlock_calls = 0;
		if(mp_crypto_hqc_priv_import(imported, sizeof(imported), plain, sizeof(plain)) != TRUE)
			return(host_fail("hqc import"));
		if(_hqc_lock_calls != 1 || _hqc_unlock_calls != 1)
			return(host_fail("hqc import lock"));
		if(mp_crypto_hqc_encaps(pub, MP_CRYPTO_HQC_PUB, coins, sizeof(coins), ss, MP_CRYPTO_HQC_SS, ct, MP_CRYPTO_HQC_CT) != MP_CRYPTO_HQC_CT)
			return(host_fail("hqc encaps"));
#if MP_CRYPTO_SCA_ENCAPS
		{
			uint8_t cts[MP_CRYPTO_HQC_CT];
			uint8_t sss[MP_CRYPTO_HQC_SS];

			if(_hqc_encaps_locked(pub, coins, sizeof(coins), sss, cts) != MP_CRYPTO_HQC_CT)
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
