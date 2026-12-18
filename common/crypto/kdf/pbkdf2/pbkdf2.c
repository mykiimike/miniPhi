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

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_KDF_PBKDF2

#include <crypto/ct.h>
#include <crypto/hmac.h>
#include <crypto/hash.h>

/**
@defgroup mpCommonPbkdf2 PBKDF2

@ingroup mpCommon

@brief PBKDF2 (RFC 8018) over HMAC

DK = T_1 || T_2 || ... with T_i the XOR of U_1 .. U_c,
U_1 = HMAC(password, salt || INT(i)) and U_j = HMAC(password, U_{j-1}).
INT(i) is four octets, most significant first. The last block is
truncated to dkLen. The password is the HMAC key. Salt and the block
index are public. Hash names are SHA1, SHA256, SHA384 and SHA512.
mp_crypto_kdf() stays HKDF-only: that signature has no iteration count.

iterations is at least 1. dkLen 0 writes nothing. dkLen is at most
255 digests. iterations times the block count must not exceed
MP_CRYPTO_PBKDF2_WORK_MAX. The block count is counted by subtracting
hLen, so the public length is not divided.

With MP_CRYPTO_SCA the password is the masked HMAC key. U and T stay
in shares. mp_crypto_pbkdf2() unmasks the derived key for the caller.
mp_crypto_pbkdf2_shares() can keep T in shares and can take a salt
already in shares. HMAC already refuses a hash other than SHA-1,
SHA-256, SHA-384 or SHA-512 under MP_CRYPTO_SCA; this call refuses
those hashes too, with no plain fallback. No entropy returns 0 and
writes nothing.

@{
*/

/** SHA1, SHA256, SHA384 or SHA512. Other HASH names are refused. */
static int _pbkdf2_hash_ok(const mp_crypto_hash_algo_t *algo) {
	const char *n;

	if(!algo || !algo->name)
		return(0);
	n = algo->name;
	if(n[0] != 'S' || n[1] != 'H' || n[2] != 'A')
		return(0);
	if(n[3] == '1' && n[4] == 0)
		return(1);
	if(n[3] == '2' && n[4] == '5' && n[5] == '6' && n[6] == 0)
		return(1);
	if(n[3] == '3' && n[4] == '8' && n[5] == '4' && n[6] == 0)
		return(1);
	if(n[3] == '5' && n[4] == '1' && n[5] == '2' && n[6] == 0)
		return(1);
	return(0);
}

/** Number of hLen blocks. Public lengths; no division. */
static unsigned int _pbkdf2_blocks(unsigned int dkLen, unsigned int hLen) {
	unsigned int n, left;

	n = 0;
	left = dkLen;
	while(left) {
		n++;
		if(left <= hLen)
			break;
		left -= hLen;
	}
	return(n);
}

/** iterations * blocks <= WORK_MAX. Both factors are public. */
static int _pbkdf2_work_ok(unsigned int iterations, unsigned int blocks) {
	unsigned int i, work;

	if(!iterations || !blocks)
		return(0);
	if(iterations > MP_CRYPTO_PBKDF2_WORK_MAX)
		return(0);
	work = 0;
	for(i = 0; i < blocks; i++) {
		if(work > MP_CRYPTO_PBKDF2_WORK_MAX - iterations)
			return(0);
		work += iterations;
	}
	return(1);
}

static void _pbkdf2_int(uint8_t ctr[4], unsigned int i) {
	ctr[0] = (uint8_t)(i >> 24);
	ctr[1] = (uint8_t)(i >> 16);
	ctr[2] = (uint8_t)(i >> 8);
	ctr[3] = (uint8_t)i;
}

#ifdef MP_CRYPTO_SCA

static void _pbkdf2_unmask(uint8_t *out, const uint8_t *a, const uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		out[i] = (uint8_t)(mp_ct_barrier(a[i]) ^ mp_ct_barrier(b[i]));
}

static unsigned int _pbkdf2_sca(const char *hash, const void *password, unsigned int passwordlen, const uint8_t *salt0, const uint8_t *salt1, unsigned int saltlen, unsigned int iterations, uint8_t *out0, uint8_t *out1, unsigned int dkLen, unsigned int max_digests) {
	const mp_crypto_hash_algo_t *algo;
	mp_crypto_hmac_t ctx;
	uint8_t u0[MP_CRYPTO_HASH_SIZE_MAX], u1[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t t0[MP_CRYPTO_HASH_SIZE_MAX], t1[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t ctr[4];
	unsigned int hLen, blocks, i, j, off, take, n;

	algo = mp_crypto_hash_find(hash);
	if(!_pbkdf2_hash_ok(algo) || !iterations || !dkLen || !out0)
		return(0);
	if((passwordlen && !password) || (saltlen && !salt0))
		return(0);
	hLen = algo->size;
	if(!max_digests)
		return(0);
	if(max_digests <= 255u && dkLen > max_digests * hLen)
		return(0);
	blocks = _pbkdf2_blocks(dkLen, hLen);
	if(!_pbkdf2_work_ok(iterations, blocks))
		return(0);

	off = 0;
	for(i = 1; off < dkLen; i++) {
		_pbkdf2_int(ctr, i);
		if(mp_crypto_hmac_init(&ctx, hash, password, passwordlen) != TRUE)
			goto fail;
		if(saltlen)
			mp_crypto_hmac_update_shares(&ctx, salt0, salt1, saltlen);
		mp_crypto_hmac_update(&ctx, ctr, 4);
		if(mp_crypto_hmac_final_shares(&ctx, u0, u1) != hLen)
			goto fail;
		memcpy(t0, u0, hLen);
		memcpy(t1, u1, hLen);
		for(j = 1; j < iterations; j++) {
			if(mp_crypto_hmac_init(&ctx, hash, password, passwordlen) != TRUE)
				goto fail;
			mp_crypto_hmac_update_shares(&ctx, u0, u1, hLen);
			if(mp_crypto_hmac_final_shares(&ctx, u0, u1) != hLen)
				goto fail;
			for(n = 0; n < hLen; n++) {
				t0[n] = (uint8_t)(t0[n] ^ u0[n]);
				t1[n] = (uint8_t)(t1[n] ^ u1[n]);
			}
		}
		take = hLen;
		if(off + take > dkLen)
			take = dkLen - off;
		if(out1) {
			memcpy(out0 + off, t0, take);
			memcpy(out1 + off, t1, take);
		}
		else
			_pbkdf2_unmask(out0 + off, t0, t1, take);
		off += take;
	}
	mp_crypto_wipe(u0, sizeof(u0));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(ctr, sizeof(ctr));
	return(dkLen);
fail:
	mp_crypto_hmac_free(&ctx);
	mp_crypto_wipe(u0, sizeof(u0));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(ctr, sizeof(ctr));
	if(off) {
		mp_crypto_wipe(out0, off);
		if(out1)
			mp_crypto_wipe(out1, off);
	}
	return(0);
}

unsigned int mp_crypto_pbkdf2(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen) {
	return(_pbkdf2_sca(hash, password, passwordlen, salt, NULL, saltlen, iterations, out, NULL, dkLen, 255u));
}

unsigned int mp_crypto_pbkdf2_wide(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen) {
	return(_pbkdf2_sca(hash, password, passwordlen, salt, NULL, saltlen, iterations, out, NULL, dkLen, 0xFFFFFFFFu));
}

unsigned int mp_crypto_pbkdf2_shares(const char *hash, const void *password, unsigned int passwordlen, const uint8_t *salt0, const uint8_t *salt1, unsigned int saltlen, unsigned int iterations, uint8_t *out0, uint8_t *out1, unsigned int dkLen) {
	return(_pbkdf2_sca(hash, password, passwordlen, salt0, salt1, saltlen, iterations, out0, out1, dkLen, 255u));
}

unsigned int mp_crypto_pbkdf2_wide_shares(const char *hash, const void *password, unsigned int passwordlen, const uint8_t *salt0, const uint8_t *salt1, unsigned int saltlen, unsigned int iterations, uint8_t *out0, uint8_t *out1, unsigned int dkLen) {
	return(_pbkdf2_sca(hash, password, passwordlen, salt0, salt1, saltlen, iterations, out0, out1, dkLen, 0xFFFFFFFFu));
}

#else

static unsigned int _pbkdf2_plain(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen, unsigned int max_digests) {
	const mp_crypto_hash_algo_t *algo;
	mp_crypto_hmac_t ctx;
	uint8_t u[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t t[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t ctr[4];
	unsigned int hLen, blocks, i, j, off, take, n;

	algo = mp_crypto_hash_find(hash);
	if(!_pbkdf2_hash_ok(algo) || !iterations || !dkLen || !out)
		return(0);
	if((passwordlen && !password) || (saltlen && !salt))
		return(0);
	hLen = algo->size;
	if(!max_digests)
		return(0);
	if(max_digests <= 255u && dkLen > max_digests * hLen)
		return(0);
	blocks = _pbkdf2_blocks(dkLen, hLen);
	if(!_pbkdf2_work_ok(iterations, blocks))
		return(0);

	off = 0;
	for(i = 1; off < dkLen; i++) {
		_pbkdf2_int(ctr, i);
		if(mp_crypto_hmac_init(&ctx, hash, password, passwordlen) != TRUE)
			goto fail;
		if(saltlen)
			mp_crypto_hmac_update(&ctx, salt, saltlen);
		mp_crypto_hmac_update(&ctx, ctr, 4);
		if(mp_crypto_hmac_final(&ctx, u) != hLen)
			goto fail;
		memcpy(t, u, hLen);
		for(j = 1; j < iterations; j++) {
			if(mp_crypto_hmac_init(&ctx, hash, password, passwordlen) != TRUE)
				goto fail;
			mp_crypto_hmac_update(&ctx, u, hLen);
			if(mp_crypto_hmac_final(&ctx, u) != hLen)
				goto fail;
			for(n = 0; n < hLen; n++)
				t[n] = (uint8_t)(t[n] ^ u[n]);
		}
		take = hLen;
		if(off + take > dkLen)
			take = dkLen - off;
		memcpy(out + off, t, take);
		off += take;
	}
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(ctr, sizeof(ctr));
	return(dkLen);
fail:
	mp_crypto_hmac_free(&ctx);
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(ctr, sizeof(ctr));
	if(off)
		mp_crypto_wipe(out, off);
	return(0);
}

unsigned int mp_crypto_pbkdf2(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen) {
	return(_pbkdf2_plain(hash, password, passwordlen, salt, saltlen, iterations, out, dkLen, 255u));
}

unsigned int mp_crypto_pbkdf2_wide(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen) {
	return(_pbkdf2_plain(hash, password, passwordlen, salt, saltlen, iterations, out, dkLen, 0xFFFFFFFFu));
}

#endif

/**@}*/

#endif
