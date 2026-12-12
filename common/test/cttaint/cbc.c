/* cttaint-sca */
/* AES-CBC encrypt and decrypt. The key and the plaintext are secret. The
 * IV is public. Ciphertext is published, so it is unpoisoned only after
 * encrypt, before decrypt. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MODE
#define SUPPORT_COMMON_CRYPTO_MODE_CBC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mode.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"
#include "../../crypto/cipher/index.c"
#include "../../crypto/mode/cbc/cbc.c"

static void blocks(mp_crypto_cipher_t *cipher, const uint8_t *iv) {
	mp_crypto_cbc_t cbc;
	uint8_t pt[32], ct[32], back[32];

	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_cbc_encrypt_init(&cbc, cipher, iv, 16);
	ct_sink_byte = (uint8_t)mp_crypto_cbc_encrypt(&cbc, pt, sizeof(pt), ct);
	mp_crypto_cbc_free(&cbc);
	ct_public(ct, sizeof(ct));
	ct_sink_byte = (uint8_t)mp_crypto_cbc_decrypt_init(&cbc, cipher, iv, 16);
	ct_sink_byte = (uint8_t)mp_crypto_cbc_decrypt(&cbc, ct, sizeof(ct), back);
	mp_crypto_cbc_free(&cbc);
	ct_public(back, sizeof(back));
	ct_use(back, sizeof(back));
}

/* A partial block is buffered and wiped, never emitted. */
static void tail(mp_crypto_cipher_t *cipher, const uint8_t *iv) {
	mp_crypto_cbc_t cbc;
	uint8_t pt[20], ct[20];

	ct_set(pt, sizeof(pt), 0x55);
	ct_set(ct, sizeof(ct), 0);
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_cbc_encrypt_init(&cbc, cipher, iv, 16);
	ct_sink_byte = (uint8_t)mp_crypto_cbc_encrypt(&cbc, pt, sizeof(pt), ct);
	mp_crypto_cbc_free(&cbc);
	ct_public(ct, 16);
	ct_use(ct, 16);
}

int main(void) {
	mp_crypto_cipher_t cipher;
	uint8_t key[16], iv[16];

	ct_set(key, sizeof(key), 0x11);
	ct_set(iv, sizeof(iv), 0x22);
	ct_poison(key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_cipher_init(&cipher, "AES", key, sizeof(key));
	blocks(&cipher, iv);
	tail(&cipher, iv);
	mp_crypto_cipher_free(&cipher);
	return(0);
}
