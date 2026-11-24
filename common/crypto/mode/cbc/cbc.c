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

#ifdef SUPPORT_COMMON_CRYPTO_MODE_CBC

#include <crypto/ct.h>
#include <string.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mask.h>

static mp_crypto_aes_t *_cbc_aes(mp_crypto_cipher_t *c) {
	const char *n;

	if(!c || !c->algo || !c->algo->name)
		return(NULL);
	n = c->algo->name;
	if(n[0] != 'A' || n[1] != 'E' || n[2] != 'S' || n[3] != 0)
		return(NULL);
	return(&c->ctx.aes);
}
#endif

/**
@defgroup mpCommonModeCbc CBC

@ingroup mpCommon

@brief Cipher block chaining, raw block mode

The chain value starts at the IV. Each plaintext block is XORed with the
chain before encryption, and each ciphertext block becomes the next chain.
Decryption is the inverse: the block is decrypted, then XORed with the
previous ciphertext block.

This is a raw block mode: it carries no padding. The caller must feed
block-aligned data; a partial block is never emitted and is wiped by
mp_crypto_cbc_free(). PKCS#7 or any other padding is the caller
job, on top of this mode.

Constant time with respect to the key: the cipher does that, and the mode
only XORs and copies.

@{
*/

static mp_ret_t _mp_crypto_cbc_init(mp_crypto_cbc_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen, mp_bool_t encrypt) {
	if(!m || !cipher || !iv)
		return(FALSE);
	if(ivlen != MP_CRYPTO_MODE_BLOCK_MAX)
		return(FALSE);
	if(!cipher->algo)
		return(FALSE);
	mp_crypto_wipe(m, sizeof(*m));
	m->cipher = cipher;
	m->encrypt = encrypt;
	memcpy(m->iv, iv, MP_CRYPTO_MODE_BLOCK_MAX); /* chain = IV */
	return(TRUE);
}

static unsigned int _mp_crypto_cbc_enc(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	const uint8_t *p = (const uint8_t *)in;
	uint8_t *o = out;
	unsigned int written = 0;
	uint8_t tmp[MP_CRYPTO_MODE_BLOCK_MAX];

	while(m->leftover && inlen) {
		m->buf[m->leftover++] = *p++;
		inlen--;
		if(m->leftover == MP_CRYPTO_MODE_BLOCK_MAX) {
			for(unsigned int i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++)
				tmp[i] = m->buf[i] ^ m->iv[i];
#ifdef MP_CRYPTO_SCA
			if(mp_crypto_cipher_update_block(m->cipher, tmp, MP_CRYPTO_MODE_BLOCK_MAX, m->iv) != MP_CRYPTO_MODE_BLOCK_MAX) {
				mp_crypto_wipe(tmp, sizeof(tmp));
				return(0);
			}
#else
			mp_crypto_cipher_update_block(m->cipher, tmp, MP_CRYPTO_MODE_BLOCK_MAX, m->iv);
#endif
			memcpy(o, m->iv, MP_CRYPTO_MODE_BLOCK_MAX);
			o += MP_CRYPTO_MODE_BLOCK_MAX;
			written += MP_CRYPTO_MODE_BLOCK_MAX;
			m->leftover = 0;
		}
	}
	while(inlen >= MP_CRYPTO_MODE_BLOCK_MAX) {
		for(unsigned int i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++)
			tmp[i] = p[i] ^ m->iv[i];
#ifdef MP_CRYPTO_SCA
		if(mp_crypto_cipher_update_block(m->cipher, tmp, MP_CRYPTO_MODE_BLOCK_MAX, m->iv) != MP_CRYPTO_MODE_BLOCK_MAX) {
			mp_crypto_wipe(tmp, sizeof(tmp));
			return(0);
		}
#else
		mp_crypto_cipher_update_block(m->cipher, tmp, MP_CRYPTO_MODE_BLOCK_MAX, m->iv);
#endif
		memcpy(o, m->iv, MP_CRYPTO_MODE_BLOCK_MAX);
		p += MP_CRYPTO_MODE_BLOCK_MAX;
		o += MP_CRYPTO_MODE_BLOCK_MAX;
		inlen -= MP_CRYPTO_MODE_BLOCK_MAX;
		written += MP_CRYPTO_MODE_BLOCK_MAX;
	}
	while(inlen--)
		m->buf[m->leftover++] = *p++;

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(written);
}

static unsigned int _mp_crypto_cbc_dec(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	const uint8_t *p = (const uint8_t *)in;
	uint8_t *o = out;
	unsigned int written = 0;
	uint8_t tmp[MP_CRYPTO_MODE_BLOCK_MAX];
	uint8_t chain[MP_CRYPTO_MODE_BLOCK_MAX];

	while(m->leftover && inlen) {
		m->buf[m->leftover++] = *p++;
		inlen--;
		if(m->leftover == MP_CRYPTO_MODE_BLOCK_MAX) {
			memcpy(chain, m->iv, MP_CRYPTO_MODE_BLOCK_MAX);
#ifdef MP_CRYPTO_SCA
			{
				mp_crypto_mask_rng_t rng;
				mp_crypto_aes_t *aes = _cbc_aes(m->cipher);
				uint8_t o0[MP_CRYPTO_MODE_BLOCK_MAX], o1[MP_CRYPTO_MODE_BLOCK_MAX];
				unsigned int i;

				if(mp_crypto_mask_start(&rng) != TRUE) {
					mp_crypto_wipe(tmp, sizeof(tmp));
					mp_crypto_wipe(chain, sizeof(chain));
					return(0);
				}
				if(!aes || mp_crypto_aes_block_inv_shares(aes, &rng, m->buf, NULL, o0, o1) != MP_CRYPTO_MODE_BLOCK_MAX) {
					mp_crypto_mask_stop(&rng);
					mp_crypto_wipe(o0, sizeof(o0));
					mp_crypto_wipe(o1, sizeof(o1));
					mp_crypto_wipe(tmp, sizeof(tmp));
					mp_crypto_wipe(chain, sizeof(chain));
					return(0);
				}
				for(i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++) {
					uint8_t s0 = (uint8_t)(o0[i] ^ chain[i]);

					MP_CRYPTO_MASK_PROBE(s0);
					o[i] = (uint8_t)(s0 ^ o1[i]);
				}
				mp_crypto_mask_stop(&rng);
				mp_crypto_wipe(o0, sizeof(o0));
				mp_crypto_wipe(o1, sizeof(o1));
			}
#else
			mp_crypto_cipher_update_block_inv(m->cipher, m->buf, MP_CRYPTO_MODE_BLOCK_MAX, tmp);
			for(unsigned int i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++)
				o[i] = tmp[i] ^ chain[i];
#endif
			memcpy(m->iv, m->buf, MP_CRYPTO_MODE_BLOCK_MAX);
			o += MP_CRYPTO_MODE_BLOCK_MAX;
			written += MP_CRYPTO_MODE_BLOCK_MAX;
			m->leftover = 0;
		}
	}
	while(inlen >= MP_CRYPTO_MODE_BLOCK_MAX) {
		memcpy(chain, m->iv, MP_CRYPTO_MODE_BLOCK_MAX);
#ifdef MP_CRYPTO_SCA
		{
			mp_crypto_mask_rng_t rng;
			mp_crypto_aes_t *aes = _cbc_aes(m->cipher);
			uint8_t o0[MP_CRYPTO_MODE_BLOCK_MAX], o1[MP_CRYPTO_MODE_BLOCK_MAX];
			unsigned int i;

			if(mp_crypto_mask_start(&rng) != TRUE) {
				mp_crypto_wipe(tmp, sizeof(tmp));
				mp_crypto_wipe(chain, sizeof(chain));
				return(0);
			}
			if(!aes || mp_crypto_aes_block_inv_shares(aes, &rng, p, NULL, o0, o1) != MP_CRYPTO_MODE_BLOCK_MAX) {
				mp_crypto_mask_stop(&rng);
				mp_crypto_wipe(o0, sizeof(o0));
				mp_crypto_wipe(o1, sizeof(o1));
				mp_crypto_wipe(tmp, sizeof(tmp));
				mp_crypto_wipe(chain, sizeof(chain));
				return(0);
			}
			for(i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++) {
				uint8_t s0 = (uint8_t)(o0[i] ^ chain[i]);

				MP_CRYPTO_MASK_PROBE(s0);
				o[i] = (uint8_t)(s0 ^ o1[i]);
			}
			mp_crypto_mask_stop(&rng);
			mp_crypto_wipe(o0, sizeof(o0));
			mp_crypto_wipe(o1, sizeof(o1));
		}
#else
		mp_crypto_cipher_update_block_inv(m->cipher, p, MP_CRYPTO_MODE_BLOCK_MAX, tmp);
		for(unsigned int i = 0; i < MP_CRYPTO_MODE_BLOCK_MAX; i++)
			o[i] = tmp[i] ^ chain[i];
#endif
		memcpy(m->iv, p, MP_CRYPTO_MODE_BLOCK_MAX);
		p += MP_CRYPTO_MODE_BLOCK_MAX;
		o += MP_CRYPTO_MODE_BLOCK_MAX;
		inlen -= MP_CRYPTO_MODE_BLOCK_MAX;
		written += MP_CRYPTO_MODE_BLOCK_MAX;
	}
	while(inlen--)
		m->buf[m->leftover++] = *p++;

	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(chain, sizeof(chain));
	return(written);
}

static int _mp_crypto_cbc_ready(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, mp_bool_t encrypt) {
	if(!m || m->encrypt != encrypt || !m->cipher || !m->cipher->algo || (!in && inlen))
		return(0);
	return(1);
}

mp_ret_t mp_crypto_cbc_encrypt_init(mp_crypto_cbc_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen) {
	return(_mp_crypto_cbc_init(m, cipher, iv, ivlen, TRUE));
}

mp_ret_t mp_crypto_cbc_decrypt_init(mp_crypto_cbc_t *m, mp_crypto_cipher_t *cipher, const void *iv, unsigned int ivlen) {
	return(_mp_crypto_cbc_init(m, cipher, iv, ivlen, FALSE));
}

unsigned int mp_crypto_cbc_encrypt(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	if(!_mp_crypto_cbc_ready(m, in, inlen, TRUE))
		return(0);
	return(_mp_crypto_cbc_enc(m, in, inlen, out));
}

unsigned int mp_crypto_cbc_decrypt(mp_crypto_cbc_t *m, const void *in, unsigned int inlen, uint8_t *out) {
	if(!_mp_crypto_cbc_ready(m, in, inlen, FALSE))
		return(0);
	return(_mp_crypto_cbc_dec(m, in, inlen, out));
}

void mp_crypto_cbc_free(mp_crypto_cbc_t *m) {
	if(!m)
		return;
	mp_crypto_wipe(m, sizeof(*m));
}

/**@}*/

#endif
