export const phi = {
	kind: "module",
	name: "CRYPTO_SIGN",
	label: "Signature API",
	description: "One API over every signature in the build: mp_crypto_sign_keypair(name, seed, seedlen, priv, pub), mp_crypto_sign(), mp_crypto_sign_verify(). mp_crypto_sign_to(name, priv, priv_out, msg, len, sig) never writes priv: ECDSA P-256, ECDSA P-384, Ed25519 and ML-DSA put the refreshed key in priv_out under MP_CRYPTO_SCA, the others sign a copy made there, and LMS is refused. mp_crypto_sign_fuse(name, fuse, wrapped, wrappedlen, msg, len, sig) calls that algorithm's mp_<algo>_sign_fuse(). RSA signs with the DS slot. Ed25519, ECDSA P-256, LMS, SLH-DSA and ML-DSA call the arch when the series declares that accelerator, and print once otherwise. The name is matched without case, as the module name (ED25519) or the label (Ed25519). Only the algorithms the build carries are found; pull them with requires. The caller owns the keys and the signature, so nothing is allocated. Use the algorithm's privSize, pubSize and sigSize for its buffers.",
	sca: { status: "none", note: "dispatch only" },
	define: "SUPPORT_COMMON_CRYPTO_SIGN",
	sources: ["index.c"],
	headers: ["sign.h"],
	headerDir: "crypto",
	tests: ["test/api.c"],
}
