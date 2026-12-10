export const phi = {
	kind: "module",
	name: "BN",
	label: "Bignum",
	description: "Fixed-width unsigned arithmetic for the signature algorithms. MP_CRYPTO_BN_MAX words of 32 bits: the RSA modulus when RSA is in the build, otherwise 512 bits. The scratch lives in the module. One operation at a time is mp_crypto_lock(); an interrupt must not enter, because the lock spins and raises the task ceiling. Limb products go through mp_ct_mul. mp_crypto_bn_cmp and mp_crypto_bn_is_zero return early and are for public values; mp_crypto_bn_cmp_ct, mp_crypto_bn_ge_ct and mp_crypto_bn_is_zero_ct read every word and are for secrets. mp_crypto_bn_modinv is the constant-iteration binary inverse for an odd modulus, and the boolean result is the return value. mp_crypto_bn_gcd is Stein's algorithm for two secret inputs, even or odd: a fixed scan removes the common power of two, then 3*n*32 steps. Montgomery's final reduction is a masked subtract. mp_crypto_bn_modexp_blind adds a 64-bit multiple of (m-1) to the exponent and scans every bit of that fixed width (len(m)+64 bits); RSA uses it for the CRT exponents when MP_CRYPTO_SCA is on. Not a crypto class of its own.",
	sca: { status: "none", note: "arithmetic only, no long-term secret. mp_crypto_bn_modexp_blind scans a fixed-width blinded exponent for RSA; the low words of that accumulator are host leakage probes. ECDSA blinds its own operands." },
	define: "SUPPORT_COMMON_CRYPTO_BN",
	requires: ["LOCK", "CT"],
	sources: ["bn.c"],
	headers: ["bn.h"],
	tests: ["test/bn.c"],
	headerDir: "crypto",
	ctlint: {
		exempt: [],
	},
}
