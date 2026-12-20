export const phi = {
	kind: "module",
	name: "CRYPTO_MODE_CTR",
	label: "CTR",
	group: ["crypto", "mode"],
	pqc: false,
	description: "Counter mode, a stream over a block cipher. The IV is the initial 128-bit counter, incremented big-endian. Encryption and decryption are the same operation: mp_crypto_ctr_encrypt() and mp_crypto_ctr_decrypt() after mp_crypto_ctr_init(). There is no tag and no associated data. Wraps a cipher the caller started with mp_crypto_cipher_init(). Constant time with respect to the key: the cipher does that, the mode only XORs, copies and increments. With MP_CRYPTO_SCA each counter block is a masked AES encryption and the keystream is unmasked before the XOR into the data. Init fails when the mask generator has no entropy.",
	specs: {
		standard: ["NIST SP 800-38A", "ECCG ACM v2"],
		lengths: { iv: "16" },
		random: "nonce",
	},
	sca: { status: "masked", note: "Each counter block is a masked AES encryption. The keystream is unmasked at the output and XORed into the data. The counter itself is public. Init fails closed without entropy. First order." },
	define: "SUPPORT_COMMON_CRYPTO_MODE_CTR",
	requires: ["CRYPTO_MODE", "CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["ctr.c"],
	headerDir: "crypto",
	settings: [
		{ name: "MP_CRYPTO_CTR_RAM", label: "RAM", type: "number", unit: "bytes", default: 64, min: 32, max: 512, ram: true },
	],
	tests: ["test/vec.c", "test/b192.c", "test/b256.c"],
	tvla: ["test/tvla.c"],
	ctlint: {},
}
