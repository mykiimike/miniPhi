/* cttaint-sca */
/* AES-CCM seal and open. The key and the plaintext are secret. The nonce
 * and the AAD are public. Ciphertext and tag are published, so they are
 * unpoisoned only after seal, before open checks the tag. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 128
#define SUPPORT_COMMON_CRYPTO_MODE_CCM
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/aes.h>
#include <crypto/cipher.h>
#include <crypto/ccm.h>
#include "harness.h"

#include "../../crypto/cipher/aes/aes.c"
#include "../../crypto/cipher/index.c"
#include "../../crypto/mode/ccm/ccm.c"

int main(void) {
	mp_crypto_cipher_t cipher;
	uint8_t key[16], nonce[13], aad[8], pt[20], ct[20], tag[16], back[20];

	ct_set(key, sizeof(key), 0x11);
	ct_set(nonce, sizeof(nonce), 0x22);
	ct_set(aad, sizeof(aad), 0x33);
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(tag, sizeof(tag), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(key, sizeof(key));
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_cipher_init(&cipher, "AES", key, sizeof(key));
	ct_sink_byte = (uint8_t)mp_crypto_ccm_seal(&cipher, nonce, sizeof(nonce),
		aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	ct_public(ct, sizeof(ct));
	ct_public(tag, sizeof(tag));
	ct_sink_byte = (uint8_t)mp_crypto_ccm_open(&cipher, nonce, sizeof(nonce),
		aad, sizeof(aad), ct, sizeof(ct), tag, sizeof(tag), back);
	ct_public(back, sizeof(back));
	ct_use(back, sizeof(back));
	mp_crypto_cipher_free(&cipher);
	return(0);
}
