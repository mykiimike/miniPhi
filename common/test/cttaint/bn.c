/* Secret-taint of the bignum paths used on a secret: mul, mod, modexp,
 * inverse and gcd. The inverse modulus is public and odd, as in RSA
 * unblinding. Modexp's modulus parity is the public rejection bit. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define MP_CRYPTO_BN_TEST
#include <mp.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include "harness.h"

#include "../../crypto/lock/lock.c"
#include "../../crypto/bn/bn.c"

static void fill(uint32_t *a, int n, uint32_t v) {
	int i;

	for(i = 0; i < n; i++)
		a[i] = v ^ (0x01010101u * (uint32_t)i);
}

int main(void) {
	uint32_t a[8], b[8], m[8], one[8], prod[16], rem[8], exp[8];
	mp_crypto_lock_t key;
	int n = 8;

	key = mp_crypto_bn_enter();

	fill(a, n, 0x11111111u);
	fill(b, n, 0xA5A5A5A5u);
	fill(m, n, 0xFFFFFFFFu);
	fill(exp, n, 0x31415926u);
	m[0] |= 1u;
	a[0] |= 1u;
	b[0] |= 1u;
	ct_public(prod, sizeof(prod));
	ct_public(rem, sizeof(rem));
	ct_poison(a, sizeof(a));
	ct_poison(b, sizeof(b));
	mp_crypto_bn_mul(prod, a, b, n);
	ct_use(prod, (size_t)n * 2 * sizeof(uint32_t));

	ct_poison(m, sizeof(m));
	mp_crypto_bn_mod(rem, prod, n * 2, m, n);
	ct_use(rem, sizeof(rem));

	ct_poison(exp, sizeof(exp));
	ct_sink_byte = (uint8_t)mp_crypto_bn_modexp(rem, a, exp, n, m, n);
	ct_use(rem, sizeof(rem));
	ct_sink_byte = (uint8_t)mp_crypto_bn_modexp_blind(rem, a, exp, m, n, 0x9e3779b9u, 0x6a09e667u);
	ct_use(rem, sizeof(rem));

	/* Unblinding inverts a secret modulo the public modulus. 1 is coprime to any odd m. */
	memset(one, 0, sizeof(one));
	one[0] = 1;
	ct_public(m, sizeof(m));
	m[0] |= 1u;
	ct_public(one, sizeof(one));
	ct_poison(one, sizeof(one));
	ct_sink_byte = (uint8_t)mp_crypto_bn_modinv(rem, one, m, n);
	ct_use(rem, sizeof(rem));

	ct_poison(a, sizeof(a));
	ct_poison(b, sizeof(b));
	mp_crypto_bn_gcd(rem, a, b, n);
	ct_use(rem, sizeof(rem));
	mp_crypto_bn_leave(key);
	if(mp_crypto_bn_noslot) {
		fprintf(stderr, "bn: %u calls without a slot\n", mp_crypto_bn_noslot);
		return(1);
	}
	return(0);
}
