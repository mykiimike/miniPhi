export const phi = {
	kind: "module",
	name: "CRYPTO_HASH_SM3",
	label: "SM3",
	group: ["crypto", "hash"],
	pqc: false,
	description: "SM3 digest (GB/T 32905-2016, GM/T 0004-2012), 32 bytes, 64-byte blocks, one shot or streamed through a context the caller owns. The bit length must fit the 64-bit field, so a message past MP_CRYPTO_SM3_MAX_BYTES is refused and the context dies. final() wipes the context and leaves it unusable. A missing buffer or an overlap with the context returns FALSE and leaves the context usable. There is no accelerator. The public init, update, final and one-shot do not draw a mask. With MP_CRYPTO_SCA, mp_crypto_sm3_init_secret() starts the same domain with the chaining value shared. update() on that context takes a public message as (byte, 0). update_secret() masks a secret message a byte at a time. update_shares() and final_shares() require both shares and do not recombine. final() recombines because that buffer is the digest returned to the caller. A missing generator returns FALSE and does not run the plain compression. mp_crypto_sm3_mask_init/update/final/refresh take the caller's generator so SM2 and HMAC can keep one operation's masks. mask_init leaves the IV as (word, 0); refresh it, or absorb under that same generator, before the state is stored. Those four are not wired into HASH or HMAC here.",
	specs: {
		standard: ["GB/T 32905-2016", "GM/T 0004-2012", "ISO/IEC 10118-3"],
		security: "128 bit",
		lengths: { digest: "32", block: "64" },
		random: "required for masked operations; none for public hashing",
	},
	sca: {
		status: "masked",
		note: "Under MP_CRYPTO_SCA the secret and shares paths keep the chaining value and the block as Boolean shares through every compression. Expansion, P0, P1 and rotations are share-wise, with a register scrub between the two shares of each new schedule word. Rounds 16..63 use mp_crypto_mask_and for FF (majority) and GG (choice). Every addition is mp_crypto_mask_add. The feed-forward refreshes the new state, then xors it into the chaining value. A public byte enters as (byte, 0). A secret byte is masked one byte at a time and is not stored in the clear. update_shares() and final_shares() require both shares, refuse overlap, and do not recombine. final() recombines because that buffer is the digest returned to the caller. mp_crypto_sm3_mask_init() leaves the public IV as (word, 0); refresh it, or compress under the same generator, before storing that state. init_secret() refreshes the IV before it returns. A missing generator returns FALSE and does not run the plain compression. The public init, update, final and one-shot path is not masked. Rounds depend on each other, so they are not shuffled. There is no accelerator. HMAC and SM2 are not called from this module.",
	},
	define: "SUPPORT_COMMON_CRYPTO_HASH_SM3",
	requires: ["CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["sm3.c"],
	headers: ["sm3.h"],
	headerDir: "crypto",
	// ctlint compiles the first test; vec.c includes sm3.c.
	tests: ["test/vec.c"],
	tvla: ["test/tvla.c"],
	ctlint: { exempt: [] },
}
