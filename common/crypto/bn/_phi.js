export const phi = {
	kind: "module",
	name: "CRYPTO_BN",
	label: "Bignum",
	description: "Fixed-width unsigned arithmetic for the signature algorithms. MP_CRYPTO_BN_MAX words of 32 bits: the RSA modulus when RSA is in the build, otherwise 17 words to cover a 521-bit operand. The scratch lives in the module, one copy per slot. A caller takes its copy with mp_crypto_bn_enter() and gives it back with mp_crypto_bn_leave(); the arithmetic calls do not take it. An interrupt must not enter, because the pool spins and raises the task ceiling. Limb products go through mp_ct_mul. mp_crypto_bn_cmp and mp_crypto_bn_is_zero return early and are for public values; mp_crypto_bn_cmp_ct, mp_crypto_bn_ge_ct and mp_crypto_bn_is_zero_ct read every word and are for secrets. mp_crypto_bn_modinv is the constant-iteration binary inverse for an odd modulus, and the boolean result is the return value. mp_crypto_bn_gcd is Stein's algorithm for two secret inputs, even or odd: a fixed scan removes the common power of two, then 3*n*32 steps. Montgomery's final reduction is a masked subtract. mp_crypto_bn_modexp_blind adds a 64-bit multiple of (m-1) to the exponent and scans every bit of that fixed width (len(m)+64 bits); RSA uses it for the CRT exponents when MP_CRYPTO_SCA is on. Not a crypto class of its own.",
	sca: { status: "none", note: "arithmetic only, no long-term secret. mp_crypto_bn_modexp_blind scans a fixed-width blinded exponent for RSA; the low words of that accumulator are host leakage probes. ECDSA blinds its own operands." },
	define: "SUPPORT_COMMON_CRYPTO_BN",
	requires: ["CRYPTO_LOCK", "CRYPTO_CT"],
	sources: ["bn.c"],
	headers: ["bn.h"],
	tests: ["test/bn.c", "test/no_rsa.c", "test/smp.c"],
	settings: [
		{
			name: "MP_CRYPTO_BN_SLOTS",
			label: "bignum scratch copies: callers on different cores that compute at once",
			description: "Each copy is the whole bignum scratch. One keeps every bignum caller in turn; a caller never fails for lack of a copy, it waits for one",
			type: "number",
			default: 1,
			min: 1,
			max: 4,
		},
	],
	headerDir: "crypto",
	ctlint: {
		exempt: [],
	},
}
