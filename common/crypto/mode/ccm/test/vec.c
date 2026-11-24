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
 * One-shot AEAD. result 4 is a nonce or tag the API refuses.
 * A failed tag zeros the output. The plaintext is not written there first. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#ifndef MP_CRYPTO_AES_BITS
#define MP_CRYPTO_AES_BITS 128
#endif
#define SUPPORT_COMMON_CRYPTO_MODE_CCM
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/ct.h>
#include <crypto/ccm.h>
#include <hostcrypto.h>
#include "vectors_wycheproof.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../cipher/aes/aes.c"
#include "../../../cipher/index.c"
#include "../../../ct/ct.c"
#include "../ccm.c"

static int zeroed(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i])
			return(0);
	return(1);
}

int main(void) {
	unsigned int i;
	unsigned int lens[7] = { 0, 1, 15, 16, 17, 33, 1009 };
	uint8_t ct[1100];
	uint8_t pt[1100];
	uint8_t tag[16];
	uint8_t key[32];
	uint8_t nonce[13];
	uint8_t msg[1100];
	mp_crypto_cipher_t cipher;
	int flipped = 0;

	for(i = 0; i < CCM_COUNT; i++) {
		unsigned int klen = ccm_vec[i].n[0];
		unsigned int nlen = ccm_vec[i].n[1];
		unsigned int aadlen = ccm_vec[i].n[2];
		unsigned int n = ccm_vec[i].n[3];
		unsigned int taglen = ccm_vec[i].n[5];
		int accepted = 0;
		const uint8_t *aad = aadlen ? ccm_at(i, 2) : NULL;
		const uint8_t *plain = n ? ccm_at(i, 3) : NULL;

		if(klen != MP_CRYPTO_AES_KEY)
			continue;
		if(mp_crypto_cipher_init(&cipher, "AES", ccm_at(i, 0), klen) != TRUE)
			return(host_fail("ccm init"));
		if(ccm_vec[i].result == 1) {
			if(mp_crypto_ccm_seal(&cipher, ccm_at(i, 1), nlen, aad, aadlen, plain, n, ct, tag, taglen) == TRUE && (n == 0 || memcmp(ct, ccm_at(i, 4), n) == 0) && taglen && memcmp(tag, ccm_at(i, 5), taglen) == 0) {
				mp_crypto_cipher_free(&cipher);
				if(mp_crypto_cipher_init(&cipher, "AES", ccm_at(i, 0), klen) != TRUE)
					return(host_fail("ccm init"));
				memset(pt, 0xa5, n ? n : 1);
				if(mp_crypto_ccm_open(&cipher, ccm_at(i, 1), nlen, aad, aadlen, n ? ct : NULL, n, tag, taglen, pt) == TRUE && (n == 0 || memcmp(pt, plain, n) == 0))
					accepted = 1;
			}
		}
		else {
			memset(pt, 0xa5, sizeof(pt));
			if(mp_crypto_ccm_open(&cipher, ccm_at(i, 1), nlen, aad, aadlen, n ? ccm_at(i, 4) : NULL, n, ccm_at(i, 5), taglen, pt) == TRUE)
				accepted = 1;
			else if(ccm_vec[i].result == 2 && n && !zeroed(pt, n)) {
				fprintf(stderr, "ccm kept plaintext %u\n", ccm_vec[i].id);
				return(1);
			}
		}
		mp_crypto_cipher_free(&cipher);
		if(host_expect("ccm", ccm_vec[i].result, accepted)) {
			fprintf(stderr, "id %u\n", ccm_vec[i].id);
			return(1);
		}
		if(accepted && !flipped && n) {
			uint8_t bad[16];

			memcpy(bad, tag, taglen);
			bad[0] ^= 1;
			memset(pt, 0xa5, n);
			if(mp_crypto_cipher_init(&cipher, "AES", ccm_at(i, 0), klen) != TRUE)
				return(host_fail("ccm"));
			if(mp_crypto_ccm_open(&cipher, ccm_at(i, 1), nlen, aad, aadlen, ct, n, bad, taglen, pt) != FALSE || !zeroed(pt, n))
				return(host_fail("ccm tag"));
			mp_crypto_cipher_free(&cipher);
			flipped = 1;
		}
	}
	if(!flipped)
		return(host_fail("ccm no vector"));
	host_fill(key, sizeof(key));
	host_fill(nonce, sizeof(nonce));
	host_fill(msg, sizeof(msg));
	for(i = 0; i < 7; i++) {
		unsigned int n = lens[i];

		if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
			return(host_fail("ccm len"));
		if(mp_crypto_ccm_seal(&cipher, nonce, 12, "aad", 3, msg, n, ct, tag, 8) != TRUE)
			return(host_fail("ccm len"));
		mp_crypto_cipher_free(&cipher);
		memset(pt, 0xa5, n ? n : 1);
		if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
			return(host_fail("ccm len"));
		if(mp_crypto_ccm_open(&cipher, nonce, 12, "aad", 3, n ? ct : NULL, n, tag, 8, pt) != TRUE || (n && memcmp(pt, msg, n) != 0))
			return(host_fail("ccm len"));
		mp_crypto_cipher_free(&cipher);
		if(n) {
			ct[0] ^= 1;
			memset(pt, 0xa5, n);
			if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
				return(host_fail("ccm len"));
			if(mp_crypto_ccm_open(&cipher, nonce, 12, "aad", 3, ct, n, tag, 8, pt) != FALSE || !zeroed(pt, n))
				return(host_fail("ccm ct"));
			mp_crypto_cipher_free(&cipher);
		}
	}
	{
		uint8_t tiny = 0xa5;
		uint8_t n13[13];
		uint8_t n11[11];

		host_fill(n13, sizeof(n13));
		host_fill(n11, sizeof(n11));
		if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
			return(host_fail("ccm limit"));
		/* two-octet AAD form stops at 0xFF00; do not read that many bytes */
		if(mp_crypto_ccm_seal(&cipher, n13, 13, &tiny, MP_CRYPTO_CCM_AAD_MAX, &tiny, 1, &tiny, tag, 8) != FALSE)
			return(host_fail("ccm aad limit"));
		/* L = 2 holds at most 2^16-1 */
		if(mp_crypto_ccm_seal(&cipher, n13, 13, NULL, 0, &tiny, 65536, &tiny, tag, 8) != FALSE)
			return(host_fail("ccm L2"));
		if(mp_crypto_ccm_open(&cipher, n13, 13, NULL, 0, &tiny, 65536, tag, 8, &tiny) != FALSE)
			return(host_fail("ccm L2 open"));
		/* L = 4 holds at most 2^32-1 */
		if(mp_crypto_ccm_seal(&cipher, n11, 11, NULL, 0, &tiny, (uint64_t)1 << 32, &tiny, tag, 8) != FALSE)
			return(host_fail("ccm L4"));
		host_invalid_n += 4;
		mp_crypto_cipher_free(&cipher);
	}
	{
		unsigned int ns[4] = { 1, 16, 17, 31 };
		uint8_t local_ct[31], local_pt[31], local_msg[31], saved[31];
		uint8_t local_tag[8], local_nonce[12];

		/* Mismatch zeros pt and does not modify ct. In-place open still round-trips. */
		host_fill(local_msg, sizeof(local_msg));
		host_fill(local_nonce, sizeof(local_nonce));
		for(i = 0; i < 4; i++) {
			unsigned int n = ns[i];

			if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
				return(host_fail("ccm scratch"));
			if(mp_crypto_ccm_seal(&cipher, local_nonce, 12, "aad", 3, local_msg, n, local_ct, local_tag, 8) != TRUE)
				return(host_fail("ccm scratch"));
			mp_crypto_cipher_free(&cipher);
			memcpy(saved, local_ct, n);
			memset(local_pt, 0xa5, n);
			local_tag[0] ^= 1;
			if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
				return(host_fail("ccm scratch"));
			if(mp_crypto_ccm_open(&cipher, local_nonce, 12, "aad", 3, local_ct, n, local_tag, 8, local_pt) != FALSE || !zeroed(local_pt, n) || memcmp(local_ct, saved, n) != 0)
				return(host_fail("ccm scratch"));
			mp_crypto_cipher_free(&cipher);
			local_tag[0] ^= 1;
			memcpy(local_ct, saved, n);
			if(mp_crypto_cipher_init(&cipher, "AES", key, MP_CRYPTO_AES_KEY) != TRUE)
				return(host_fail("ccm inplace"));
			if(mp_crypto_ccm_open(&cipher, local_nonce, 12, "aad", 3, local_ct, n, local_tag, 8, local_ct) != TRUE || memcmp(local_ct, local_msg, n) != 0)
				return(host_fail("ccm inplace"));
			mp_crypto_cipher_free(&cipher);
		}
	}
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_cipher_t cipher;
		uint8_t k[32], n[13], kept[16], tagk[8], oneb = 0;

		host_fill(k, MP_CRYPTO_AES_KEY);
		host_fill(n, sizeof(n));
		memset(kept, 0x5a, sizeof(kept));
		memset(tagk, 0x5a, sizeof(tagk));
		test_mask_entropy_fail = 0;
		if(mp_crypto_cipher_init(&cipher, "AES", k, MP_CRYPTO_AES_KEY) != TRUE)
			return(host_fail("ccm entropy init"));
		test_mask_entropy_fail = 1;
		if(mp_crypto_ccm_seal(&cipher, n, 13, NULL, 0, &oneb, 1, kept, tagk, 8) != FALSE || kept[0] != 0x5a || tagk[0] != 0x5a)
			return(host_fail("ccm entropy seal"));
		test_mask_entropy_fail = 0;
		mp_crypto_cipher_free(&cipher);
	}
#endif
	host_report("ccm");
	return(0);
}
