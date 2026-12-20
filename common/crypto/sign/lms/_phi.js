export const phi = {
	kind: "module",
	name: "CRYPTO_SIGN_LMS",
	label: "LMS",
	group: ["crypto", "sign"],
	pqc: true,
	description: "Stateful hash-based signatures (RFC 8554), LMS_SHA256_M32_H5 with LMOTS_SHA256_N32_W8. Post-quantum. The stored secret is 52 bytes: a 16-byte identifier I, a 32-byte seed and the leaf counter q. Key generation takes 32 or 48 bytes. 48 or more stores seed[0..31] as SEED and seed[32..47] as I. 32 to 47 stores seed[0..31] as SEED and sets I to the first 16 bytes of SHA-256(SEED || u16str(0xffff) || 0xff). That preimage is 35 bytes, which neither an LM-OTS secret nor C uses, so the published I does not reveal SEED. A key already stored as I || SEED || q is used as stored. x[i] is SHA-256(I || u32str(q) || u16str(i) || 0xff || SEED). C is SHA-256(I || u32str(q) || u16str(0xfffd) || 0xff || SEED), the same formula as RFC 8554 Appendix F, hash-sigs and the NIST ACVP-Server tests. The Merkle tree is rebuilt on demand. The public key is the Merkle root (56 bytes) and the signature is 1292 bytes. Each leaf q is used at most once (RFC 8554 §5.4.1, NIST SP 800-208 §8.1). mp_crypto_lms_sign() takes a mutable key and refuses when q >= 2^h (that exhaustion is permanent). It reserves the next leaf under a pool of one slot, advancing q before that pool is released, so two signatures never receive the same leaf, including two of this key whose workspaces then run at once. Every key's counter is reserved on that same single slot, so two reservations do not overlap. It then calls persist with a snapshot of I, the seed and the reserved q. persist must store a q at least that large, must not move a stored q backwards, and must return TRUE only after the write is durable. An optional load callback, when set, reads the durable key back outside both pools; sign continues only when that q is at least the reserved value. When the read-back is below the highest q reserved for the key, another signer of this key wrote an older q after ours, and sign calls persist again with that highest q, up to four calls in all. NULL load trusts persist. A NULL persist, FALSE, or a short read-back fails the signature, wipes the signature buffer and leaves the reserved leaf burned: rolling q back can reuse it if the write landed. A power loss after persist returns and before the signature is published wastes one leaf, which is the safe direction. persist and load do not run under the reservation pool or a workspace, so a flash write does not hold the kernel ceiling, and they must not call sign on this key. The RAM key also holds the callbacks; those pointers are not key material. The page only verifies a stored signature because it has no non-volatile store. The seed and the LM-OTS private elements only enter SHA-256. q is published in the signature. Key generation, the signature and verification each take one workspace from the LMS pool (MP_CRYPTO_LMS_SLOTS). A caller waits when every workspace is held; it is not refused. Two keys sign at once on different workspaces. The one-time leaf counter stays on the single-slot reservation pool. mp_crypto_lms_sign_fuse() is the fuse path, role MP_CRYPTO_FUSE_LMS: a series accelerator supplies mp_arch_lms_sign_fuse(), and the wrapped blob is that arch's. With MP_CRYPTO_SCA, SEED is fresh Boolean shares. A 32-byte keygen seed derives I on masked SHA-256 and opens it, because I is public. A 48-byte seed supplies I beside SEED. Every LM-OTS secret and the randomizer C are derived with masked SHA-256, and SEED does not enter plain SHA-256. The stored key stays 52 bytes. MP_CRYPTO_SCA_HASHSIG defaults to 0 in the header; declare it on MASK, not in this module. At 0 the chain hashes and the Merkle tree stay on plain SHA-256. On the host (gcc -O2, one key generation plus one signature) that is about 2 times the plain run. At 1 each chain step below the revealed position stays masked and the signer opens the signature element; the same host run is about 267 times the plain one. The chain end of every other leaf is opened before D_PBLC, the leaf hash and the Merkle tree, which stay on plain SHA-256. Without entropy, signing returns 0 before q advances and before persist, and key generation returns FALSE before it writes. The fuse path is unchanged.",
	specs: {
		standard: ["RFC 8554", "ECCG ACM v2"],
		security: "128 bit",
		lengths: { priv: "52", pub: "56", sig: "1292", seed: "32 or 48" },
		random: "none",
	},
	sca: { status: "partial", note: "The LM-OTS seed derivation H(I || q || i || 0xff || SEED) and the C derivation H(I || q || u16str(0xfffd) || 0xff || SEED) run on masked SHA-256, with I and SEED as fresh Boolean shares per signature and per keygen. A 32-byte keygen seed derives I as the first 16 bytes of SHA-256(SEED || u16str(0xffff) || 0xff) on that masked hash and opens it. A 48-byte seed supplies I beside SEED. SEED does not enter plain SHA-256. C is opened because the signature carries it. MP_CRYPTO_SCA_HASHSIG defaults to 0 in lms.h; the setting belongs on MASK. At 1, x[i] stays shared and each chain step below the revealed coefficient stays on masked SHA-256; the signer opens the signature element. Full chains of the other leaves are opened at the chain end, then D_PBLC, the leaf hash and the Merkle tree stay on plain SHA-256. At 0 those chain and Merkle hashes stay on plain SHA-256. A missing entropy source fails the signature before q advances and before persist, and fails key generation before it writes the key. The fuse path is not masked. Host gcc -O2, clock(), seed 0x11, message miniPhi, one key generation and one signature: plain 0.087 s + 0.085 s, option 0 is 0.176 s + 0.180 s (about 2 times), option 1 is 22.827 s + 23.182 s (about 267 times)." },
	define: "SUPPORT_COMMON_CRYPTO_SIGN_LMS",
	sources: ["lms.c"],
	headers: ["lms.h"],
	headerDir: "crypto",
	requires: ["CRYPTO_HASH_SHA256", "CRYPTO_LOCK", "CRYPTO_CT", "CRYPTO_MASK"],
	settings: [
		/* peak RAM of a verify operation: the tree is rebuilt on the stack */
		{ name: "MP_CRYPTO_LMS_RAM", label: "RAM", type: "number", unit: "bytes", default: 3072, min: 3072, max: 3072, ram: true },
		{
			name: "MP_CRYPTO_LMS_SLOTS",
			label: "workspaces",
			description: "Workspaces: operations on different cores at once; a caller never fails for lack of one, it waits. The leaf counter of every private key is reserved on a separate pool of one slot, so two signatures never share a leaf. Signatures of different keys use different workspaces at once",
			type: "number",
			default: 1,
			min: 1,
			max: 4,
		},
	],
	tests: ["test/vec.c", "test/state.c", "test/smp.c"],
	tvla: ["test/tvla.c", "test/tvla_chain.c"],
	/* Nothing to exempt: the lint found no division or variable-time long
	 * multiply in any LMS function. Verify's compares are on the public
	 * signature and did not emit one either. */
	ctlint: { exempt: [] },
}
