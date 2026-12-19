/* miniPhi - RTOS, GPL-3.0-or-later */
#include <mp.h>

#if defined(MP_CRYPTO_SELFTEST_MAYO) && defined(SUPPORT_COMMON_CRYPTO_SIGN_MAYO)

#include <crypto/mayo.h>
#include <crypto/selftest.h>
#include "../../sign/mayo/kat.h"

mp_bool_t mp_crypto_selftest_mayo(void) {
	uint8_t bad[MP_CRYPTO_MAYO_SIG_SIZE];

	if(mp_crypto_mayo_verify(kat_pk, kat_msg, KAT_MSG_LEN, kat_sig, MP_CRYPTO_MAYO_SIG_SIZE) != YES)
		return(NO);
	memcpy(bad, kat_sig, sizeof(bad));
	bad[0] ^= 1;
	if(mp_crypto_mayo_verify(kat_pk, kat_msg, KAT_MSG_LEN, bad, sizeof(bad)) != NO)
		return(NO);
	return(YES);
}

#endif
