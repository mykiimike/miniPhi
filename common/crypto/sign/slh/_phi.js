export const phi = {
	kind: "module",
	name: "SLH",
	label: "SLH-DSA",
	group: ["crypto", "sign"],
	pqc: true,
	description: "Stateless hash-based post-quantum signatures (FIPS 205), SLH-DSA-SHA2-128s (category 1, n=16). The hash family is SHA-2 and, at n=16, every tweakable hash call is SHA-256 (F, H, T_l, PRF), H_msg is MGF1-SHA-256 and PRF_msg is HMAC-SHA-256, so this requires SHA-256 and HMAC but not SHAKE or SHA-512. The private key is 64 bytes (SK.seed, SK.prf, PK.seed, PK.root), the public key is 32 bytes (PK.seed, PK.root) and the signature is 7856 bytes. The page only verifies a stored signature; signing is slow on this class of CPU. Signing is hedged: opt_rand is drawn with mp_crypto_rng_bytes and falls back to PK.seed when the draw fails. MP_CRYPTO_SLH_DETERMINISTIC forces opt_rand = PK.seed, which is what the KAT sets. Constant time with respect to the secret: the seed only ever enters a SHA-2 input, never a branch or an index. FORS and WOTS indices come from the message digest. One operation at a time. mp_crypto_slh_sign_fuse() is the fuse path, role MP_CRYPTO_FUSE_SLH: a series accelerator supplies mp_arch_slh_sign_fuse(), and the wrapped blob is that arch's. With MP_CRYPTO_SCA, PRF and PRF_msg run on masked SHA-256: SK.seed and SK.prf are fresh Boolean shares for that operation, the private key stays 64 bytes, and signing returns 0 without writing a signature when the mask generator has no entropy. MP_CRYPTO_SCA_HASHSIG defaults to 0 in the header; the setting belongs on MASK, so a firmware with LMS and not SLH can set it. At 0 the WOTS+ chains, FORS trees and hypertree stay on plain SHA-256. On the host (gcc -O2, one key generation plus one signature) that is about 24 times the plain run. At 1 those secret chain values stay on the masked hash until a byte is written into the signature or the public key, and the same host run is about 292 times the plain one. H_msg, hashes of already published signature bytes, and the fuse path stay on plain SHA-256.",
	specs: {
		standard: ["FIPS 205", "ECCG ACM v2"],
		security: "128 bit",
		lengths: { priv: "64", pub: "32", sig: "7856", seed: "48" },
		random: "hedged",
	},
	sca: { status: "partial", note: "PRF (SHA-256 of PK.seed, ADRS and SK.seed) and PRF_msg (HMAC-SHA-256 under SK.prf) run on masked SHA-256 with fresh Boolean shares per signature. R is opened because the signature carries it. MP_CRYPTO_SCA_HASHSIG defaults to 0 in slh.h; put the setting on MASK so an LMS-only build can turn it on. At 1, WOTS+ steps below the revealed position and FORS secret leaves stay on that masked hash, starting from the PRF shares, and a value is opened only when it is published (a signature field, an authentication-path node, or the public root). H_msg, pkFromSig of published signature bytes, and the fuse path stay on plain SHA-256. At 0 the chains and trees stay on plain SHA-256. opt_rand stays hedged. Host gcc -O2, clock(), seed 0x11, message miniPhi, one key generation and one signature: plain 0.169 s + 1.237 s, option 0 is 3.103 s + 31.206 s (about 24 times), option 1 is 47.787 s + 362.582 s (about 292 times)." },
	define: "SUPPORT_COMMON_CRYPTO_SIGN_SLH",
	sources: ["slh.c"],
	headers: ["slh.h"],
	headerDir: "crypto",
	requires: ["SHA256", "HMAC", "RNG", "CT", "MASK"],
	settings: [
		/* peak RAM of a verify operation (FORS roots + one XMSS WOTS buffer) */
		{ name: "MP_CRYPTO_SLH_RAM", label: "RAM", type: "number", unit: "bytes", default: 2048, min: 2048, max: 2048, ram: true },
	],
	tests: ["test/vec.c"],
	tvla: ["test/tvla.c", "test/tvla_chain.c"],
	ctlint: {},
}
