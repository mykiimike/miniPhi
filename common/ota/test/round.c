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

/* Host round trip of the default suite. Not linked into the firmware.
 * One good envelope, then each way mp_ota_check refuses a buffer. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../bin/mpota/crypto_host.c"
#include "../suite.c"
#include "../hash.c"
#include "../sign.c"
#include "../aead.c"
#include "../envelope.c"
#include "../ota.c"

static int fail(const char *what) {
	fprintf(stderr, "ota: %s\n", what ? what : "failed");
	return(1);
}

static int rnd(void *buf, unsigned int n) {
	FILE *f;
	size_t got;

	f = fopen("/dev/urandom", "rb");
	if(!f)
		return(-1);
	got = fread(buf, 1, n, f);
	fclose(f);
	return(got == n ? 0 : -1);
}

/* plaincap bytes must be wiped. Bytes past plaincap stay 0xa5. */
static int reject(const uint8_t *env, unsigned int envlen, const uint8_t *pub, const uint8_t *key, unsigned int plaincap, const char *expect) {
	uint8_t plain[64];
	const char *why = NULL;
	unsigned int i;

	if(plaincap > sizeof(plain))
		return(fail("plaincap"));
	memset(plain, 0xa5, sizeof(plain));
	if(mp_ota_check(env, envlen, pub, MP_OTA_SIGN_PUB, NULL, 0, key, MP_OTA_CIPHER_STORE, plain, plaincap, NULL, &why) == TRUE)
		return(fail(expect));
	if(!why || strcmp(why, expect) != 0) {
		fprintf(stderr, "ota: %s, got %s\n", expect, why ? why : "nothing");
		return(1);
	}
	for(i = 0; i < plaincap; i++) {
		if(plain[i]) {
			fprintf(stderr, "ota: %s left plaintext\n", expect);
			return(1);
		}
	}
	for(; i < sizeof(plain); i++) {
		if(plain[i] != 0xa5) {
			fprintf(stderr, "ota: %s wiped past plaincap\n", expect);
			return(1);
		}
	}
	return(0);
}

static uint8_t *copy_env(const uint8_t *env, unsigned int n, unsigned int extra) {
	uint8_t *p;

	p = (uint8_t *)malloc(n + extra);
	if(!p)
		return(NULL);
	memcpy(p, env, n);
	if(extra)
		memset(p + n, 0x5a, extra);
	return(p);
}

int main(void) {
	uint8_t seed[MP_OTA_SIGN_SEED];
	uint8_t priv[MP_OTA_SIGN_PRIV];
	uint8_t pub[MP_OTA_SIGN_PUB];
	uint8_t key[MP_OTA_CIPHER_STORE];
	uint8_t badkey[MP_OTA_CIPHER_STORE];
	uint8_t nonce[MP_OTA_NONCE_LEN];
	uint8_t nonce2[MP_OTA_NONCE_LEN];
	uint8_t msg[40];
	uint8_t plain[sizeof(msg)];
	uint8_t *env = NULL;
	uint8_t *bad = NULL;
	uint32_t total = 0;
	unsigned int envlen = 0;
	mp_ota_seal_in_t in;
	mp_ota_info_t info;
	const char *why = NULL;
	int rc = 1;

	memset(msg, 0x11, sizeof(msg));
	memcpy(msg, "miniPhi", 7);
	memset(&in, 0, sizeof(in));
	memset(&info, 0, sizeof(info));
	if(rnd(seed, sizeof(seed)) || rnd(key, sizeof(key)) || rnd(nonce, sizeof(nonce)) || rnd(nonce2, sizeof(nonce2))) {
		fail("random");
		goto out;
	}
	if(mp_ota_sign_keypair(seed, sizeof(seed), priv, pub) != TRUE) {
		fail("keypair");
		goto out;
	}
	if(mp_ota_sealed_size(sizeof(msg), &total) != TRUE) {
		fail("size");
		goto out;
	}
	env = (uint8_t *)malloc(total);
	if(!env) {
		fail("buffer");
		goto out;
	}
	in.payload = msg;
	in.payload_size = sizeof(msg);
	in.kind = MP_OTA_KIND_OPAQUE;
	in.sig_key_id = 2;
	in.cipher_key_id = 9;
	in.priv = priv;
	in.key = key;
	in.nonce = nonce;
	if(mp_ota_seal(&in, env, total, &envlen, &why) != TRUE || envlen != total) {
		fail(why ? why : "seal");
		goto out;
	}
	memset(plain, 0xa5, sizeof(plain));
	if(mp_ota_check(env, envlen, pub, sizeof(pub), NULL, 0, key, sizeof(key), plain, sizeof(plain), &info, &why) != TRUE) {
		fail(why ? why : "check");
		goto out;
	}
	if(info.kind != MP_OTA_KIND_OPAQUE || info.version != (uint32_t)MP_OTA_VERSION ||
			info.payload_size != sizeof(msg) || info.origin || info.entry ||
			info.sig_key_id != 2 || info.cipher_key_id != 9 ||
			memcmp(plain, msg, sizeof(msg)) != 0) {
		fail("plaintext");
		goto out;
	}

	bad = copy_env(env, envlen, 1);
	if(!bad) {
		fail("buffer");
		goto out;
	}
	bad[MP_OTA_HEADER_SIZE + MP_OTA_SIG_SIZE] ^= 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "digest"))
		goto out;
	memcpy(bad, env, envlen);
	bad[MP_OTA_HEADER_SIZE] ^= 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "signature"))
		goto out;
	memcpy(badkey, key, sizeof(key));
	badkey[0] ^= 0x01;
	if(reject(env, envlen, pub, badkey, sizeof(msg), "tag"))
		goto out;
	memcpy(bad, env, envlen);
	bad[MP_OTA_OFF_SIGN] ^= 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "suite"))
		goto out;
	memcpy(bad, env, envlen);
	bad[MP_OTA_OFF_VERSION] ^= 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "version"))
		goto out;
	memcpy(bad, env, envlen);
	bad[MP_OTA_OFF_MCU] ^= 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "mcu"))
		goto out;
	memcpy(bad, env, envlen);
	bad[MP_OTA_OFF_BOARD] ^= 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "board"))
		goto out;
	memcpy(bad, env, envlen);
	bad[MP_OTA_OFF_RESERVED] = 0x01;
	if(reject(bad, envlen, pub, key, sizeof(msg), "reserved"))
		goto out;
	if(reject(env, envlen - 1, pub, key, sizeof(msg), "truncated"))
		goto out;
	memcpy(bad, env, envlen);
	if(reject(bad, envlen + 1, pub, key, sizeof(msg), "trailing bytes"))
		goto out;
	memcpy(bad, env, envlen);
	if(reject(bad, envlen, pub, key, sizeof(msg) - 1, "buffer"))
		goto out;

	memset(&in, 0, sizeof(in));
	in.kind = MP_OTA_KIND_OPAQUE;
	in.priv = priv;
	in.key = key;
	in.nonce = nonce2;
	if(mp_ota_seal(&in, env, total, &envlen, &why) != TRUE || envlen != MP_OTA_HEADER_SIZE + MP_OTA_SIG_SIZE) {
		fail(why ? why : "empty seal");
		goto out;
	}
	plain[0] = 0xa5;
	if(mp_ota_check(env, envlen, pub, sizeof(pub), NULL, 0, key, sizeof(key), plain, 1, &info, &why) != TRUE) {
		fail(why ? why : "empty check");
		goto out;
	}
	if(info.kind != MP_OTA_KIND_OPAQUE || info.payload_size || plain[0] != 0xa5) {
		fail("empty plaintext");
		goto out;
	}

	memset(&in, 0, sizeof(in));
	in.payload = msg;
	in.payload_size = sizeof(msg);
	in.kind = MP_OTA_KIND_XIP;
	in.origin = 0x08040000u;
	in.entry = 0x08040101u;
	in.sig_key_id = 4;
	in.cipher_key_id = 5;
	in.priv = priv;
	in.key = key;
	in.nonce = nonce;
	if(mp_ota_sealed_size(sizeof(msg), &total) != TRUE) {
		fail("xip size");
		goto out;
	}
	if(mp_ota_seal(&in, bad, total, &envlen, &why) != TRUE || envlen != total) {
		fail(why ? why : "xip seal");
		goto out;
	}
	memset(plain, 0xa5, sizeof(plain));
	if(mp_ota_check(bad, envlen, pub, sizeof(pub), NULL, 0, key, sizeof(key), plain, sizeof(plain), &info, &why) != TRUE) {
		fail(why ? why : "xip check");
		goto out;
	}
	if(info.kind != MP_OTA_KIND_XIP || info.origin != 0x08040000u || info.entry != 0x08040101u ||
			info.sig_key_id != 4 || info.cipher_key_id != 5 ||
			memcmp(plain, msg, sizeof(msg)) != 0) {
		fail("xip plaintext");
		goto out;
	}
	rc = 0;
out:
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(priv, sizeof(priv));
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(badkey, sizeof(badkey));
	mp_crypto_wipe(nonce, sizeof(nonce));
	mp_crypto_wipe(nonce2, sizeof(nonce2));
	mp_crypto_wipe(plain, sizeof(plain));
	if(env)
		mp_crypto_wipe(env, total);
	if(bad)
		mp_crypto_wipe(bad, total + 1);
	free(env);
	free(bad);
	return(rc);
}
