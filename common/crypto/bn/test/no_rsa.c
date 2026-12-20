/* Host regression for 521-bit bignums in builds without RSA. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define MP_CRYPTO_BN_TEST

#include <mp.h>
#include "../../lock/lock.h"
#include "../../ct/ct.h"
#include "../bn.h"

#ifdef MP_CRYPTO_RSA_BITS
#error This test must exercise the no-RSA scratch sizes
#endif

#if MP_CRYPTO_BN_MAX < 17
#error 521-bit operands require at least 17 limbs
#endif

#include "../../lock/lock.c"
#include "../../ct/ct.c"
#include "../bn.c"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

int main(void) {
	enum { limbs = 17 };
	uint8_t bytes[66];
	uint32_t p[limbs], a[limbs], r[limbs], product[2 * limbs];
	uint32_t one[limbs] = { 1 };
	uint32_t two[limbs] = { 2 };
	uint32_t inverse[limbs] = { [limbs - 1] = 0x100u };
	uint32_t highest[2 * limbs] = { [2 * limbs - 1] = UINT32_C(0x80000000) };
	uint32_t residue[limbs] = { [1] = 0x2000u };
	mp_crypto_lock_t lock = mp_crypto_bn_enter();
	const char *failed = NULL;
	unsigned int i;

	/* p = 2^521 - 1; round-trip the canonical 66-byte encoding. */
	for(i = 0; i < limbs - 1u; i++)
		p[i] = UINT32_MAX;
	p[limbs - 1] = 0x1ffu;
	mp_crypto_bn_to_be(bytes, sizeof(bytes), p, limbs);
	mp_crypto_bn_from_be(r, limbs, bytes, sizeof(bytes));
	if(bytes[0] != 1 || mp_crypto_bn_cmp(r, p, limbs) != 0) {
		failed = "encoding";
		goto done;
	}

	mp_crypto_bn_sub(a, p, one, limbs);
	mp_crypto_bn_mul(product, a, a, limbs);
	mp_crypto_bn_mod(r, product, 2 * limbs, p, limbs);
	if(mp_crypto_bn_cmp(r, one, limbs) != 0) {
		failed = "521-bit multiply/reduce";
		goto done;
	}
	/* Exercise the last word of the wide scratch: 2^1087 = 2^45 mod p. */
	mp_crypto_bn_mod(r, highest, 2 * limbs, p, limbs);
	if(mp_crypto_bn_cmp(r, residue, limbs) != 0) {
		failed = "34-word reduction";
		goto done;
	}
	if(mp_crypto_bn_modinv(r, two, p, limbs) != TRUE ||
	   mp_crypto_bn_cmp(r, inverse, limbs) != 0)
		failed = "521-bit inverse";

done:
	mp_crypto_bn_clean();
	mp_crypto_bn_leave(lock);
	if(mp_crypto_bn_noslot) {
		fprintf(stderr, "bn: %u calls without a slot\n", mp_crypto_bn_noslot);
		return(1);
	}
	if(failed) {
		fprintf(stderr, "BN without RSA: %s failed\n", failed);
		return(1);
	}
	return(0);
}
