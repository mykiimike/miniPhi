export const phi = {
	kind: "module",
	name: "RSA",
	label: "RSA",
	group: ["crypto", "sign"],
	pqc: false,
	description: "RSA signatures, PKCS#1 v1.5 with SHA-256. MP_CRYPTO_RSA_BITS is the modulus, at least 3072 and a multiple of 64; the two primes are half of that and the exponent is 65537. The public key is the modulus and the exponent, the private key is the CRT form and the signature is the modulus size. Signing is the CRT. The signature is then raised to the public exponent and compared with the encoded message; a mismatch wipes the output and returns 0. That check is not optional: one faulty half of the CRT reveals the factors. MP_CRYPTO_RSA_BLINDING (default on) blinds the base, m' = m * r^e mod n, and multiplies the result by r^{-1}. The random r comes from mp_crypto_rng_bytes. Clearing that setting signs the message representative itself. The CRT exponents are blinded on every private call, whether or not the base is. The stored d is d mod lambda(n) and is not the exponent that runs. Signing uses dp = d mod (p-1) and dq = d mod (q-1), replaced on each call by dp + m1*(p-1) and dq + m2*(q-1). m1 and m2 are fresh values in [2^32, 2^64), scanned at a fixed width of len(p)+64 bits, so each half costs 64 extra bits (about 4% at 3072, about 3% at 4096) on top of base blinding when that is on. Without MP_CRYPTO_SCA the masks come from mp_crypto_rng_bytes. A failed draw refuses the signature and writes nothing, the same as a failed base-blind draw, including when MP_CRYPTO_RSA_BLINDING is off. With MP_CRYPTO_SCA, base blinding stays on whatever that setting says, and r and the masks come from one mask generator; if mp_crypto_mask_start fails the signature is refused. The key bytes do not change. Generated primes satisfy p = q = 3 (mod 4), so the 2-valuation of p-1 and of q-1 is 1 and a multiple of (p-1) hides every bit of dp except the lowest. Existing keys are not rewritten; a higher 2-valuation still exposes those bits of dp, because every congruent exponent shares them. Key generation is one-time and is not blinded. Verification and the fuse path are unchanged. Key generation follows the FIPS 186-5 appendix A.1.3 checks (top two bits of each prime, |p-q| > 2^(nlen/2-100), d > 2^(nlen/2), gcd(e, p-1) = gcd(e, q-1) = 1) and Table B.1 for the Miller-Rabin rounds (4 rounds for a 1536-bit or 2048-bit prime, the column for 2^{-128} and 2^{-144}). gcd(e, p-1) = 1 is (p-1) mod 65537 != 0, a fixed fold, because e is prime. Trial division and Miller-Rabin return early on a composite; that timing is a discarded candidate. lambda(n) is mp_crypto_bn_gcd of p-1 and q-1, a fixed step count for the prime width. d = e^{-1} mod lambda(n) divides by the public exponent. q^{-1} mod p is Fermat's exponentiation at a fixed width. Prime bytes are drawn from mp_crypto_rng_bytes and mixed with the caller seed; no RNG means no key and no private operation. mp_crypto_rsa_sign_fuse() signs with a wrapped 3072-bit private key and an eFuse slot of role MP_CRYPTO_FUSE_DS. Key generation is slow on this class of CPU. One operation at a time.",
	sca: { status: "blinded", note: "Exponent blinding of dp and dq is mandatory in every build. Base blinding is mandatory under MP_CRYPTO_SCA and follows MP_CRYPTO_RSA_BLINDING otherwise. The stored d is d mod lambda(n) and is not exponentiated. Each private call uses dp' = dp + m1*(p-1) and dq' = dq + m2*(q-1) with fresh m1, m2 in [2^32, 2^64), scanned at len(p)+64 bits. Under MP_CRYPTO_SCA the masks and r come from one mask generator; otherwise from mp_crypto_rng_bytes. A failed draw refuses the signature. Garner recombines residues already multiplied by the secret base blind r when base blinding is on. The s^e check stays. Generated primes are 3 (mod 4), so v2(p-1) = 1 and the multiple of (p-1) hides every bit of dp except the lowest. Residual: that check and the multiply by r^{-1} see the unblinded signature, which is the public output; an existing key with v2(p-1) > 1 still exposes those bits of dp, because every exponent congruent to dp modulo (p-1) shares them and a second exponentiation cancelling an additive tweak would reveal the tweak; key generation's gcd is fixed-iteration and one-time; the fuse path is the accelerator and is unchanged." },
	specs: {
		standard: ["RFC 8017", "FIPS 186-5", "ECCG ACM v2"],
		security: "128 bit",
		lengths: { seed: "32" },
		random: "blinding",
	},
	define: "SUPPORT_COMMON_CRYPTO_SIGN_RSA",
	sources: ["rsa.c"],
	headers: ["rsa.h"],
	headerDir: "crypto",
	requires: ["SHA256", "HMAC_DRBG", "BN", "LOCK", "CT", "MASK"],
	tests: ["test/key.c", "test/sig3072.c", "test/sig4096.c"],
	settings: [
		{ name: "MP_CRYPTO_RSA_BITS", label: "Modulus", type: "number", unit: "bits", default: 3072, min: 3072, max: 4096 },
		{ name: "MP_CRYPTO_RSA_BLINDING", label: "Base blinding", type: "bool", default: true },
	],
	ctlint: {
		exempt: [],
	},
}
