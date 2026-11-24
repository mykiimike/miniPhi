/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_MODE_CTR

#include <crypto/ct.h>
#include <string.h>

/**
@defgroup mpCommonModeCtr CTR

@ingroup mpCommon

@brief Counter mode, a stream over a block cipher

The IV is the initial 128-bit counter. Each keystream block is the
encryption of the counter, then the counter is incremented as a big-endian
128-bit integer. The keystream is XORed with the data, so encryption and
decryption are the same operation.

Constant time with respect to the key: the cipher does that, and the mode
only XORs, copies and increments.

@{
*/

static void _mp_crypto_ctr_inc(uint8_t *c) {
	for(int i = MP_CRYPTO_MODE_BLOCK_MAX - 1; i >= 0; i--) {
		if(++c[i])
			break;
	}
}

mp_ret_t mp_crypto_ctr_init(mp_crypto_ctr_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen) {
	if(!m || !cipher || !iv)
		return(FALSE);
	if(ivlen != MP_CRYPTO_MODE_BLOCK_MAX)
		return(FALSE);
	if(!cipher->algo)
		return(FALSE);
	mp_crypto_wipe(m, sizeof(*m));
	m->cipher = cipher;
	memcpy(m->iv, iv, MP_CRYPTO_MODE_BLOCK_MAX); /* counter */
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_cipher_update_block(m->cipher, m->iv, MP_CRYPTO_MODE_BLOCK_MAX, m->ks) != MP_CRYPTO_MODE_BLOCK_MAX) {
		mp_crypto_wipe(m, sizeof(*m));
		return(FALSE);
	}
#else
	mp_crypto_cipher_update_block(m->cipher, m->iv, MP_CRYPTO_MODE_BLOCK_MAX, m->ks); /* first keystream */
#endif
	_mp_crypto_ctr_inc(m->iv);
	m->leftover = MP_CRYPTO_MODE_BLOCK_MAX; /* keystream bytes left in ks */
	return(TRUE);
}

static unsigned int _mp_crypto_ctr_update(mp_crypto_ctr_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	if(!m || !m->cipher || !m->cipher->algo || (!in && inlen))
		return(0);
	const uint8_t *p = (const uint8_t *)in;
	uint8_t *o = out;
	unsigned int written = 0;
	unsigned int k = MP_CRYPTO_MODE_BLOCK_MAX - m->leftover; /* index of next keystream byte */

	while(inlen--) {
		if(m->leftover == 0) {
#ifdef MP_CRYPTO_SCA
			if(mp_crypto_cipher_update_block(m->cipher, m->iv, MP_CRYPTO_MODE_BLOCK_MAX, m->ks) != MP_CRYPTO_MODE_BLOCK_MAX)
				return(0);
#else
			mp_crypto_cipher_update_block(m->cipher, m->iv, MP_CRYPTO_MODE_BLOCK_MAX, m->ks);
#endif
			_mp_crypto_ctr_inc(m->iv);
			m->leftover = MP_CRYPTO_MODE_BLOCK_MAX;
			k = 0;
		}
		*o++ = *p++ ^ m->ks[k++];
		m->leftover--;
		written++;
	}
	return(written);
}

unsigned int mp_crypto_ctr_encrypt(mp_crypto_ctr_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	return(_mp_crypto_ctr_update(m, in, inlen, out));
}

unsigned int mp_crypto_ctr_decrypt(mp_crypto_ctr_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	return(_mp_crypto_ctr_update(m, in, inlen, out));
}

void mp_crypto_ctr_free(mp_crypto_ctr_t *m) {
	if(!m)
		return;
	mp_crypto_wipe(m, sizeof(*m));
}

/**@}*/

#endif
