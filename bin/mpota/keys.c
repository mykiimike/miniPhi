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

#include "internal.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include "../../common/ota/port.h"

#if MP_OTA_SIGN == MP_OTA_SIGN_LMS
	#include <crypto/lms.h>
#endif

int mpota_random(void *buf, unsigned int n) {
	int fd;
	unsigned int off = 0;

	if(!buf && n)
		return(-1);
	fd = open("/dev/urandom", O_RDONLY);
	if(fd < 0)
		return(-1);
	while(off < n) {
		ssize_t r = read(fd, (uint8_t *)buf + off, n - off);

		if(r < 0) {
			if(errno == EINTR)
				continue;
			close(fd);
			return(-1);
		}
		if(r == 0) {
			close(fd);
			return(-1);
		}
		off += (unsigned int)r;
	}
	close(fd);
	return(0);
}

static uint8_t *own(const void *p, uint32_t n) {
	uint8_t *d;

	if(!n)
		return(NULL);
	d = (uint8_t *)malloc(n);
	if(!d)
		return(NULL);
	memcpy(d, p, n);
	return(d);
}

#if MP_OTA_SIGN == MP_OTA_SIGN_LMS
typedef struct {
	mpota_trust_t *trust;
	const char *path;
	int stored;
} mpota_lms_user_t;

static mpota_lms_user_t lms_user;

static int lms_preflight(const char *path) {
	char tmp[160];
	size_t n;
	int fd;

	fd = open(path, O_RDWR);
	if(fd < 0)
		return(-1);
	close(fd);
	n = strlen(path);
	if(n + 5 >= sizeof(tmp))
		return(-1);
	memcpy(tmp, path, n);
	memcpy(tmp + n, ".tmp", 5);
	fd = open(tmp, O_CREAT | O_TRUNC | O_WRONLY, 0600);
	if(fd < 0)
		return(-1);
	close(fd);
	unlink(tmp);
	return(0);
}

static mp_ret_t lms_persist(const mp_crypto_lms_priv_t *snap, void *user) {
	mpota_lms_user_t *u = (mpota_lms_user_t *)user;
	uint8_t old[MP_CRYPTO_LMS_PRIV];
	uint32_t have;

	if(!u || !u->trust || !snap || u->trust->priv_len != MP_CRYPTO_LMS_PRIV || !u->trust->priv)
		return(FALSE);
	have = mp_ota_r32(u->trust->priv + 48);
	if(snap->q < have)
		return(FALSE);
	memcpy(old, u->trust->priv, MP_CRYPTO_LMS_PRIV);
	memcpy(u->trust->priv, snap->I, 16);
	memcpy(u->trust->priv + 16, snap->seed, 32);
	mp_ota_w32(u->trust->priv + 48, snap->q);
	if(mpota_trust_save(u->trust, u->path) != 0) {
		memcpy(u->trust->priv, old, MP_CRYPTO_LMS_PRIV);
		mp_crypto_wipe(old, sizeof(old));
		return(FALSE);
	}
	mp_crypto_wipe(old, sizeof(old));
	u->stored = 1;
	return(TRUE);
}

static mp_ret_t lms_load(mp_crypto_lms_priv_t *stored, void *user) {
	mpota_lms_user_t *u = (mpota_lms_user_t *)user;
	mpota_trust_t fresh;

	if(!u || !stored || mpota_trust_load(&fresh, u->path) != 0)
		return(FALSE);
	if(fresh.priv_len != MP_CRYPTO_LMS_PRIV || !fresh.priv) {
		mpota_trust_clear(&fresh);
		return(FALSE);
	}
	memcpy(stored->I, fresh.priv, 16);
	memcpy(stored->seed, fresh.priv + 16, 32);
	stored->q = mp_ota_r32(fresh.priv + 48);
	mpota_trust_clear(&fresh);
	return(TRUE);
}

static void lms_pack(const mp_crypto_lms_priv_t *lms, uint8_t store[MP_CRYPTO_LMS_PRIV]) {
	memcpy(store, lms->I, 16);
	memcpy(store + 16, lms->seed, 32);
	mp_ota_w32(store + 48, lms->q);
}
#endif

const char *mpota_keygen(mpota_trust_t *t) {
	uint8_t seed[MP_OTA_SIGN_SEED ? MP_OTA_SIGN_SEED : 1];
#if MP_OTA_SIGN == MP_OTA_SIGN_LMS
	mp_crypto_lms_priv_t live;
	uint8_t store[MP_OTA_SIGN_STORE];
#else
	uint8_t live[MP_OTA_SIGN_PRIV];
#endif
	uint8_t pub[MP_OTA_SIGN_PUB];
#if MP_OTA_PQ_SEED > 0
	uint8_t pq_seed[MP_OTA_PQ_SEED];
	uint8_t pq_priv[MP_OTA_PQ_PRIV];
	uint8_t pq_pub[MP_OTA_PQ_PUB];
#endif
	const char *why = NULL;

	if(!t)
		return("buffer");
	memset(t, 0, sizeof(*t));
	t->version = MPOTA_TRUST_VERSION;
	t->sign = MP_OTA_SIGN;
	t->sign_pq = MP_OTA_SIGN_PQ;
	t->cipher = MP_OTA_CIPHER;
	if(mpota_random(seed, MP_OTA_SIGN_SEED) != 0 || mpota_random(t->key, MP_OTA_CIPHER_STORE) != 0) {
		why = "random";
		goto out;
	}
#if MP_OTA_SIGN == MP_OTA_SIGN_LMS
	if(mp_ota_sign_keypair(seed, MP_OTA_SIGN_SEED, &live, pub) != TRUE) {
		why = "keypair";
		mp_crypto_wipe(&live, sizeof(live));
		goto out;
	}
	lms_pack(&live, store);
	t->priv = own(store, MP_OTA_SIGN_STORE);
	mp_crypto_wipe(store, sizeof(store));
	mp_crypto_wipe(&live, sizeof(live));
#else
	if(mp_ota_sign_keypair(seed, MP_OTA_SIGN_SEED, live, pub) != TRUE) {
		why = "keypair";
		mp_crypto_wipe(live, sizeof(live));
		goto out;
	}
	t->priv = own(live, MP_OTA_SIGN_STORE);
	mp_crypto_wipe(live, sizeof(live));
#endif
	t->pub = own(pub, MP_OTA_SIGN_PUB);
	t->priv_len = MP_OTA_SIGN_STORE;
	t->pub_len = MP_OTA_SIGN_PUB;
	if(!t->priv || !t->pub) {
		why = "buffer";
		goto out;
	}
#if MP_OTA_PQ_SEED > 0
	if(mpota_random(pq_seed, MP_OTA_PQ_SEED) != 0) {
		why = "random";
		goto out;
	}
	if(mp_ota_pq_keypair(pq_seed, MP_OTA_PQ_SEED, pq_priv, pq_pub) != TRUE) {
		why = "pq keypair";
		mp_crypto_wipe(pq_priv, sizeof(pq_priv));
		mp_crypto_wipe(pq_pub, sizeof(pq_pub));
		mp_crypto_wipe(pq_seed, sizeof(pq_seed));
		goto out;
	}
	t->pq_priv = own(pq_priv, MP_OTA_PQ_PRIV);
	t->pq_pub = own(pq_pub, MP_OTA_PQ_PUB);
	t->pq_priv_len = MP_OTA_PQ_PRIV;
	t->pq_pub_len = MP_OTA_PQ_PUB;
	mp_crypto_wipe(pq_priv, sizeof(pq_priv));
	mp_crypto_wipe(pq_pub, sizeof(pq_pub));
	mp_crypto_wipe(pq_seed, sizeof(pq_seed));
	if(!t->pq_priv || !t->pq_pub)
		why = "buffer";
#endif
out:
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(pub, sizeof(pub));
	return(why);
}

const char *mpota_bind(mpota_trust_t *t, void *priv, void *pq) {
	if(!t || !priv)
		return("buffer");
	if(t->sign != MP_OTA_SIGN || t->sign_pq != MP_OTA_SIGN_PQ || t->cipher != MP_OTA_CIPHER)
		return("suite mismatch");
	if(t->priv_len != MP_OTA_SIGN_STORE || t->pub_len != MP_OTA_SIGN_PUB ||
			t->pq_priv_len != MP_OTA_PQ_PRIV || t->pq_pub_len != MP_OTA_PQ_PUB || !t->priv || !t->pub)
		return("suite mismatch");
#if MP_OTA_SIGN == MP_OTA_SIGN_LMS
	{
		mp_crypto_lms_priv_t *live = (mp_crypto_lms_priv_t *)priv;

		if(lms_preflight(MPOTA_TRUST_PATH) != 0)
			return("trust file");
		memset(live, 0, sizeof(*live));
		memcpy(live->I, t->priv, 16);
		memcpy(live->seed, t->priv + 16, 32);
		live->q = mp_ota_r32(t->priv + 48);
		live->persist = lms_persist;
		live->load = lms_load;
		lms_user.trust = t;
		lms_user.path = MPOTA_TRUST_PATH;
		lms_user.stored = 0;
		live->user = &lms_user;
	}
#else
	memcpy(priv, t->priv, MP_OTA_SIGN_PRIV);
#endif
#if MP_OTA_PQ_PRIV > 0
	if(!pq || !t->pq_priv)
		return("pq signature");
	memcpy(pq, t->pq_priv, MP_OTA_PQ_PRIV);
#else
	(void)pq;
#endif
	return(NULL);
}
