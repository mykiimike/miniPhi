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

#ifndef _HAVE_MPOTA_INTERNAL_H
	#define _HAVE_MPOTA_INTERNAL_H

	/* -std=c99 hides POSIX. The host tool reads /dev/urandom and the trust file. */
	#ifndef _DEFAULT_SOURCE
		#define _DEFAULT_SOURCE
	#endif

	#include <stdio.h>
	#include <stdlib.h>
	#include <stdint.h>
	#include <string.h>

	#include "../../common/ota/need.h"
	#include <mp.h>
	#include "../../common/ota/ota.h"

	#define MPOTA_TRUST_DIR "trust"
	#define MPOTA_TRUST_PATH "trust/ota.key"
	#define MPOTA_TRUST_MAGIC "MPOTRUST"
	#define MPOTA_TRUST_VERSION 1
	#define MPOTA_TRUST_HEAD 32
	#define MPOTA_FILE_MAX (64u * 1024u * 1024u)

	/** Trust file. Private material and the cipher key stay in memory only. */
	typedef struct {
		uint16_t version;
		uint16_t sign;
		uint16_t sign_pq;
		uint16_t cipher;
		uint8_t *priv;
		uint32_t priv_len;
		uint8_t *pub;
		uint32_t pub_len;
		uint8_t *pq_priv;
		uint32_t pq_priv_len;
		uint8_t *pq_pub;
		uint32_t pq_pub_len;
		uint8_t key[MP_OTA_CIPHER_STORE];
	} mpota_trust_t;

	/** @param reason One line on stderr. @return 1. */
	int mpota_fail(const char *reason);
	/** @return 0. Prints the compiled suite. */
	int mpota_version(void);

	/**
	 * Fill buf from /dev/urandom.
	 * @return 0, or -1.
	 */
	int mpota_random(void *buf, unsigned int n);

	/**
	 * Read a whole file, at most MPOTA_FILE_MAX bytes.
	 * @return 0, -1 when the file is missing, -2 otherwise.
	 */
	int mpota_read_file(const char *path, uint8_t **out, unsigned int *len);
	/**
	 * Write a file and fsync it.
	 * @return 0, or -1.
	 */
	int mpota_write_file(const char *path, const void *data, unsigned int len, int mode);

	/** Wipe and free every secret in t. */
	void mpota_trust_clear(mpota_trust_t *t);
	/** @return 0, or -1. The write is atomic. */
	int mpota_trust_save(const mpota_trust_t *t, const char *path);
	/**
	 * Load trust/ota.key.
	 * @return 0, -1 when it is missing, -2 when it is not a trust file.
	 */
	int mpota_trust_load(mpota_trust_t *t, const char *path);
	/** @return 0, or 1. */
	int mpota_trust_new(void);
	/** @return 0, or 1. Prints public keys only. */
	int mpota_trust_show(void);

	/**
	 * Draw the suite's keys into t. LMS stores I, the seed and q.
	 * @return NULL, or a one-line reason.
	 */
	const char *mpota_keygen(mpota_trust_t *t);

	/**
	 * Copy t's private keys into priv and pq.
	 * LMS rebuilds the live struct and refuses when the trust file cannot be updated.
	 * @return NULL, or a one-line reason.
	 */
	const char *mpota_bind(mpota_trust_t *t, void *priv, void *pq);

	/**
	 * ELF payload.
	 * @return 1 and a malloc'd payload, 0 when file is not an ELF, -1 on a bad ELF.
	 */
	int mpota_elf_payload(const uint8_t *file, unsigned int len,
		uint8_t **payload, uint32_t *payload_size,
		uint16_t *kind, uint32_t *origin, uint32_t *entry,
		const char **why);

	/** @return 0, or 1. */
	int mpota_generate(int argc, char **argv);
	/** @return 0, or 1. */
	int mpota_verify(int argc, char **argv);

#endif
