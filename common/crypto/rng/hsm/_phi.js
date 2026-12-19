export const phi = {
	kind: "module",
	name: "CRYPTO_RNG_HSM",
	label: "HSM",
	group: ["crypto", "rng"],
	pqc: false,
	description: "Hardware entropy for a DRBG. The module is built only when the series or the MCU declares an HSM accelerator. mp_crypto_hsm_entropy() fills a buffer from that block behind a dedicated lock and runs the SP 800-90B section 4.4 health tests on every byte, assuming at least one bit of min-entropy per byte: the repetition count test (cutoff 21) and the adaptive proportion test (window 512, cutoff 311), alpha = 2^-20. The first read also runs them on 1024 discarded start-up bytes. A read that fails a test is refused; three failures within the last eight public read attempts latch the source off until reset, and successes do not erase older failures from that window. The tests are branch-free. They detect a stuck or heavily biased block; they do not prove the block is a true random source. Drawing application random bytes goes through mp_crypto_rng_bytes().",
	specs: {
		random: "none",
	},
	needsAccelerator: true,
	doc: {
		id: "crypto.rng.hsm",
		title: "HSM entropy",
		pages: [
			{ id: "overview", title: "Overview", file: "../docs/hsm.md" },
			{ id: "api", title: "API reference", generate: "api" },
			{ id: "dependencies", title: "Dependencies", generate: "dependencies" },
		],
	},
	sca: { status: "none", note: "hardware entropy source" },
	define: "SUPPORT_COMMON_CRYPTO_RNG_HSM",
	requires: ["CRYPTO_CT", "CRYPTO_LOCK"],
	sources: ["hsm.c"],
	headers: ["hsm.h"],
	headerDir: "crypto",
	tests: ["test/health.c"],
	ctlint: {},
}
