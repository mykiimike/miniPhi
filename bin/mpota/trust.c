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
#include <sys/stat.h>

/* trust/ota.key: magic, version, sign, sign_pq, cipher, four lengths,
 * the classical private and public keys, the optional second pair, then
 * 32 cipher-key bytes. Little-endian. No trailing bytes. */

static int write_full(int fd, const uint8_t *p, unsigned int n) {
	unsigned int off = 0;

	while(off < n) {
		ssize_t w = write(fd, p + off, n - off);

		if(w < 0) {
			if(errno == EINTR)
				continue;
			return(-1);
		}
		if(w == 0)
			return(-1);
		off += (unsigned int)w;
	}
	return(0);
}

static int read_full(int fd, uint8_t *p, unsigned int n) {
	unsigned int off = 0;

	while(off < n) {
		ssize_t r = read(fd, p + off, n - off);

		if(r < 0) {
			if(errno == EINTR)
				continue;
			return(-1);
		}
		if(r == 0)
			return(-1);
		off += (unsigned int)r;
	}
	return(0);
}

int mpota_read_file(const char *path, uint8_t **out, unsigned int *len) {
	int fd;
	struct stat st;
	uint8_t *buf;

	if(!path || !out || !len)
		return(-2);
	*out = NULL;
	*len = 0;
	fd = open(path, O_RDONLY);
	if(fd < 0)
		return(errno == ENOENT ? -1 : -2);
	if(fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || (uint64_t)st.st_size > MPOTA_FILE_MAX) {
		close(fd);
		return(-2);
	}
	buf = (uint8_t *)malloc((size_t)st.st_size + 1);
	if(!buf) {
		close(fd);
		return(-2);
	}
	if(st.st_size && read_full(fd, buf, (unsigned int)st.st_size) != 0) {
		mp_crypto_wipe(buf, (size_t)st.st_size + 1);
		free(buf);
		close(fd);
		return(-2);
	}
	close(fd);
	*out = buf;
	*len = (unsigned int)st.st_size;
	return(0);
}

int mpota_write_file(const char *path, const void *data, unsigned int len, int mode) {
	int fd;

	if(!path || (len && !data))
		return(-1);
	fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, mode);
	if(fd < 0)
		return(-1);
	if(fchmod(fd, mode) != 0 || (len && write_full(fd, (const uint8_t *)data, len) != 0) || fsync(fd) != 0) {
		close(fd);
		unlink(path);
		return(-1);
	}
	if(close(fd) != 0) {
		unlink(path);
		return(-1);
	}
	return(0);
}

static void wipe_free(uint8_t *p, uint32_t n) {
	if(p && n)
		mp_crypto_wipe(p, n);
	free(p);
}

void mpota_trust_clear(mpota_trust_t *t) {
	if(!t)
		return;
	wipe_free(t->priv, t->priv_len);
	wipe_free(t->pub, t->pub_len);
	wipe_free(t->pq_priv, t->pq_priv_len);
	wipe_free(t->pq_pub, t->pq_pub_len);
	mp_crypto_wipe(t->key, sizeof(t->key));
	memset(t, 0, sizeof(*t));
}

static uint8_t *dup_bytes(const uint8_t *p, uint32_t n) {
	uint8_t *d;

	if(!n)
		return(NULL);
	d = (uint8_t *)malloc(n);
	if(!d)
		return(NULL);
	memcpy(d, p, n);
	return(d);
}

static int pack(const mpota_trust_t *t, uint8_t **out, unsigned int *outlen) {
	uint64_t n;
	uint8_t *p;
	unsigned int off;

	n = (uint64_t)MPOTA_TRUST_HEAD + t->priv_len + t->pub_len + t->pq_priv_len + t->pq_pub_len + MP_OTA_CIPHER_STORE;
	if(n > MPOTA_FILE_MAX)
		return(-1);
	p = (uint8_t *)malloc((size_t)n);
	if(!p)
		return(-1);
	memset(p, 0, (size_t)n);
	memcpy(p, MPOTA_TRUST_MAGIC, 8);
	mp_ota_w16(p + 8, t->version);
	mp_ota_w16(p + 10, t->sign);
	mp_ota_w16(p + 12, t->sign_pq);
	mp_ota_w16(p + 14, t->cipher);
	mp_ota_w32(p + 16, t->priv_len);
	mp_ota_w32(p + 20, t->pub_len);
	mp_ota_w32(p + 24, t->pq_priv_len);
	mp_ota_w32(p + 28, t->pq_pub_len);
	off = MPOTA_TRUST_HEAD;
	if(t->priv_len) {
		memcpy(p + off, t->priv, t->priv_len);
		off += t->priv_len;
	}
	if(t->pub_len) {
		memcpy(p + off, t->pub, t->pub_len);
		off += t->pub_len;
	}
	if(t->pq_priv_len) {
		memcpy(p + off, t->pq_priv, t->pq_priv_len);
		off += t->pq_priv_len;
	}
	if(t->pq_pub_len) {
		memcpy(p + off, t->pq_pub, t->pq_pub_len);
		off += t->pq_pub_len;
	}
	memcpy(p + off, t->key, MP_OTA_CIPHER_STORE);
	*out = p;
	*outlen = (unsigned int)n;
	return(0);
}

int mpota_trust_save(const mpota_trust_t *t, const char *path) {
	uint8_t *buf = NULL;
	unsigned int len = 0;
	char tmp[160];
	int fd;
	int dir;
	size_t plen;

	if(!t || !path)
		return(-1);
	plen = strlen(path);
	if(plen + 5 >= sizeof(tmp))
		return(-1);
	if(pack(t, &buf, &len) != 0)
		return(-1);
	memcpy(tmp, path, plen);
	memcpy(tmp + plen, ".tmp", 5);
	fd = open(tmp, O_CREAT | O_TRUNC | O_WRONLY, 0600);
	if(fd < 0) {
		mp_crypto_wipe(buf, len);
		free(buf);
		return(-1);
	}
	if(fchmod(fd, 0600) != 0 || write_full(fd, buf, len) != 0 || fsync(fd) != 0) {
		close(fd);
		unlink(tmp);
		mp_crypto_wipe(buf, len);
		free(buf);
		return(-1);
	}
	if(close(fd) != 0) {
		unlink(tmp);
		mp_crypto_wipe(buf, len);
		free(buf);
		return(-1);
	}
	if(rename(tmp, path) != 0) {
		unlink(tmp);
		mp_crypto_wipe(buf, len);
		free(buf);
		return(-1);
	}
	dir = open(MPOTA_TRUST_DIR, O_RDONLY | O_DIRECTORY);
	if(dir >= 0) {
		fsync(dir);
		close(dir);
	}
	mp_crypto_wipe(buf, len);
	free(buf);
	return(0);
}

int mpota_trust_load(mpota_trust_t *t, const char *path) {
	uint8_t *file = NULL;
	unsigned int len = 0;
	uint64_t body;
	uint64_t sum;
	unsigned int off;
	int st;

	if(!t)
		return(-2);
	memset(t, 0, sizeof(*t));
	st = mpota_read_file(path, &file, &len);
	if(st != 0)
		return(st);
	if(len < MPOTA_TRUST_HEAD + MP_OTA_CIPHER_STORE || memcmp(file, MPOTA_TRUST_MAGIC, 8) != 0) {
		mp_crypto_wipe(file, len);
		free(file);
		return(-2);
	}
	t->version = mp_ota_r16(file + 8);
	t->sign = mp_ota_r16(file + 10);
	t->sign_pq = mp_ota_r16(file + 12);
	t->cipher = mp_ota_r16(file + 14);
	t->priv_len = mp_ota_r32(file + 16);
	t->pub_len = mp_ota_r32(file + 20);
	t->pq_priv_len = mp_ota_r32(file + 24);
	t->pq_pub_len = mp_ota_r32(file + 28);
	if(t->version != MPOTA_TRUST_VERSION) {
		mp_crypto_wipe(file, len);
		free(file);
		memset(t, 0, sizeof(*t));
		return(-2);
	}
	body = (uint64_t)len - MPOTA_TRUST_HEAD - MP_OTA_CIPHER_STORE;
	sum = (uint64_t)t->priv_len + t->pub_len + t->pq_priv_len + t->pq_pub_len;
	if(sum != body) {
		mp_crypto_wipe(file, len);
		free(file);
		memset(t, 0, sizeof(*t));
		return(-2);
	}
	off = MPOTA_TRUST_HEAD;
	t->priv = dup_bytes(file + off, t->priv_len);
	off += t->priv_len;
	t->pub = dup_bytes(file + off, t->pub_len);
	off += t->pub_len;
	t->pq_priv = dup_bytes(file + off, t->pq_priv_len);
	off += t->pq_priv_len;
	t->pq_pub = dup_bytes(file + off, t->pq_pub_len);
	off += t->pq_pub_len;
	memcpy(t->key, file + off, MP_OTA_CIPHER_STORE);
	if((t->priv_len && !t->priv) || (t->pub_len && !t->pub) ||
			(t->pq_priv_len && !t->pq_priv) || (t->pq_pub_len && !t->pq_pub)) {
		mp_crypto_wipe(file, len);
		free(file);
		mpota_trust_clear(t);
		return(-2);
	}
	mp_crypto_wipe(file, len);
	free(file);
	return(0);
}

static void print_hex(const char *label, const uint8_t *p, unsigned int n) {
	unsigned int i;

	printf("%s ", label);
	for(i = 0; i < n; i++)
		printf("%02x", p[i]);
	printf("\n");
}

static int ensure_dir(void) {
	struct stat st;

	if(mkdir(MPOTA_TRUST_DIR, 0700) == 0)
		return(0);
	if(errno != EEXIST)
		return(-1);
	if(stat(MPOTA_TRUST_DIR, &st) != 0 || !S_ISDIR(st.st_mode))
		return(-1);
	return(0);
}

int mpota_trust_new(void) {
	mpota_trust_t t;
	const char *why;

	memset(&t, 0, sizeof(t));
	if(ensure_dir() != 0)
		return(mpota_fail("trust"));
	why = mpota_keygen(&t);
	if(why) {
		mpota_trust_clear(&t);
		return(mpota_fail(why));
	}
	if(mpota_trust_save(&t, MPOTA_TRUST_PATH) != 0) {
		mpota_trust_clear(&t);
		return(mpota_fail("trust file"));
	}
	mpota_trust_clear(&t);
	printf("wrote %s\n", MPOTA_TRUST_PATH);
	return(0);
}

int mpota_trust_show(void) {
	mpota_trust_t t;
	int st;

	st = mpota_trust_load(&t, MPOTA_TRUST_PATH);
	if(st == -1)
		return(mpota_fail("missing trust file"));
	if(st != 0)
		return(mpota_fail("bad trust file"));
	printf("sign 0x%04x %s\n", t.sign, mp_ota_sign_label(t.sign));
	printf("sign_pq 0x%04x %s\n", t.sign_pq, mp_ota_sign_label(t.sign_pq));
	printf("cipher 0x%04x %s\n", t.cipher, mp_ota_cipher_label(t.cipher));
	print_hex("pub", t.pub, t.pub_len);
	if(t.pq_pub_len)
		print_hex("pub_pq", t.pq_pub, t.pq_pub_len);
	mpota_trust_clear(&t);
	return(0);
}
