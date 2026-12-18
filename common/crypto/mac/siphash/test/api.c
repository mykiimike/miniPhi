/* Host test of SipHash through the generic MAC API. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_MAC
#define SUPPORT_COMMON_CRYPTO_MAC_SIPHASH
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_SELFTEST_SIPHASH
#include <mp.h>
#include <crypto/siphash.h>
#include <crypto/mac.h>
#include <crypto/selftest.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static unsigned long mp_clock_us(void) {
	return(0);
}

#include "../siphash.c"
#include "../../index.c"
#include "../../../selftest/mac/siphash.c"
#include "../../../selftest/index.c"
#include "vectors.h"

static int fail(const char *what) {
	fprintf(stderr, "siphash dispatcher: %s\n", what);
	return(1);
}

int main(void) {
	mp_crypto_mac_t mac;
	uint8_t key[MP_CRYPTO_SIPHASH_KEY], msg[9], tag[MP_CRYPTO_SIPHASH_SIZE + 1], held[sizeof(tag)];
	unsigned int i;

	for(i = 0; i < sizeof(key); i++)
		key[i] = (uint8_t)i;
	for(i = 0; i < sizeof(msg); i++)
		msg[i] = (uint8_t)i;
	memset(held, 0xa5, sizeof(held));
	memcpy(tag, held, sizeof(tag));

	if(mp_crypto_selftest("SIPHASH") != YES)
		return(fail("firmware self-test"));

	if(mp_crypto_mac_init(&mac, "SipHash", key, sizeof(key)) != TRUE ||
		mp_crypto_mac_size(&mac) != MP_CRYPTO_SIPHASH_SIZE)
		return(fail("init"));
	mp_crypto_mac_update(&mac, msg, 3);
	mp_crypto_mac_update(&mac, msg + 3, sizeof(msg) - 3);
	if(mp_crypto_mac_final(&mac, (uint8_t *)&mac.ctx) != 0 ||
		mp_crypto_mac_size(&mac) != MP_CRYPTO_SIPHASH_SIZE)
		return(fail("overlap final"));
	if(mp_crypto_mac_final(&mac, tag) != MP_CRYPTO_SIPHASH_SIZE ||
		mp_crypto_mac_equal(tag, sip_ref[sizeof(msg)], MP_CRYPTO_SIPHASH_SIZE) != YES ||
		tag[MP_CRYPTO_SIPHASH_SIZE] != held[MP_CRYPTO_SIPHASH_SIZE] ||
		mp_crypto_mac_size(&mac) || mp_crypto_mac_final(&mac, tag))
		return(fail("final"));

	if(mp_crypto_mac_init(&mac, "SIPHASH", key, sizeof(key) - 1) != FALSE ||
		mp_crypto_mac_init(&mac, "SIPHASH", NULL, sizeof(key)) != FALSE ||
		mp_crypto_mac_init(&mac, "SIPHASH-other", key, sizeof(key)) != FALSE ||
		mp_crypto_mac_size(&mac) != 0)
		return(fail("invalid key or name"));

	memcpy(tag, held, sizeof(tag));
	if(mp_crypto_mac_init(&mac, "SIPHASH", key, sizeof(key)) != TRUE)
		return(fail("init for rejected update"));
	mp_crypto_mac_update(&mac, msg, 3);
	mp_crypto_mac_update(&mac, NULL, 1);
	if(mp_crypto_mac_size(&mac) || mp_crypto_mac_final(&mac, tag) ||
		memcmp(tag, held, sizeof(tag)) != 0)
		return(fail("rejected update authenticated a prefix"));

#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	if(mp_crypto_mac_init(&mac, "SIPHASH", key, sizeof(key)) != FALSE ||
		mp_crypto_mac_size(&mac) || mp_crypto_mac_final(&mac, tag))
		return(fail("init without entropy"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_mac_init(&mac, "SIPHASH", key, sizeof(key)) != TRUE)
		return(fail("init after entropy recovered"));
	mp_crypto_mac_update(&mac, msg, 3);
	test_mask_entropy_fail = 1;
	mp_crypto_mac_update(&mac, msg + 3, sizeof(msg) - 3);
	test_mask_entropy_fail = 0;
	if(mp_crypto_mac_size(&mac) || mp_crypto_mac_final(&mac, tag) ||
		memcmp(tag, held, sizeof(tag)) != 0)
		return(fail("update without entropy"));
	if(mp_crypto_mac_init(&mac, "SIPHASH", key, sizeof(key)) != TRUE)
		return(fail("init for final without entropy"));
	mp_crypto_mac_update(&mac, msg, sizeof(msg));
	test_mask_entropy_fail = 1;
	if(mp_crypto_mac_final(&mac, tag) || mp_crypto_mac_size(&mac) ||
		memcmp(tag, held, sizeof(tag)) != 0)
		return(fail("final without entropy"));
#endif
	return(0);
}
