export const phi = {
	kind: "module",
	name: "CRYPTO_MODE_GCM",
	label: "GCM",
	group: ["crypto", "mode"],
	pqc: false,
	description: "Galois/Counter Mode, an AEAD over a 128-bit block cipher. The IV is 12 bytes (J0 = IV || 0x00000001) and a (key, IV) pair must never be repeated; the caller supplies it (mp_crypto_rng_bytes when the build has the RNG). Streaming encrypts. Decryption is mp_crypto_gcm_open(), which GHASHes the ciphertext and compares the tag before writing plaintext. Plaintext above 2^36-32 bytes, or AAD whose bit length does not fit in 64 bits, is refused. GHASH is a 32-bit carryless multiply with no secret-indexed table. With MP_CRYPTO_SCA the hash key H and the running GHASH value stay two Boolean shares, held beside the AES context. The field multiply is an ISW product: four multiplications, the cross terms blinded by a fresh mask word. The tag is unmasked at the end. E_K(J0) and each counter block are masked AES. Seal and open fail when the mask generator has no entropy. A streaming final that cannot draw entropy returns 0, the same count as an empty message.",
	specs: {
		standard: ["NIST SP 800-38D", "ECCG ACM v2"],
		lengths: { iv: "12", tag: "16" },
		random: "nonce",
	},
	sca: { status: "masked", note: "H = E_K(0) and the running GHASH value Y are two Boolean shares. GF(2^128) multiplication of two shared operands is ISW: the four products, with the cross terms blinded by mp_crypto_mask_fill. Public blocks are XORed into one share of Y. The tag is unmasked at the end. E_K(J0) is a masked block. CTR keystream is unmasked before the XOR into the payload. Fails closed without entropy on seal and open. First order." },
	define: "SUPPORT_COMMON_CRYPTO_MODE_GCM",
	requires: ["CRYPTO_MODE", "CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["gcm.c"],
	headerDir: "crypto",
	settings: [
		{ name: "MP_CRYPTO_GCM_RAM", label: "RAM", type: "number", unit: "bytes", default: 256, min: 128, max: 2048, ram: true },
	],
	tests: ["test/vec.c", "test/b192.c", "test/b256.c"],
	tvla: ["test/tvla.c"],
	ctlint: {},
}
