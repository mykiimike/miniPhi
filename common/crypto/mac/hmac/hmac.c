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

#ifdef SUPPORT_COMMON_CRYPTO_MAC_HMAC

#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonHmac HMAC

@ingroup mpCommon

@brief HMAC (RFC 2104) over any hash of the build

H((K ^ opad) || H((K ^ ipad) || message)), K the key padded to one block,
or its digest when it is longer than a block. The inner hash runs while
the message comes; the outer one only at the end, from the padded key
kept in the context. mp_crypto_hmac_init_fuse() takes an eFuse slot instead of
those bytes, and only SHA-256. That path has no software fallback.
With MP_CRYPTO_SCA the key schedule is two Boolean shares and every
compression after it is a masked SHA-1, SHA-256, SHA-384 or SHA-512.
The message of HMAC is public. The tag is unmasked at the end. No
entropy fails the call, and it does not fall back to the plain hash.
An accelerator is used only together with MP_ARCH_HMAC_SCA. The fuse
path is unchanged: the key stays in the fuse.

@{
*/

#ifdef MP_CRYPTO_SCA

static unsigned int _hmac_kind(const mp_crypto_hash_algo_t *algo) {
	const char *n;

	if(!algo || !algo->name)
		return(0);
	n = algo->name;
	if(n[0] != 'S' || n[1] != 'H' || n[2] != 'A')
		return(0);
	if(n[3] == '1' && n[4] == 0)
		return(1);
	if(n[3] == '2' && n[4] == '5' && n[5] == '6' && n[6] == 0)
		return(2);
	if(n[3] == '3' && n[4] == '8' && n[5] == '4' && n[6] == 0)
		return(3);
	if(n[3] == '5' && n[4] == '1' && n[5] == '2' && n[6] == 0)
		return(4);
	return(0);
}

static void _refresh_bytes(mp_crypto_mask_rng_t *rng, uint8_t *p0, uint8_t *p1, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t s[2];

		s[0] = p0[i];
		s[1] = p1[i];
		mp_crypto_mask_refresh(rng, s);
		p0[i] = (uint8_t)s[0];
		p1[i] = (uint8_t)s[1];
	}
}

/* the stored key schedule is refreshed at each use, so a later compression does not reuse the masks */
static void _refresh_state(mp_crypto_hmac_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int i, pos;

	if(ctx->kind == 1) {
		pos = ctx->in.sha1.pos;
		for(i = 0; i < 5; i++) {
			uint32_t s[2];

			s[0] = ctx->in.sha1.h[0][i];
			s[1] = ctx->in.sha1.h[1][i];
			mp_crypto_mask_refresh(rng, s);
			ctx->in.sha1.h[0][i] = s[0];
			ctx->in.sha1.h[1][i] = s[1];
		}
		_refresh_bytes(rng, ctx->in.sha1.buf[0], ctx->in.sha1.buf[1], pos);
	}
	else if(ctx->kind == 2) {
		pos = ctx->in.sha256.pos;
		for(i = 0; i < 8; i++) {
			uint32_t s[2];

			s[0] = ctx->in.sha256.h[0][i];
			s[1] = ctx->in.sha256.h[1][i];
			mp_crypto_mask_refresh(rng, s);
			ctx->in.sha256.h[0][i] = s[0];
			ctx->in.sha256.h[1][i] = s[1];
		}
		_refresh_bytes(rng, ctx->in.sha256.buf[0], ctx->in.sha256.buf[1], pos);
	}
	else if(ctx->kind == 3 || ctx->kind == 4) {
		pos = ctx->in.sha512.pos;
		for(i = 0; i < 8; i++) {
			uint64_t s[2];

			s[0] = ctx->in.sha512.h[0][i];
			s[1] = ctx->in.sha512.h[1][i];
			mp_crypto_mask_refresh64(rng, s);
			ctx->in.sha512.h[0][i] = s[0];
			ctx->in.sha512.h[1][i] = s[1];
		}
		_refresh_bytes(rng, ctx->in.sha512.buf[0], ctx->in.sha512.buf[1], pos);
	}
}

static void _m_init(mp_crypto_hmac_t *ctx) {
	if(ctx->kind == 1)
		mp_crypto_mask_sha1_init(&ctx->in.sha1);
	else if(ctx->kind == 2)
		mp_crypto_mask_sha256_init(&ctx->in.sha256);
	else
		mp_crypto_mask_sha512_init(&ctx->in.sha512, ctx->kind == 3 ? 48u : 64u);
}

static void _m_update(mp_crypto_hmac_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len) {
	if(ctx->kind == 1)
		mp_crypto_mask_sha1_update(&ctx->in.sha1, rng, in0, in1, len);
	else if(ctx->kind == 2)
		mp_crypto_mask_sha256_update(&ctx->in.sha256, rng, in0, in1, len);
	else
		mp_crypto_mask_sha512_update(&ctx->in.sha512, rng, in0, in1, len);
}

static void _m_final(mp_crypto_hmac_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1) {
	if(ctx->kind == 1)
		mp_crypto_mask_sha1_final(&ctx->in.sha1, rng, out0, out1);
	else if(ctx->kind == 2)
		mp_crypto_mask_sha256_final(&ctx->in.sha256, rng, out0, out1);
	else
		mp_crypto_mask_sha512_final(&ctx->in.sha512, rng, out0, out1);
}

static mp_ret_t _sca_init(mp_crypto_hmac_t *ctx, const mp_crypto_hash_algo_t *algo, uint8_t *key0, uint8_t *key1, unsigned int keylen) {
	mp_crypto_mask_rng_t rng;
	uint8_t b0[MP_CRYPTO_HASH_BLOCK_MAX];
	uint8_t b1[MP_CRYPTO_HASH_BLOCK_MAX];
	unsigned int kind, n;

	kind = _hmac_kind(algo);
	if(!kind) {
		mp_crypto_wipe(ctx, sizeof(*ctx));
		return(FALSE);
	}
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_wipe(ctx, sizeof(*ctx));
		return(FALSE);
	}
	ctx->kind = (uint8_t)kind;
	ctx->algo = algo;
	memset(b0, 0, algo->block);
	memset(b1, 0, algo->block);
	if(keylen > algo->block) {
		uint8_t d0[MP_CRYPTO_HASH_SIZE_MAX];
		uint8_t d1[MP_CRYPTO_HASH_SIZE_MAX];
		uint8_t c0[64], c1[64];
		uint8_t *p0 = key0;
		uint8_t *p1 = key1;
		unsigned int left = keylen;

		_m_init(ctx);
		while(left) {
			n = left > 64u ? 64u : left;
			if(p1) {
				_refresh_bytes(&rng, p0, p1, n);
				memcpy(c0, p0, n);
				memcpy(c1, p1, n);
				p1 += n;
			}
			else {
				unsigned int i;

				for(i = 0; i < n; i++) {
					uint8_t r = (uint8_t)mp_crypto_mask_word(&rng);

					c0[i] = (uint8_t)(p0[i] ^ r);
					c1[i] = r;
				}
			}
			_m_update(ctx, &rng, c0, c1, n);
			p0 += n;
			left -= n;
		}
		_m_final(ctx, &rng, d0, d1);
		memcpy(b0, d0, algo->size);
		memcpy(b1, d1, algo->size);
		mp_crypto_wipe(d0, sizeof(d0));
		mp_crypto_wipe(d1, sizeof(d1));
		mp_crypto_wipe(c0, sizeof(c0));
		mp_crypto_wipe(c1, sizeof(c1));
	}
	else if(keylen && key1) {
		_refresh_bytes(&rng, key0, key1, keylen);
		memcpy(b0, key0, keylen);
		memcpy(b1, key1, keylen);
	}
	else if(keylen) {
		for(n = 0; n < keylen; n++) {
			uint8_t r = (uint8_t)mp_crypto_mask_word(&rng);

			b0[n] = (uint8_t)(key0[n] ^ r);
			b1[n] = r;
		}
	}
	for(n = 0; n < algo->block; n++) {
		ctx->outer[0][n] = (uint8_t)(b0[n] ^ 0x5c);
		ctx->outer[1][n] = b1[n];
		b0[n] = (uint8_t)(b0[n] ^ 0x36);
	}
	_refresh_bytes(&rng, ctx->outer[0], ctx->outer[1], algo->block);
	_m_init(ctx);
	_m_update(ctx, &rng, b0, b1, algo->block);
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#endif

/**
 * @brief Start a MAC
 *
 * @param[in] ctx Context, owned by the caller
 * @param[in] hash Name of the hash, as mp_crypto_hash_find() takes it: "SHA256"
 * @param[in] key Key bytes, NULL for an empty key
 * @param[in] keylen Key length; longer than the block, it is hashed first
 * @return FALSE when the build does not carry hash, or under MP_CRYPTO_SCA when there is no entropy
 */
#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_hmac_init_shares(mp_crypto_hmac_t *ctx, const char *hash, uint8_t *key0, uint8_t *key1, unsigned int keylen) {
	const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find(hash);

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(!algo || algo->size > algo->block || algo->block > MP_CRYPTO_HASH_BLOCK_MAX)
		return(FALSE);
	if(!key1 && !key0)
		keylen = 0;
	if(keylen && !key0)
		return(FALSE);
#if defined(MP_ARCH_HMAC) && defined(MP_ARCH_HMAC_SCA)
	if(!key1 && mp_arch_hmac_init(&ctx->hw, algo, key0, keylen) == YES) {
		ctx->algo = algo;
		ctx->onHardware = YES;
		return(TRUE);
	}
#endif
	return(_sca_init(ctx, algo, key0, key1, keylen));
}

void mp_crypto_hmac_update_shares(mp_crypto_hmac_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size) {
	mp_crypto_mask_rng_t rng;

	if(!ctx->algo || !size)
		return;
#ifdef MP_ARCH_FUSE
	if(ctx->fuse_gen) {
		if(!in1) {
			mp_arch_hmac_fuse_update(ctx->fuse_gen, in0, size);
			return;
		}
		mp_crypto_hmac_free(ctx);
		return;
	}
#endif
#if defined(MP_ARCH_HMAC) && defined(MP_ARCH_HMAC_SCA)
	if(ctx->onHardware == YES) {
		if(!in1) {
			mp_arch_hmac_update(&ctx->hw, in0, size);
			return;
		}
		mp_crypto_hmac_free(ctx);
		return;
	}
#endif
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_hmac_free(ctx);
		return;
	}
	_refresh_state(ctx, &rng);
	_m_update(ctx, &rng, in0, in1, size);
	mp_crypto_mask_stop(&rng);
}

void mp_crypto_hmac_update_secret(mp_crypto_hmac_t *ctx, const void *data, unsigned int size) {
	mp_crypto_mask_rng_t rng;
	const uint8_t *p = data;

	if(!ctx->algo || !size)
		return;
#ifdef MP_ARCH_FUSE
	if(ctx->fuse_gen) {
		mp_crypto_hmac_free(ctx);
		return;
	}
#endif
#if defined(MP_ARCH_HMAC) && defined(MP_ARCH_HMAC_SCA)
	if(ctx->onHardware == YES) {
		mp_crypto_hmac_free(ctx);
		return;
	}
#endif
	if(!p) {
		mp_crypto_hmac_free(ctx);
		return;
	}
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_hmac_free(ctx);
		return;
	}
	_refresh_state(ctx, &rng);
	while(size) {
		uint8_t c0[64], c1[64];
		unsigned int n = size > 64u ? 64u : size;
		unsigned int i;

		for(i = 0; i < n; i++) {
			uint8_t r = (uint8_t)mp_crypto_mask_word(&rng);

			c0[i] = (uint8_t)(p[i] ^ r);
			c1[i] = r;
		}
		_m_update(ctx, &rng, c0, c1, n);
		mp_crypto_wipe(c0, sizeof(c0));
		mp_crypto_wipe(c1, sizeof(c1));
		p += n;
		size -= n;
	}
	mp_crypto_mask_stop(&rng);
}

unsigned int mp_crypto_hmac_final_shares(mp_crypto_hmac_t *ctx, uint8_t *out0, uint8_t *out1) {
	mp_crypto_mask_rng_t rng;
	uint8_t d0[MP_CRYPTO_HASH_SIZE_MAX], d1[MP_CRYPTO_HASH_SIZE_MAX];
	uint8_t t0[MP_CRYPTO_HASH_SIZE_MAX], t1[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int size, block, i;

	if(!ctx->algo)
		return(0);
	if(!out0) {
		mp_crypto_hmac_free(ctx);
		return(0);
	}
	size = ctx->algo->size;
#ifdef MP_ARCH_FUSE
	if(ctx->fuse_gen) {
		if(out1 || mp_arch_hmac_fuse_final(ctx->fuse_gen, out0) != YES) {
			mp_crypto_hmac_free(ctx);
			return(0);
		}
		mp_crypto_hmac_free(ctx);
		return(size);
	}
#endif
#if defined(MP_ARCH_HMAC) && defined(MP_ARCH_HMAC_SCA)
	if(ctx->onHardware == YES) {
		if(out1) {
			mp_crypto_hmac_free(ctx);
			return(0);
		}
		mp_arch_hmac_final(&ctx->hw, out0);
		mp_crypto_hmac_free(ctx);
		return(size);
	}
#endif
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_hmac_free(ctx);
		return(0);
	}
	block = ctx->algo->block;
	_refresh_state(ctx, &rng);
	_m_final(ctx, &rng, d0, d1);
	_refresh_bytes(&rng, ctx->outer[0], ctx->outer[1], block);
	_refresh_bytes(&rng, d0, d1, size);
	_m_init(ctx);
	_m_update(ctx, &rng, ctx->outer[0], ctx->outer[1], block);
	_m_update(ctx, &rng, d0, d1, size);
	_m_final(ctx, &rng, t0, t1);
	if(out1) {
		memcpy(out0, t0, size);
		memcpy(out1, t1, size);
	}
	else {
		for(i = 0; i < size; i++)
			out0[i] = (uint8_t)(mp_ct_barrier(t0[i]) ^ mp_ct_barrier(t1[i]));
	}
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_mask_stop(&rng);
	mp_crypto_hmac_free(ctx);
	return(size);
}
#endif

mp_ret_t mp_crypto_hmac_init(mp_crypto_hmac_t *ctx, const char *hash, const void *key, unsigned int keylen) {
#ifdef MP_CRYPTO_SCA
	if(!key)
		keylen = 0;
	return(mp_crypto_hmac_init_shares(ctx, hash, (uint8_t *)key, NULL, keylen));
#else
	const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find(hash);
	uint8_t pad[MP_CRYPTO_HASH_BLOCK_MAX];
	unsigned int n;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(!algo || algo->size > algo->block || algo->block > MP_CRYPTO_HASH_BLOCK_MAX)
		return(FALSE);
	if(!key)
		keylen = 0;

#ifdef MP_ARCH_HMAC
	if(mp_arch_hmac_init(&ctx->hw, algo, key, keylen) == YES) {
		ctx->algo = algo;
		ctx->onHardware = YES;
		return(TRUE);
	}
#endif

	memset(pad, 0, sizeof(pad));
	if(keylen > algo->block) {
		mp_crypto_hash_init(&ctx->inner, algo->name);
		mp_crypto_hash_update(&ctx->inner, key, keylen);
		mp_crypto_hash_digest(&ctx->inner, pad);
	}
	else if(keylen > 0)
		memcpy(pad, key, keylen);

	for(n = 0; n < algo->block; n++) {
		ctx->outer[n] = pad[n] ^ 0x5c;
		pad[n] ^= 0x36;
	}
	mp_crypto_hash_init(&ctx->inner, algo->name);
	mp_crypto_hash_update(&ctx->inner, pad, algo->block);
	mp_crypto_wipe(pad, sizeof(pad));

	ctx->algo = algo;
	return(TRUE);
#endif
}

static int _sha256(const mp_crypto_hash_algo_t *algo) {
	const char *name = algo->name;

	return(name && name[0] == 'S' && name[1] == 'H' && name[2] == 'A' && name[3] == '2' && name[4] == '5' && name[5] == '6' && name[6] == 0);
}

/**
 * @brief Start a MAC whose key stays in an eFuse slot
 *
 * @param[in] ctx Context, owned by the caller
 * @param[in] hash "SHA256"
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_HMAC
 * @return FALSE when hash is not SHA-256 or the slot refuses
 */
mp_ret_t mp_crypto_hmac_init_fuse(mp_crypto_hmac_t *ctx, const char *hash, const mp_crypto_fuse_t *fuse) {
	const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find(hash);
	static mp_bool_t said;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(!algo || !_sha256(algo))
		return(FALSE);
#ifdef MP_ARCH_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_HMAC) != YES)
		return(FALSE);
	if(mp_arch_hmac_fuse_init(&ctx->fuse_gen, fuse->slot) != YES) {
		if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
			mp_printk("HMAC: the accelerator refused the fuse");
		}
		return(FALSE);
	}
	ctx->algo = algo;
	return(TRUE);
#else
	(void)fuse;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("HMAC: this build has no fuse");
	}
	return(FALSE);
#endif
}

/**
 * @brief MAC more bytes
 *
 * Does nothing on a context that is not started.
 *
 * @param[in] ctx Context
 * @param[in] data Bytes
 * @param[in] size Number of bytes
 */
void mp_crypto_hmac_update(mp_crypto_hmac_t *ctx, const void *data, unsigned int size) {
	if(!ctx->algo)
		return;
#ifdef MP_ARCH_FUSE
	if(ctx->fuse_gen) {
		mp_arch_hmac_fuse_update(ctx->fuse_gen, data, size);
		return;
	}
#endif
#if defined(MP_ARCH_HMAC) && (!defined(MP_CRYPTO_SCA) || defined(MP_ARCH_HMAC_SCA))
	if(ctx->onHardware == YES) {
		mp_arch_hmac_update(&ctx->hw, data, size);
		return;
	}
#endif
#ifdef MP_CRYPTO_SCA
	mp_crypto_hmac_update_shares(ctx, data, NULL, size);
#else
	mp_crypto_hash_update(&ctx->inner, data, size);
#endif
}

/**
 * @brief End a MAC
 *
 * The context is wiped afterwards.
 *
 * @param[in] ctx Context
 * @param[out] tag Digest size of the hash, at most MP_CRYPTO_HMAC_SIZE_MAX bytes
 * @return Bytes written, 0 when ctx was not started or, under MP_CRYPTO_SCA, when there is no entropy
 */
unsigned int mp_crypto_hmac_final(mp_crypto_hmac_t *ctx, uint8_t *tag) {
#ifdef MP_CRYPTO_SCA
	return(mp_crypto_hmac_final_shares(ctx, tag, NULL));
#else
	uint8_t inner[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int size;

	if(!ctx->algo)
		return(0);
	size = ctx->algo->size;

#ifdef MP_ARCH_FUSE
	if(ctx->fuse_gen) {
		if(!tag || mp_arch_hmac_fuse_final(ctx->fuse_gen, tag) != YES) {
			mp_crypto_hmac_free(ctx);
			return(0);
		}
		mp_crypto_hmac_free(ctx);
		return(size);
	}
#endif
#ifdef MP_ARCH_HMAC
	if(ctx->onHardware == YES) {
		mp_arch_hmac_final(&ctx->hw, tag);
		mp_crypto_hmac_free(ctx);
		return(size);
	}
#endif

	/* the inner context is wiped by its digest, so the outer hash runs in it */
	mp_crypto_hash_digest(&ctx->inner, inner);
	mp_crypto_hash_init(&ctx->inner, ctx->algo->name);
	mp_crypto_hash_update(&ctx->inner, ctx->outer, ctx->algo->block);
	mp_crypto_hash_update(&ctx->inner, inner, size);
	mp_crypto_hash_digest(&ctx->inner, tag);
	mp_crypto_wipe(inner, sizeof(inner));
	mp_crypto_hmac_free(ctx);
	return(size);
#endif
}

/**
 * @brief Drop a MAC
 *
 * Wipes the context, the padded key with it. Safe on a context already ended.
 *
 * @param[in] ctx Context
 */
void mp_crypto_hmac_free(mp_crypto_hmac_t *ctx) {
#ifdef MP_ARCH_FUSE
	if(ctx->fuse_gen)
		mp_arch_hmac_fuse_drop(ctx->fuse_gen);
#endif
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**
 * @brief One-shot MAC
 *
 * @param[in] hash Name of the hash
 * @param[in] key Key bytes
 * @param[in] keylen Key length
 * @param[in] data Message
 * @param[in] size Message length
 * @param[out] tag At most MP_CRYPTO_HMAC_SIZE_MAX bytes
 * @return Bytes written, 0 when the build does not carry hash
 */
unsigned int mp_crypto_hmac(const char *hash, const void *key, unsigned int keylen, const void *data, unsigned int size, uint8_t *tag) {
	mp_crypto_hmac_t ctx;

	if(mp_crypto_hmac_init(&ctx, hash, key, keylen) != TRUE)
		return(0);
	mp_crypto_hmac_update(&ctx, data, size);
	return(mp_crypto_hmac_final(&ctx, tag));
}

#if defined(SUPPORT_COMMON_CRYPTO_SELFTEST) && defined(MP_ARCH_HMAC)

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_hmac_soft_init(mp_crypto_hmac_t *ctx, const char *hash, const void *key, unsigned int keylen) {
	const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find(hash);
	mp_ret_t ok;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(!algo || algo->size > algo->block || algo->block > MP_CRYPTO_HASH_BLOCK_MAX)
		return(FALSE);
	if(!key)
		keylen = 0;
	ok = _sca_init(ctx, algo, (uint8_t *)key, NULL, keylen);
	if(ok == TRUE)
		ctx->onHardware = NO;
	return(ok);
}

void mp_crypto_hmac_soft_update(mp_crypto_hmac_t *ctx, const void *data, unsigned int size) {
	if(ctx->onHardware == YES)
		ctx->onHardware = NO;
	mp_crypto_hmac_update(ctx, data, size);
}

unsigned int mp_crypto_hmac_soft_final(mp_crypto_hmac_t *ctx, uint8_t *tag) {
	if(ctx->onHardware == YES)
		ctx->onHardware = NO;
	return(mp_crypto_hmac_final(ctx, tag));
}
#else
/* public hash_init arms a hash accelerator; the software MAC must not follow it */
static void _hash_soft(mp_crypto_hash_t *hash, const char *name) {
	mp_crypto_hash_init(hash, name);
	if(!hash->algo || !hash->algo->name)
		return;
#if defined(SUPPORT_COMMON_CRYPTO_HASH_SHA1) && defined(MP_ARCH_SHA1)
	if(strcmp(hash->algo->name, "SHA1") == 0)
		hash->ctx.sha1.onHardware = NO;
#endif
#if defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256) && defined(MP_ARCH_SHA256)
	if(strcmp(hash->algo->name, "SHA256") == 0)
		hash->ctx.sha256.onHardware = NO;
#endif
#if defined(SUPPORT_COMMON_CRYPTO_HASH_SHA384) && defined(MP_ARCH_SHA384)
	if(strcmp(hash->algo->name, "SHA384") == 0)
		hash->ctx.sha384.onHardware = NO;
#endif
#if defined(SUPPORT_COMMON_CRYPTO_HASH_SHA512) && defined(MP_ARCH_SHA512)
	if(strcmp(hash->algo->name, "SHA512") == 0)
		hash->ctx.sha512.onHardware = NO;
#endif
#if defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S) && defined(MP_ARCH_BLAKE2S)
	if(strcmp(hash->algo->name, "BLAKE2S") == 0)
		hash->ctx.blake2s.onHardware = NO;
#endif
}

mp_ret_t mp_crypto_hmac_soft_init(mp_crypto_hmac_t *ctx, const char *hash, const void *key, unsigned int keylen) {
	const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find(hash);
	uint8_t pad[MP_CRYPTO_HASH_BLOCK_MAX];
	unsigned int n;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(!algo || algo->size > algo->block || algo->block > MP_CRYPTO_HASH_BLOCK_MAX)
		return(FALSE);
	if(!key)
		keylen = 0;

	memset(pad, 0, sizeof(pad));
	if(keylen > algo->block) {
		_hash_soft(&ctx->inner, algo->name);
		if(!ctx->inner.algo) {
			mp_crypto_wipe(pad, sizeof(pad));
			mp_crypto_hmac_free(ctx);
			return(FALSE);
		}
		mp_crypto_hash_update(&ctx->inner, key, keylen);
		mp_crypto_hash_digest(&ctx->inner, pad);
	}
	else if(keylen > 0)
		memcpy(pad, key, keylen);

	for(n = 0; n < algo->block; n++) {
		ctx->outer[n] = (uint8_t)(pad[n] ^ 0x5c);
		pad[n] ^= 0x36;
	}
	_hash_soft(&ctx->inner, algo->name);
	if(!ctx->inner.algo) {
		mp_crypto_wipe(pad, sizeof(pad));
		mp_crypto_hmac_free(ctx);
		return(FALSE);
	}
	mp_crypto_hash_update(&ctx->inner, pad, algo->block);
	mp_crypto_wipe(pad, sizeof(pad));
	ctx->algo = algo;
	ctx->onHardware = NO;
	return(TRUE);
}

void mp_crypto_hmac_soft_update(mp_crypto_hmac_t *ctx, const void *data, unsigned int size) {
	if(!ctx->algo)
		return;
	mp_crypto_hash_update(&ctx->inner, data, size);
}

unsigned int mp_crypto_hmac_soft_final(mp_crypto_hmac_t *ctx, uint8_t *tag) {
	uint8_t inner[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int size;
	const char *name;

	if(!ctx->algo || !tag)
		return(0);
	size = ctx->algo->size;
	name = ctx->algo->name;
	mp_crypto_hash_digest(&ctx->inner, inner);
	_hash_soft(&ctx->inner, name);
	if(!ctx->inner.algo) {
		mp_crypto_wipe(inner, sizeof(inner));
		mp_crypto_hmac_free(ctx);
		return(0);
	}
	mp_crypto_hash_update(&ctx->inner, ctx->outer, ctx->algo->block);
	mp_crypto_hash_update(&ctx->inner, inner, size);
	mp_crypto_hash_digest(&ctx->inner, tag);
	mp_crypto_wipe(inner, sizeof(inner));
	mp_crypto_hmac_free(ctx);
	return(size);
}
#endif

#endif

/**@}*/

#endif
