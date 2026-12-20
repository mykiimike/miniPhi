export const phi = {
	kind: "module",
	name: "CRYPTO_KEM",
	label: "KEM API",
	description: "One API over every key-encapsulation mechanism in the build: mp_crypto_kem_keypair(name, seed, seedlen, priv, privsize, pub, pubsize), mp_crypto_kem_encaps(name, pub, publen, coins, coinslen, ss, sssize, ct, ctsize), mp_crypto_kem_decaps(name, priv, privlen, ct, ctlen, ss, sssize). Every buffer carries a size: a key or ciphertext going in has exactly the algorithm's length, a buffer coming out is at least that large, otherwise nothing is written and the call returns FALSE, 0 or NO. mp_crypto_kem_decaps_to(name, priv, privlen, priv_out, privoutsize, ct, ctlen, ss, sssize) copies priv to priv_out and decapsulates there, so a masked key is refreshed into the second slot and priv is never written (two persistent slots switch after YES). mp_crypto_kem_encaps_rng(name, pub, publen, ss, sssize, ct, ctsize) draws the coins: ML-KEM, FrodoKEM and HQC draw their own and keep them in shares under MP_CRYPTO_SCA_ENCAPS; the others get coinsSize bytes from mp_crypto_rng_bytes(), wiped after use; 0 without the RNG module. mp_crypto_kem_decaps_fuse() calls that algorithm's fuse path. The name is matched without case, as the module name (MLKEM) or the label (ML-KEM). Only the algorithms the build carries are found. The caller owns every buffer, seeds and coins included, so a self-test can replay a known answer. Encapsulation returns the ciphertext length, or 0. Decapsulation returns YES and always writes the shared secret when the ciphertext has the algorithm's length, including a ciphertext that fails the check: that secret is then the rejection value, so the two cases take the same time. mp_crypto_dhkem() is ExtractAndExpand from RFC 9180: the caller passes the hash name, the five-byte suite and the Diffie-Hellman shared secret. It is compiled when HKDF is in the build. The directory is common/crypto/kem, three path components, so it is not a class on the Cryptography page.",
	sca: { status: "none", note: "dispatch only" },
	define: "SUPPORT_COMMON_CRYPTO_KEM",
	requires: ["CRYPTO_CT"],
	sources: ["index.c", "dhkem.c"],
	tests: ["test/api.c"],
	headers: ["kem.h"],
	headerDir: "crypto",
}
