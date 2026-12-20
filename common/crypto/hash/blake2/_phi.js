export const phi = {
	kind: "module",
	name: "CRYPTO_HASH_BLAKE2",
	label: "BLAKE2s / BLAKE2b",
	group: ["crypto", "hash"],
	pqc: false,
	description: "BLAKE2s-256 and BLAKE2b (RFC 7693), one shot or streamed through a context the caller owns. BLAKE2s is the 32-bit variant, suited to a Cortex-M. A key of 1 to 32 bytes turns it into a MAC. A longer key, or a missing key with a non-zero length, is refused and the context is left unusable. final() wipes the context and leaves it unusable, so a later update or final cannot return a digest. update() and final() return FALSE when a buffer is missing, and leave the context usable. BLAKE2s runs in software everywhere. The catalog name is CRYPTO_HASH_BLAKE2. The accelerator key stays BLAKE2, so the macro is MP_ARCH_BLAKE2, which the sources map to MP_ARCH_BLAKE2S: that block is unkeyed BLAKE2s-256 only. There is no BLAKE2b accelerator. A keyed digest stays in software. With MP_CRYPTO_SCA a keyed BLAKE2s or BLAKE2b digest keeps the key block and the chaining value as Boolean shares through every compression. The key is split a byte at a time; there is no clear key block. Additions in G use the masked adder (mp_crypto_mask_add for s, mp_crypto_mask_add64 for b, 576 of them per BLAKE2b block). Rotates and xors run share by share. update() takes a public message. update_secret() masks a secret message. update_shares() and final_shares() require both shares and do not recombine. init_key_shares() reads two shares and does not accept one half as a raw key. mp_crypto_blake2b_init_secret() starts an unkeyed digest whose chaining value is shared, with the same domain as the public init (key length 0). A missing generator returns FALSE and does not fall back to the plain compression; a streaming call that fails that way leaves the context unchanged. The one-shot call returns FALSE when a buffer is missing or the counter would wrap; that wrap also kills a streaming context. Public unkeyed hashing is not masked and refuses a secret message. MP_CRYPTO_BLAKE2B 0 removes b. Argon2 needs it. HMAC does not take a masked BLAKE2b path.",
	specs: {
		standard: ["RFC 7693"],
		security: "128 bit (BLAKE2s), 256 bit (BLAKE2b-512)",
		lengths: { digest: "32 (s), 1..64 (b)", block: "64 (s), 128 (b)", key: "32 (s), 64 (b)" },
		random: "required for masked operations; none for public hashing",
	},
	sca: {
		status: "masked",
		note: "Keyed BLAKE2s and keyed BLAKE2b: the key block and the chaining value are Boolean shares through every compression. The key is read and masked a byte at a time, never copied into a clear block. init_key_shares() requires both shares. final_shares() refuses overlapping outputs and does not recombine. G additions are mp_crypto_mask_add (s) or mp_crypto_mask_add64 (b); xor and rotations run share by share, with a compiler barrier between the shares. update() takes a public message as (byte, 0). update_secret() masks a secret message. final() recombines because that buffer is the MAC returned to the caller. Public unkeyed hashing is not masked. mp_crypto_blake2b_init_secret() is the unkeyed secret mode: same domain as the public init, masked chaining from the first block. A missing generator fails the call and does not fall back to the plain compression. An accelerator (MP_ARCH_BLAKE2, used as MP_ARCH_BLAKE2S) is unkeyed BLAKE2s-256 only. HMAC does not use this masked path.",
	},
	define: "SUPPORT_COMMON_CRYPTO_HASH_BLAKE2",
	requires: ["CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["blake2s.c", "blake2b.c"],
	headers: ["blake2.h", "blake2s.h"],
	headerDir: "crypto",
	// ctlint compiles the first test; bvec includes both implementations.
	tests: ["test/bvec.c", "test/vec.c"],
	tvla: ["test/tvla.c", "test/btvla.c"],
	settings: [
		{ name: "MP_CRYPTO_BLAKE2B", label: "BLAKE2b (RFC 7693). 0 removes it; Argon2 needs it.", type: "number", default: 1, min: 0, max: 1 },
	],
	ctlint: {},
}
