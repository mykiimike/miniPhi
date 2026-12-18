/* cttaint-sca */
/* Ascon-AEAD128. Key and plaintext are secret; nonce and associated data
 * are public. Ciphertext and tag are public at the encryption boundary.
 * The decrypt output remains tainted and is consumed without branching.
 * Nonce masking poisons the second key as well. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_MODE_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "harness.h"

#include "../../crypto/permutation/ascon/asconp.c"
#include "../../crypto/mode/ascon/ascon_aead.c"

int main(void) {
	uint8_t key[16], nmask[16], nonce[16], aad[8], pt[40], ct[40], tag[16], back[40];

	ct_set(key, sizeof(key), 0x11);
	ct_set(nmask, sizeof(nmask), 0xa0);
	ct_set(nonce, sizeof(nonce), 0x22);
	ct_set(aad, sizeof(aad), 0x33);
	ct_set(pt, sizeof(pt), 0x44);
	ct_set(ct, sizeof(ct), 0);
	ct_set(tag, sizeof(tag), 0);
	ct_set(back, sizeof(back), 0);
	ct_poison(key, sizeof(key));
	ct_poison(pt, sizeof(pt));
	ct_sink_byte = (uint8_t)mp_crypto_ascon_aead128_encrypt(key, sizeof(key), nonce, sizeof(nonce),
		aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	ct_public(ct, sizeof(ct));
	ct_public(tag, sizeof(tag));
	mp_crypto_ascon_aead128_decrypt(key, sizeof(key), nonce, sizeof(nonce),
		aad, sizeof(aad), ct, sizeof(ct), tag, sizeof(tag), back);
	ct_use(back, sizeof(back));
	ct_poison(nmask, sizeof(nmask));
	ct_sink_byte = (uint8_t)mp_crypto_ascon_aead128_nmask_encrypt(key, sizeof(key), nmask, sizeof(nmask),
		nonce, sizeof(nonce), aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	ct_public(ct, sizeof(ct));
	ct_public(tag, sizeof(tag));
	mp_crypto_ascon_aead128_nmask_decrypt(key, sizeof(key), nmask, sizeof(nmask),
		nonce, sizeof(nonce), aad, sizeof(aad), ct, sizeof(ct), tag, sizeof(tag), back);
	ct_use(back, sizeof(back));
	{
		uint8_t pt7[7], ct7[7], tag5[5], back7[7], pt17[17], ct17[17], tag9[9], bad[7];

		ct_set(pt7, sizeof(pt7), 0x55);
		ct_set(ct7, sizeof(ct7), 0);
		ct_set(tag5, sizeof(tag5), 0);
		ct_set(back7, sizeof(back7), 0);
		ct_set(pt17, sizeof(pt17), 0x66);
		ct_set(ct17, sizeof(ct17), 0);
		ct_set(tag9, sizeof(tag9), 0);
		ct_set(bad, sizeof(bad), 0xa5);
		ct_poison(pt7, sizeof(pt7));
		ct_poison(pt17, sizeof(pt17));
		ct_sink_byte = (uint8_t)mp_crypto_ascon_aead128_encrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), pt7, sizeof(pt7), ct7, tag5, sizeof(tag5));
		ct_public(ct7, sizeof(ct7));
		ct_public(tag5, sizeof(tag5));
		mp_crypto_ascon_aead128_decrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), ct7, sizeof(ct7), tag5, sizeof(tag5), back7);
		ct_use(back7, sizeof(back7));
		tag5[0] ^= 1u;
		mp_crypto_ascon_aead128_decrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), ct7, sizeof(ct7), tag5, sizeof(tag5), bad);
		ct_use(bad, sizeof(bad));
		ct_sink_byte = (uint8_t)mp_crypto_ascon_aead128_encrypt(key, sizeof(key), nonce, sizeof(nonce),
			aad, sizeof(aad), pt17, sizeof(pt17), ct17, tag9, sizeof(tag9));
		ct_public(ct17, sizeof(ct17));
		ct_public(tag9, sizeof(tag9));
		ct_sink_byte = (uint8_t)mp_crypto_ascon_aead128_nmask_encrypt(key, sizeof(key), nmask, sizeof(nmask),
			nonce, sizeof(nonce), aad, sizeof(aad), pt7, sizeof(pt7), ct7, tag5, 4);
		ct_public(ct7, sizeof(ct7));
		ct_public(tag5, 4);
	}
	return(0);
}
