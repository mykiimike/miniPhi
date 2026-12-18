export const phi = {
	kind: "module",
	name: "CRYPTO_HASH_BLAKE3",
	label: "BLAKE3",
	group: ["crypto", "hash"],
	pqc: false,
	description: "BLAKE3 streaming tree (BLAKE3 spec), keyed hash, derive-key, and XOF. The caller owns the context. It holds 54 chaining values, enough for a 2^64-byte input, so the size is fixed and is not a member of the hash dispatcher. A key is exactly 32 bytes. final() and final_at() write the XOF and wipe the context. With MP_CRYPTO_SCA a keyed digest, init_secret(), and the material stage of derive keep the chaining value and every tree CV as Boolean shares. The key is split a byte at a time and is not stored in the clear. Derive hashes its public context string unmasked, then refuses to start the material hasher when the mask generator has no entropy. Public unkeyed hashing is not masked. There is no plain fallback for a protected path.",
	specs: {
		standard: ["BLAKE3 spec (2020-01-18)"],
		security: "128 bit (32-byte output)",
		lengths: { digest: "XOF", block: "64", chunk: "1024", key: "32" },
		random: "masking only, under MP_CRYPTO_SCA",
	},
	sca: {
		status: "masked",
		note: "Under MP_CRYPTO_SCA a keyed hash, init_secret(), and the derive-key material stage keep the key, the chunk chaining value, and every parent CV as Boolean shares through compression. The key is read a byte at a time and is not copied into the clear key words. init_key_shares() requires both shares. G additions are mp_crypto_mask_add; xor and rotations run share by share, with a compiler barrier between the shares of the final mix. update() takes a public message as (byte, 0). update_secret() masks a secret message. update_shares() and final_shares() do not recombine. final() recombines because that buffer is the XOF returned to the caller. A missing generator fails the call and does not run the plain compression. Public unkeyed hashing is not masked and refuses a secret message. Derive's context string is public and is hashed unmasked; the material hasher is masked and is refused, not left in the clear, when entropy is missing. Parent nodes are masked the same way as chunk compressions. Quarter-rounds stay in specification order. No fault redundancy on the compression.",
	},
	define: "SUPPORT_COMMON_CRYPTO_HASH_BLAKE3",
	requires: ["CRYPTO_CT", "CRYPTO_MASK", "CRYPTO_LOCK"],
	sources: ["blake3.c"],
	headers: ["blake3.h"],
	headerDir: "crypto",
	// ctlint compiles the first test; vec.c includes the implementation.
	// No exemption: lengths and flags are public, but those functions also handle secrets.
	tests: ["test/vec.c"],
	tvla: ["test/tvla.c"],
	ctlint: { exempt: [] },
}
