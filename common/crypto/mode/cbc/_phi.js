export const phi = {
	kind: "module",
	name: "CRYPTO_MODE_CBC",
	label: "CBC",
	group: ["crypto", "mode"],
	pqc: false,
	description: "Cipher block chaining mode, raw (no padding): the caller feeds block-aligned data and handles padding on top. Wraps a cipher the caller started with mp_crypto_cipher_init(). Encryption is mp_crypto_cbc_encrypt() after mp_crypto_cbc_encrypt_init(); decryption is mp_crypto_cbc_decrypt() after mp_crypto_cbc_decrypt_init(). There is no tag and no associated data. Constant time with respect to the key: the cipher does that, the mode only XORs and copies. With MP_CRYPTO_SCA encryption feeds the public XOR of the block and the chaining value into the masked cipher. Decryption runs the inverse cipher on shares and XORs the public chaining value into one share before unmasking the plaintext. A block fails when the mask generator has no entropy.",
	specs: {
		standard: ["NIST SP 800-38A", "ECCG ACM v2"],
		lengths: { iv: "16" },
		random: "nonce",
	},
	sca: { status: "masked", note: "Encryption XORs the public chaining value into the block and runs the masked cipher. Decryption runs the masked inverse cipher, XORs the public chaining value into one share, and unmasks the plaintext at the output. A block fails closed without entropy. First order." },
	define: "SUPPORT_COMMON_CRYPTO_MODE_CBC",
	requires: ["CRYPTO_MODE", "CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["cbc.c"],
	headerDir: "crypto",
	settings: [
		{ name: "MP_CRYPTO_CBC_RAM", label: "RAM", type: "number", unit: "bytes", default: 64, min: 32, max: 512, ram: true },
	],
	tests: ["test/vec.c", "test/b192.c", "test/b256.c"],
	tvla: ["test/tvla.c"],
	ctlint: {},
}
