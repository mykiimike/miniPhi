/* cttaint-sca */
/* AES-CTR. The key and the plaintext are secret. The counter IV is public.
 * Ciphertext is published, so it is unpoisoned only after encrypt. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MODE
#define SUPPORT_COMMON_CRYPTO_MODE_CTR
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/mode.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"
#include "../../crypto/cipher/index.c"
#include "../../crypto/mode/ctr/ctr.c"

int main(void) {
	mp_crypto_cipher_t cipher;
	mp_crypto_ctr_t ctr;
	uint8_t key[16], iv[16], pt[40], ct[40], back[40];

	ct_set(key, sizeof(key), 0x11);
	ct_set(iv, sizeof(iv), 0x22);
	iv[15] = 0xff;
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(key, sizeof(key));
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_cipher_init(&cipher, "AES", key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_ctr_init(&ctr, &cipher, iv, sizeof(iv));
	ct_sink_byte = (uint8_t)mp_crypto_ctr_encrypt(&ctr, pt, sizeof(pt), ct);
	mp_crypto_ctr_free(&ctr);
	ct_public(ct, sizeof(ct));
	ct_sink_byte = (uint8_t)mp_crypto_ctr_init(&ctr, &cipher, iv, sizeof(iv));
	ct_sink_byte = (uint8_t)mp_crypto_ctr_decrypt(&ctr, ct, sizeof(ct), back);
	mp_crypto_ctr_free(&ctr);
	ct_public(back, sizeof(back));
	ct_use(back, sizeof(back));
	mp_crypto_cipher_free(&cipher);
	return(0);
}
