export const phi = {
	kind: "module",
	name: "OTA",
	label: "OTA envelope",
	description: "Signs and seals a payload into a 256-byte envelope. The classical signature, the optional second signature and the cipher are compile-time settings. The firmware calls mp_ota_check() on a buffer; this module does not program flash.",
	define: "SUPPORT_COMMON_OTA",
	sources: ["suite.c", "hash.c", "sign.c", "aead.c", "envelope.c", "ota.c"],
	headers: ["format.h", "suite.h", "envelope.h", "ota.h"],
	headerDir: "ota",
	settings: [
		{
			name: "MP_OTA_SIGN",
			label: "Signature",
			type: "enum",
			values: ["1", "2", "3", "4", "5", "6"],
			labels: ["Ed25519", "ECDSA P-256", "ECDSA P-384", "LMS", "ML-DSA", "SLH-DSA"],
			default: "1",
		},
		{
			name: "MP_OTA_SIGN_PQ",
			label: "Second signature",
			type: "enum",
			values: ["0", "5", "6"],
			labels: ["none", "ML-DSA", "SLH-DSA"],
			default: "0",
		},
		{
			name: "MP_OTA_CIPHER",
			label: "Cipher",
			type: "enum",
			values: ["1", "2", "3"],
			labels: ["ChaCha20-Poly1305", "AES-128-GCM", "AES-256-GCM"],
			default: "1",
		},
		{
			name: "MP_OTA_VERSION",
			label: "Image version",
			type: "number",
			default: 1,
			min: 0,
			max: 4294967295,
		},
	],
	tests: ["test/round.c", "test/p256.c"],
}

const SIGN_MODULE = {
	1: "CRYPTO_SIGN_EDDSA_ED25519",
	2: "CRYPTO_SIGN_ECDSA_P256",
	3: "CRYPTO_SIGN_ECDSA_P384",
	4: "CRYPTO_SIGN_LMS",
	5: "CRYPTO_SIGN_MLDSA",
	6: "CRYPTO_SIGN_SLH",
}

function num(ctx, name, fallback) {
	const value = ctx.setting(name)
	if (value === undefined || value === null || value === "")
		return fallback
	const n = Number(value)
	return Number.isInteger(n) ? n : NaN
}

function has(ctx, name) {
	return (ctx.selection.modules || []).includes(name)
}

function need(ctx, name) {
	if (!has(ctx, name))
		ctx.error("OTA needs " + name)
}

export function prepare(ctx) {
	const sign = num(ctx, "MP_OTA_SIGN", 1)
	const pq = num(ctx, "MP_OTA_SIGN_PQ", 0)
	const cipher = num(ctx, "MP_OTA_CIPHER", 1)
	const signModule = SIGN_MODULE[sign]

	if (pq === sign)
		ctx.error("MP_OTA_SIGN_PQ equals MP_OTA_SIGN")
	if ((sign === 4 || sign === 5 || sign === 6) && pq !== 0)
		ctx.error("MP_OTA_SIGN_PQ must be NONE when MP_OTA_SIGN is LMS, ML-DSA or SLH-DSA")
	if (pq !== 0 && pq !== 5 && pq !== 6)
		ctx.error("MP_OTA_SIGN_PQ must be NONE, ML-DSA or SLH-DSA")
	if (!signModule)
		ctx.error("MP_OTA_SIGN is not a known suite")
	else
		need(ctx, signModule)
	if (pq === 5)
		need(ctx, "CRYPTO_SIGN_MLDSA")
	if (pq === 6)
		need(ctx, "CRYPTO_SIGN_SLH")

	/* The payload digest is SHA-256 except for ECDSA P-384. Ed25519 and
	 * ML-DSA still store that digest; their own hash is a different step. */
	if (sign === 1 || sign === 2 || sign === 4 || sign === 5 || sign === 6 || pq === 6)
		need(ctx, "CRYPTO_HASH_SHA256")
	if (sign === 3)
		need(ctx, "CRYPTO_HASH_SHA384")
	if (sign === 5 || pq === 5)
		need(ctx, "CRYPTO_HASH_SHAKE")
	if (sign === 6 || pq === 6)
		need(ctx, "CRYPTO_MAC_HMAC")

	if (cipher === 1)
		need(ctx, "CRYPTO_MODE_CHACHA20_POLY1305")
	else if (cipher === 2 || cipher === 3) {
		need(ctx, "CRYPTO_MODE_GCM")
		need(ctx, "CRYPTO_CIPHER_AES")
		if (has(ctx, "CRYPTO_CIPHER_AES")) {
			const bits = num(ctx, "MP_CRYPTO_AES_BITS", 128)
			const want = cipher === 2 ? 128 : 256
			if (bits !== want)
				ctx.error("OTA needs MP_CRYPTO_AES_BITS " + want)
		}
	}
	else
		ctx.error("MP_OTA_CIPHER is not a known suite")
}
