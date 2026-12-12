/* cttaint-sca */
/* GCM/GHASH over software AES-128. The key is secret. IV, AAD and plaintext
 * are public. Ciphertext and tag are published, so they are unpoisoned only
 * after seal returns. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MODE
#define SUPPORT_COMMON_CRYPTO_MODE_GCM
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mode.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"
#include "../../crypto/cipher/index.c"
#include "../../crypto/mode/gcm/gcm.c"
#include "../../crypto/mode/index.c"

int main(void) {
	mp_crypto_cipher_t cipher;
	uint8_t key[16], iv[12], aad[7], pt[32], ct[32], tag[16];

	ct_set(key, sizeof(key), 0x11);
	ct_set(iv, sizeof(iv), 0x22);
	ct_set(aad, sizeof(aad), 0x33);
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(tag, sizeof(tag), 0);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_cipher_init(&cipher, "AES", key, sizeof(key));
	mp_crypto_gcm_seal(&cipher, iv, sizeof(iv), aad, sizeof(aad), pt, sizeof(pt), ct, tag);
	ct_public(ct, sizeof(ct));
	ct_public(tag, sizeof(tag));
	ct_use(ct, sizeof(ct));
	ct_use(tag, sizeof(tag));
	mp_crypto_cipher_free(&cipher);
	return(0);
}
