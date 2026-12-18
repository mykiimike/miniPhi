export const phi = {
	kind: "module",
	name: "CRYPTO_MAC_SIPHASH",
	label: "SipHash-2-4",
	group: ["crypto", "mac"],
	pqc: false,
	description: "SipHash-2-4 (Aumasson and Bernstein), 16-byte key and 8-byte tag, one shot or streamed through a context the caller owns. The compression and finalization counts are fixed at 2 and 4. The tag mixes in the low 8 bits of the message length, which is what the specification uses. A key that is not 16 bytes, or a missing key pointer, is refused and the context is left dead. final() wipes the context and leaves it dead, so a later update or final cannot return another tag. update() and final() return FALSE when a required buffer is missing and, except for a dead context, leave the context usable. A tag that overlaps the context is refused and not written. With MP_CRYPTO_SCA the key and the four state words stay Boolean shares from init through the last round. The key is split a byte at a time; there is no clear key block and the plain state words stay zero. Each SipRound addition is mp_crypto_mask_add64, four per round, the same masked adder as keyed BLAKE2b. Rotates and xors run share by share, with a compiler barrier between the shares. update() takes a public message as (byte, 0). update_secret() masks a secret message. init_shares(), update_shares() and final_shares() require both shares. final_shares() refuses overlapping outputs and does not recombine. final() recombines only into the caller's tag, because that buffer is the MAC the API publishes. A missing generator returns FALSE and does not fall back to the plain compression. A direct streaming call that fails that way leaves the context unchanged and writes no tag. When MAC is enabled, use the name SIPHASH; a failed update invalidates that generic MAC.",
	specs: {
		standard: ["SipHash-2-4"],
		security: "128-bit key, 64-bit tag",
		lengths: { key: "16", tag: "8", block: "8" },
		random: "none",
	},
	sca: {
		status: "masked",
		note: "Under MP_CRYPTO_SCA the 128-bit key and the four SipHash words are Boolean shares until the public tag. The key is read a byte at a time and is not stored as a clear block. SipRound additions are mp_crypto_mask_add64 (four per round, as in keyed BLAKE2b); xor and rotations run share by share with a compiler barrier. final() opens the 64-bit tag because that is the MAC returned to the caller. final_shares() does not recombine and refuses an overlap. A missing mask generator fails the call with no plain fallback. The message length is public. Rounds stay in specification order.",
	},
	define: "SUPPORT_COMMON_CRYPTO_MAC_SIPHASH",
	requires: ["CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["siphash.c"],
	headers: ["siphash.h"],
	headerDir: "crypto",
	// ctlint compiles the first test; vec.c includes siphash.c.
	// No exemption: every function in siphash.c handles the key or the shared state.
	tests: ["test/vec.c", "test/api.c"],
	tvla: ["test/tvla.c"],
	ctlint: { exempt: [] },
}
