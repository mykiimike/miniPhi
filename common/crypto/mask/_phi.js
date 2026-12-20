export const phi = {
	kind: "module",
	name: "CRYPTO_MASK",
	label: "Masking",
	description: "First-order masking for side-channel protection (MP_CRYPTO_SCA, off by default). With the setting on, the modules that hold a long-term secret run their secret path on two shares: Boolean x = x0 ^ x1, or arithmetic x = x0 + x1 mod 2^k or mod q. This module carries the shared parts: the mask generator (32 bytes of entropy per operation from mp_crypto_rng_bytes, expanded with ChaCha8), the and gadget with a refreshed operand, Kogge-Stone addition and subtraction on Boolean shares (32 and 64 bits, one operand refreshed so the inputs may share a mask), conversions mod 2^k (a masked addition one way, Goubin the other), conversions mod q through a masked addition and a masked conditional subtraction, a zero test that unmasks one bit for public decisions and a zero mask that keeps it shared, a multi-word Boolean to integer conversion for scalars (x = x0 + x1 - 2^(bits+64), each share then reduced on its own), a Fisher-Yates shuffle of independent masked steps (MP_CRYPTO_SCA_SHUFFLE), a Boolean OR, a masked select and an equality mask (one operand refreshed before the share-wise xor), low-bit and sign-bit masks, and a nonzero mask built on the zero mask, a byte-buffer refresh that walks share 0 then share 1, a public multiply to a 64-bit share pair and a Barrett reduction by a public modulus (masked additions only, no widening multiply and no division), Boolean-to-arithmetic and arithmetic-to-Boolean conversion mod 2^64 (Goubin, and one masked addition) and a first-order DOM product of two arithmetic sharings mod 2^64 built from mp_ct_mul, mp_crypto_mask_gap() (four cleared registers between shares) and mp_crypto_mask_scrub() (a fresh mask word there instead), the masked Keccak-f[1600] sponge (SHAKE, SHA3) and masked SHA-1, SHA-256, SHA-384 and SHA-512. When no entropy is available a protected operation fails; it never falls back to the unmasked path. The setting needs the RNG module. The protection is first order in the value model and verified on the host only (simulated leakage, Welch t-test): a register or bus transition can still combine two shares on a given core, and no target has been measured. With the setting off the sources compile to nothing. Not a crypto class of its own.",
	sca: { status: "none", note: "the masking itself" },
	define: "SUPPORT_COMMON_CRYPTO_MASK",
	requires: ["CRYPTO_CT"],
	sources: ["mask.c", "keccak.c", "sha2.c"],
	headers: ["mask.h"],
	headerDir: "crypto",
	tests: ["test/mask.c", "test/corr.c", "test/keccak.c", "test/sha2.c"],
	tvla: ["test/tvla.c", "test/tvla_keccak.c", "test/tvla_sha2.c"],
	settings: [
		{ name: "MP_CRYPTO_SCA", label: "Side-channel masking", type: "bool", default: false },
		/* ML-KEM, FrodoKEM and HQC read it; a number so that #if sees 0 or 1. */
		{ name: "MP_CRYPTO_SCA_ENCAPS", label: "Masked KEM encapsulation (with masking)", type: "number", default: 0, min: 0, max: 1 },
		{ name: "MP_CRYPTO_SCA_SHUFFLE", label: "Shuffle independent masked operations (with masking)", type: "number", default: 1, min: 0, max: 1 },
		/* SLH-DSA and LMS read it: the secret chains on masked SHA-256, about 12x (SLH) and 130x (LMS) over masking alone on the host. */
		{ name: "MP_CRYPTO_SCA_HASHSIG", label: "Masked hash-signature chains (with masking)", type: "number", default: 0, min: 0, max: 1 },
	],
	ctlint: {},
}
