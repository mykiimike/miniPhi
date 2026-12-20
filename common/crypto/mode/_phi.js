export const phi = {
	kind: "module",
	name: "CRYPTO_MODE",
	label: "Cipher mode API",
	description: "AEAD streaming for the modes registered here (GCM): mp_crypto_cipher_mode_init(), mp_crypto_cipher_mode_update(), mp_crypto_cipher_mode_aad(), mp_crypto_cipher_mode_final(), mp_crypto_cipher_mode_free(). The mode wraps a cipher the caller already started with mp_crypto_cipher_init(). CBC and CTR are confidentiality-only and are not in this table: mp_crypto_cbc_encrypt()/mp_crypto_cbc_decrypt() and mp_crypto_ctr_encrypt()/mp_crypto_ctr_decrypt(). GCM streaming encrypts; mp_crypto_gcm_open() decrypts after the tag check. Ascon-AEAD128 uses its own one-shot encrypt/decrypt API, not this block-cipher mode table. Only the registered modes enabled in the build are found; pull them with requires.",
	sca: { status: "none", note: "dispatch only; the mode holds no key" },
	define: "SUPPORT_COMMON_CRYPTO_MODE",
	requires: ["CRYPTO_CIPHER", "CRYPTO_CT"],
	sources: ["index.c"],
	headers: ["mode.h"],
	headerDir: "crypto",
	tests: ["test/api.c"],
	ctlint: {},
}
