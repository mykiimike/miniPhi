/* cttaint-sca */
/* Software Twofish-128/192/256 encrypt and decrypt. The key is secret.
 * The block and the ciphertext are public: ciphertext is unpoisoned before
 * decrypt. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH
#define MP_CRYPTO_TWOFISH_BITS 128
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../../crypto/cipher/twofish/twofish.h"
#include "harness.h"

#include "../../crypto/cipher/twofish/twofish.c"

static void one(const uint8_t *key, unsigned int keylen) {
	mp_crypto_twofish_t ctx;
	uint8_t k[32], block[16], ct[16], pt[16];

	ct_set(k, keylen, 0);
	memcpy(k, key, keylen);
	ct_set(block, sizeof(block), 0x5a);
	ct_set(ct, sizeof(ct), 0);
	ct_set(pt, sizeof(pt), 0);
	ct_poison(k, keylen);
	/* Length check is public. Do not branch on the return: the schedule may taint it. */
	ct_sink_byte = (uint8_t)mp_crypto_twofish_init(&ctx, k, keylen);
	ct_sink_byte = (uint8_t)mp_crypto_twofish_update_block(&ctx, block, sizeof(block), ct);
	ct_public(ct, sizeof(ct));
	ct_sink_byte = (uint8_t)mp_crypto_twofish_update_block_inv(&ctx, ct, sizeof(ct), pt);
	ct_public(pt, sizeof(pt));
	ct_use(pt, sizeof(pt));
	mp_crypto_twofish_free(&ctx);
	ct_use(k, keylen);
}

int main(void) {
	static const uint8_t k128[16] = {
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10
	};
	static const uint8_t k192[24] = {
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
		0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77
	};
	static const uint8_t k256[32] = {
		0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
		0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
	};

	one(k128, 16);
	one(k192, 24);
	one(k256, 32);
	return(0);
}
