export const phi = {
	kind: "module",
	name: "CRYPTO_KDF_ARGON2",
	label: "Argon2",
	group: ["crypto", "kdf"],
	pqc: false,
	description: "Argon2d, Argon2i and Argon2id, version 0x13 (RFC 9106). Not the HKDF dispatch: mp_crypto_argon2() takes m, t, p, the type, a password, a salt, an optional secret K and associated data X, a caller-owned workspace and a tag. mp_crypto_argon2_workspace() sizes that buffer; nothing is allocated and the matrix is not static. m' is 4*p*floor(m/(4*p)); H0 still uses the requested m. H' is BLAKE2b with a variable digest length. A yield callback, or begin/pump/cancel, lets the caller pet a watchdog between blocks. The lock is not held. PHC encode and verify are canonical, unpadded, with no K or X, and verify requires a caller policy. mp_crypto_argon2_pin() and mp_crypto_argon2_password(), present when HMAC is in the build, derive a pepper with mp_crypto_hmac_init_fuse() (SHA-256) over a length-framed transcript. The domain labels differ, so a PIN record and a password record are not interchangeable. Each runs Argon2id with that pepper as K and stores a second fuse HMAC of the raw tag and the secret. A missing or refused fuse returns FALSE and does not invent a software pepper. There is no attempt counter and no automatic wipe of a store. A salt of 16 bytes is the recommendation; 8 is the minimum the RFC allows. Without MP_CRYPTO_SCA all three variants run and stay interoperable. With MP_CRYPTO_SCA all three run on Boolean shares: H0, H' and the matrix stay shared, because a leak of those early values is a cheap offline dictionary filter that skips the memory. Argon2i addresses stay public. Argon2d and the data-dependent half of Argon2id recombine one 64-bit word for the address (RFC 9106 section 3.4). t * m' must fit in uint32_t.",
	specs: {
		standard: ["RFC 9106"],
		security: "memory-hard; first-order masked under MP_CRYPTO_SCA except the RFC 9106 section 3.4 address word of d and id",
		lengths: { salt: "8.., recommend 16", tag: "4..", key: "0..2^32-1 (K)", digest: "4.." },
		random: "mask generator when MP_CRYPTO_SCA is set; none otherwise",
	},
	sca: {
		status: "masked",
		note: "With MP_CRYPTO_SCA, d, i and id run on Boolean shares. H0 uses mp_crypto_blake2b_init_secret: the password and K go through update_secret, the parameters, salt and X through update. H' chains in shares. The matrix is two share arrays. fBlaMka is Goubin Boolean-to-arithmetic mod 2^64, a DOM product of the low halves, times two, arithmetic-to-Boolean, then masked addition. Early intermediates stay shared so they are not a cheap offline dictionary filter. Argon2i addresses come only from the public counters and use the public permutation. Argon2d, and Argon2id from the third slice of the first pass, call _open_ref64() on the first word of the previous block (RFC 9106 section 3.4) and use that 64-bit value as the address. That is the only value opened before the tag. It is not passed through mp_ct_public. There is no oblivious scan. Argon2i is the variant to use under SCA. Argon2id's data-dependent half gives a filter of about half a pass per guess. The raw API recombines the tag into the caller's buffer. mp_crypto_argon2_shares() leaves it shared. PHC verify compares shares to the expected tag and opens only the equality bit. The PIN and password records recombine the raw tag only to feed the fuse HMAC: that record is bound to the fuse key and is useless offline. The PIN or password is also a clear message of both fuse HMACs; that exposure is covered by the fuse engine, not by this masking. A missing generator wipes and does not fall back to the plain compression. A cacheless MCU does not hide the data-dependent address. Host TVLA of one fBlaMka is not a physical assessment.",
	},
	define: "SUPPORT_COMMON_CRYPTO_KDF_ARGON2",
	requires: ["CRYPTO_HASH_BLAKE2", "CRYPTO_CT", "CRYPTO_MASK"],
	tvla: ["test/tvla.c"],
	sources: ["argon2.c"],
	headers: ["argon2.h"],
	headerDir: "crypto",
	tests: ["test/vec.c", "test/pinfail.c"],
	// Only public layout parameters and PHC lengths use these divisions.
	ctlint: { exempt: ["_round_m", "_lane_reciprocal", "_digits", "_write_u32", "_b64_len"] },
}
