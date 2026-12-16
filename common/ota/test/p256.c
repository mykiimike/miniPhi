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

/* Host round trip of ECDSA P-256 and AES-128-GCM. A separate compile:
 * the suite is chosen before the crypto sources are included. */

#define MP_OTA_SIGN 2
#define MP_OTA_CIPHER 2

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
	fprintf(stderr, "ota p256: %s\n", what ? what : "failed");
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

static int zeroed(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i])
			return(0);
	return(1);
}

int main(void) {
	uint8_t seed[MP_OTA_SIGN_SEED];
	uint8_t priv[MP_OTA_SIGN_PRIV];
	uint8_t pub[MP_OTA_SIGN_PUB];
	uint8_t key[MP_OTA_CIPHER_STORE];
	uint8_t badkey[MP_OTA_CIPHER_STORE];
	uint8_t nonce[MP_OTA_NONCE_LEN];
	uint8_t msg[24];
	uint8_t plain[sizeof(msg)];
	uint8_t *env = NULL;
	uint32_t total = 0;
	unsigned int envlen = 0;
	mp_ota_seal_in_t in;
	mp_ota_info_t info;
	const char *why = NULL;
	int rc = 1;

	if(MP_OTA_SIGN != MP_OTA_SIGN_ECDSA_P256 || MP_OTA_CIPHER != MP_OTA_CIPHER_AES128_GCM)
		return(fail("suite"));
	memset(msg, 0x22, sizeof(msg));
	memcpy(msg, "p256", 4);
	memset(&in, 0, sizeof(in));
	if(rnd(seed, sizeof(seed)) || rnd(key, sizeof(key)) || rnd(nonce, sizeof(nonce)))
		return(fail("random"));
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
	if(memcmp(plain, msg, sizeof(msg)) != 0 || info.payload_size != sizeof(msg)) {
		fail("plaintext");
		goto out;
	}
	env[MP_OTA_HEADER_SIZE] ^= 0x01;
	memset(plain, 0xa5, sizeof(plain));
	why = NULL;
	if(mp_ota_check(env, envlen, pub, sizeof(pub), NULL, 0, key, sizeof(key), plain, sizeof(plain), NULL, &why) == TRUE ||
			!why || strcmp(why, "signature") != 0 || !zeroed(plain, sizeof(plain))) {
		fail(why ? why : "signature");
		goto out;
	}
	env[MP_OTA_HEADER_SIZE] ^= 0x01;
	memcpy(badkey, key, sizeof(key));
	badkey[0] ^= 0x01;
	memset(plain, 0xa5, sizeof(plain));
	why = NULL;
	if(mp_ota_check(env, envlen, pub, sizeof(pub), NULL, 0, badkey, sizeof(badkey), plain, sizeof(plain), NULL, &why) == TRUE ||
			!why || strcmp(why, "tag") != 0 || !zeroed(plain, sizeof(plain))) {
		fail(why ? why : "tag");
		goto out;
	}
	rc = 0;
out:
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(priv, sizeof(priv));
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(badkey, sizeof(badkey));
	mp_crypto_wipe(nonce, sizeof(nonce));
	mp_crypto_wipe(plain, sizeof(plain));
	if(env)
		mp_crypto_wipe(env, total);
	free(env);
	return(rc);
}
