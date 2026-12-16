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
#include <stdlib.h>

static int number(const char *s, uint32_t *out) {
	char *end;
	unsigned long v;

	if(!s || !s[0] || s[0] == '-' || s[0] == '+')
		return(-1);
	errno = 0;
	v = strtoul(s, &end, 0);
	if(errno || !end || *end || v > 0xfffffffful)
		return(-1);
	*out = (uint32_t)v;
	return(0);
}

int mpota_generate(int argc, char **argv) {
	const char *in = NULL;
	const char *out = NULL;
	int have_origin = 0;
	int have_entry = 0;
	uint32_t origin = 0;
	uint32_t entry = 0;
	uint16_t kind = MP_OTA_KIND_OPAQUE;
	int i;
	int elf;
	int st;
	uint8_t *file = NULL;
	unsigned int flen = 0;
	uint8_t *payload = NULL;
	uint32_t payload_size = 0;
	int payload_owned = 0;
	mpota_trust_t trust;
	const char *why = NULL;
	union {
		uint8_t raw[MP_OTA_SIGN_PRIV];
		uint64_t align;
	} live;
#if MP_OTA_PQ_PRIV > 0
	uint8_t pq[MP_OTA_PQ_PRIV];
#else
	uint8_t pq[1];
#endif
	uint8_t nonce[MP_OTA_NONCE_LEN];
	uint8_t *env = NULL;
	uint32_t total = 0;
	unsigned int envlen = 0;
	mp_ota_seal_in_t inseal;
	int rc = 1;

	memset(&trust, 0, sizeof(trust));
	for(i = 0; i < argc; i++) {
		if(strcmp(argv[i], "-o") == 0) {
			if(out || i + 1 >= argc)
				return(mpota_fail("usage: mpota generate <file> -o <out>"));
			out = argv[++i];
		}
		else if(strcmp(argv[i], "--origin") == 0) {
			if(have_origin || i + 1 >= argc || number(argv[++i], &origin) != 0)
				return(mpota_fail("origin"));
			have_origin = 1;
		}
		else if(strcmp(argv[i], "--entry") == 0) {
			if(have_entry || i + 1 >= argc || number(argv[++i], &entry) != 0)
				return(mpota_fail("entry"));
			have_entry = 1;
		}
		else if(argv[i][0] == '-')
			return(mpota_fail("usage: mpota generate <file> -o <out>"));
		else {
			if(in)
				return(mpota_fail("usage: mpota generate <file> -o <out>"));
			in = argv[i];
		}
	}
	if(!in || !out)
		return(mpota_fail("usage: mpota generate <file> -o <out>"));
	st = mpota_read_file(in, &file, &flen);
	if(st == -1)
		return(mpota_fail("missing file"));
	if(st != 0)
		return(mpota_fail("file"));
	elf = mpota_elf_payload(file, flen, &payload, &payload_size, &kind, &origin, &entry, &why);
	if(elf < 0) {
		mp_crypto_wipe(file, flen);
		free(file);
		return(mpota_fail(why));
	}
	if(elf == 0) {
		kind = (origin || entry) ? MP_OTA_KIND_XIP : MP_OTA_KIND_OPAQUE;
		payload = file;
		payload_size = flen;
		file = NULL;
		payload_owned = 1;
	}
	else {
		payload_owned = 1;
		if(have_origin || have_entry) {
			why = "origin";
			goto out;
		}
	}
	st = mpota_trust_load(&trust, MPOTA_TRUST_PATH);
	if(st == -1) {
		why = "missing trust file";
		goto out;
	}
	if(st != 0) {
		why = "bad trust file";
		goto out;
	}
	why = mpota_bind(&trust, live.raw, pq);
	if(why)
		goto out;
	if(mpota_random(nonce, sizeof(nonce)) != 0) {
		why = "random";
		goto out;
	}
	if(mp_ota_sealed_size(payload_size, &total) != TRUE) {
		why = "length";
		goto out;
	}
	env = (uint8_t *)malloc(total);
	if(!env) {
		why = "buffer";
		goto out;
	}
	memset(&inseal, 0, sizeof(inseal));
	inseal.payload = payload_size ? payload : NULL;
	inseal.payload_size = payload_size;
	inseal.kind = kind;
	inseal.origin = origin;
	inseal.entry = entry;
	inseal.priv = live.raw;
	#if MP_OTA_PQ_PRIV > 0
	inseal.pq_priv = pq;
	#endif
	inseal.key = trust.key;
	inseal.nonce = nonce;
	if(mp_ota_seal(&inseal, env, total, &envlen, &why) != TRUE || envlen != total) {
		if(!why)
			why = "length";
		goto out;
	}
	if(mpota_write_file(out, env, envlen, 0644) != 0) {
		why = "file";
		goto out;
	}
	printf("wrote %s\n", out);
	rc = 0;
	why = NULL;
out:
	mp_crypto_wipe(live.raw, sizeof(live.raw));
	mp_crypto_wipe(pq, sizeof(pq));
	mp_crypto_wipe(nonce, sizeof(nonce));
	if(env)
		mp_crypto_wipe(env, total);
	free(env);
	if(payload_owned) {
		if(payload && payload_size)
			mp_crypto_wipe(payload, payload_size);
		free(payload);
	}
	if(file) {
		mp_crypto_wipe(file, flen);
		free(file);
	}
	mpota_trust_clear(&trust);
	if(rc)
		return(mpota_fail(why));
	return(0);
}
