/* cttaint-sca */
/* ISAP-A-128a. Key and plaintext are secret; nonce and associated data
 * are public. Ciphertext and tag are public at the encryption boundary.
 * The decrypt output remains tainted and is consumed without branching. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MODE_ISAP
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "harness.h"

#include "../../crypto/permutation/ascon/asconp.c"
#include "../../crypto/mode/isap/isap.c"

int main(void) {
	uint8_t key[16], nonce[16], aad[8], pt[24], ct[24], tag[16], back[24];

	ct_set(key, sizeof(key), 0x11);
	ct_set(nonce, sizeof(nonce), 0x22);
	ct_set(aad, sizeof(aad), 0x33);
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(tag, sizeof(tag), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(key, sizeof(key));
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_isap_aead_encrypt(key, sizeof(key), nonce, sizeof(nonce),
		aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	ct_public(ct, sizeof(ct));
	ct_public(tag, sizeof(tag));
	mp_crypto_isap_aead_decrypt(key, sizeof(key), nonce, sizeof(nonce),
		aad, sizeof(aad), ct, sizeof(ct), tag, sizeof(tag), back);
	ct_use(back, sizeof(back));
	{
		uint8_t pt7[7], ct7[7], tag16[16], back7[7], bad[7];

		ct_set(pt7, sizeof(pt7), 0x55);
		ct_set(ct7, sizeof(ct7), 0);
		ct_set(tag16, sizeof(tag16), 0);
		ct_set(back7, sizeof(back7), 0);
		ct_set(bad, sizeof(bad), 0xa5);
		ct_poison(pt7, sizeof(pt7));
		ct_sink_byte = (uint8_t)mp_crypto_isap_aead_encrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), pt7, sizeof(pt7), ct7, tag16, sizeof(tag16));
		ct_public(ct7, sizeof(ct7));
		ct_public(tag16, sizeof(tag16));
		mp_crypto_isap_aead_decrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), ct7, sizeof(ct7), tag16, sizeof(tag16), back7);
		ct_use(back7, sizeof(back7));
		tag16[0] ^= 1u;
		mp_crypto_isap_aead_decrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), ct7, sizeof(ct7), tag16, sizeof(tag16), bad);
		ct_use(bad, sizeof(bad));
	}
	return(0);
}
