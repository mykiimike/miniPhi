/* mp_ct_* and mp_crypto_wipe. Secrets are the operands. Results are not branched on. */

#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/ct.h>
#include "harness.h"

static volatile uint32_t ct_word;
static volatile uint64_t ct_wide;

int main(void) {
	uint32_t a = 0x12345678u;
	uint32_t b = 0x9abcdef0u;
	uint8_t x[32], y[32], z[32];
	uint32_t bit;

	ct_set(x, sizeof(x), 0x11);
	ct_set(y, sizeof(y), 0x22);
	ct_set(z, sizeof(z), 0x33);
	ct_poison(&a, sizeof(a));
	ct_poison(&b, sizeof(b));
	ct_poison(x, sizeof(x));
	bit = a;

	ct_word = mp_ct_barrier(a);
	ct_word = mp_ct_mask(bit);
	ct_word = mp_ct_is_zero(a);
	ct_word = mp_ct_neq(a, b);
	ct_word = mp_ct_eq(a, b);
	ct_word = mp_ct_lt(a, b);
	ct_word = mp_ct_ge(a, b);
	ct_word = mp_ct_select(mp_ct_mask(bit), a, b);
	mp_ct_cmov(z, x, sizeof(z), bit);
	ct_word = mp_ct_memneq(x, y, sizeof(x));
	ct_wide = mp_ct_mul(a, b);
	ct_wide = (uint64_t)mp_ct_muls((int32_t)a, (int32_t)b);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(z, sizeof(z));
	ct_use(y, sizeof(y));
	return(0);
}
