export const phi = {
	kind: "module",
	name: "MAC",
	label: "MAC API",
	description: "One API over every MAC in the build: mp_crypto_mac_init(&mac, \"HMAC-SHA256\", key, keylen), mp_crypto_mac_update(), mp_crypto_mac_final(), mp_crypto_mac_free(), and mp_crypto_mac_equal() to check a tag in constant time. HMAC-<hash> takes hashes supported by HMAC; BLAKE2S is keyed BLAKE2s (1 to 32 bytes) and BLAKE2B is keyed BLAKE2b-512 (1 to 64 bytes). BLAKE2B under MP_CRYPTO_SCA is the masked keyed BLAKE2b-512 (the native MAC, not HMAC). HMAC-BLAKE2B is refused under SCA. The name is matched without case. Only what the build carries is found; pull it with requires. The context is the caller's and holds the largest of them, so nothing is allocated.",
	sca: { status: "none", note: "dispatch only" },
	define: "SUPPORT_COMMON_CRYPTO_MAC",
	sources: ["index.c"],
	headers: ["mac.h"],
	headerDir: "crypto",
}
