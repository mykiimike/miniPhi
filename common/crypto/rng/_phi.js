export const phi = {
	kind: "module",
	name: "RNG",
	label: "RNG",
	description: "The running generator. mp_crypto_rng_start() is called from the kernel once tasks exist, and a task reseeds HMAC-DRBG after MP_CRYPTO_RNG_RESEED draws, or on the first draw once the seed is MP_CRYPTO_RNG_PERIOD ms old; with nobody drawing it sleeps. With an HSM in the build the reseed reads that block, behind its health tests. Without one, or when the HSM refuses or is latched off, the task samples the die temperature and the voltage reference: that is not a validated entropy source, the first seed prints a warning, and the bytes are not fit for long-term keys. Until that seed lands, mp_crypto_rng_bytes() returns FALSE. Every draw and reseed holds mp_crypto_lock(), so tasks and cores share the generator safely; an interrupt must not draw. Draw with mp_crypto_rng_bytes().",
	sca: { status: "none", note: "the generator state changes at every draw" },
	define: "SUPPORT_COMMON_CRYPTO_RNG",
	sources: ["index.c"],
	headers: ["rng.h"],
	headerDir: "crypto",
	requires: ["HMAC_DRBG", "LOCK", "CT"],
	tests: ["test/rng.c", "test/fallback.c", "test/sca.c"],
	settings: [
		{ name: "MP_CRYPTO_RNG_PERIOD", label: "Oldest seed drawn from", type: "number", unit: "ms", default: 60000, min: 100, max: 3600000 },
		{ name: "MP_CRYPTO_RNG_RESEED", label: "Draws between reseeds", type: "number", default: 64, min: 1, max: 100000 },
	],
}
