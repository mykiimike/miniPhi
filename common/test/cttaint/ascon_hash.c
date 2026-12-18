/* cttaint-sca */
/* Ascon-Hash256, Ascon-XOF128 and Ascon-CXOF128. Under MP_CRYPTO_SCA the
 * message and the customization string are secret. The digest is unpoisoned
 * after the secret call. The clear build hashes a public message. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_HASH_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "harness.h"

#include "../../crypto/permutation/ascon/asconp.c"
#include "../../crypto/hash/ascon/ascon_hash.c"

int main(void) {
	uint8_t msg[16], z[4], out[32];

	ct_set(msg, sizeof(msg), 0x11);
	ct_set(z, sizeof(z), 0x22);
	ct_set(out, sizeof(out), 0);
#ifdef MP_CRYPTO_SCA
	ct_poison(msg, sizeof(msg));
	ct_sink_byte = (uint8_t)mp_crypto_ascon_hash256_secret(msg, sizeof(msg), out);
	ct_public(out, sizeof(out));
	ct_use(out, sizeof(out));
	ct_poison(msg, sizeof(msg));
	ct_sink_byte = (uint8_t)mp_crypto_ascon_xof128_secret(msg, sizeof(msg), out, sizeof(out));
	ct_public(out, sizeof(out));
	ct_use(out, sizeof(out));
	ct_poison(z, sizeof(z));
	ct_poison(msg, sizeof(msg));
	ct_sink_byte = (uint8_t)mp_crypto_ascon_cxof128_secret(z, sizeof(z), msg, sizeof(msg), out, sizeof(out));
	ct_public(out, sizeof(out));
	ct_use(out, sizeof(out));
#else
	ct_sink_byte = (uint8_t)mp_crypto_ascon_hash256(msg, sizeof(msg), out);
	ct_use(out, sizeof(out));
#endif
	return(0);
}
