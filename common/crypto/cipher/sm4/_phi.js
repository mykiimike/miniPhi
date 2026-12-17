export const phi = {
	kind: "module",
	name: "CRYPTO_CIPHER_SM4",
	label: "SM4",
	group: ["crypto", "cipher"],
	pqc: false,
	description: "SM4 block cipher (GB/T 32907-2016, RFC 8998), 128-bit key, 128-bit block, 32 rounds, one block at a time. When the generic CIPHER API is enabled it is registered as SM4. The caller owns the context, so nothing is allocated. There is no accelerator path. The S-box, including the key schedule, is not a table: it is the Boyar-Peralta AES circuit (32 ANDs) between two fixed GF(2) affines that conjugate it onto the SM4 S-box. Four bytes of a word share one circuit. L, L', the system parameter FK and the round constants CK are linear or public. With MP_CRYPTO_SCA every round key is two Boolean shares, refreshed on each block; the 32 ANDs are mp_crypto_mask_and; init and each block fail closed when the mask generator has no entropy and do not fall back to the plain cipher. Decryption is the same network with the round keys reversed, so there is no inverse S-box. Encryption is 32 rounds of 32 masked ANDs. The key schedule is another 32 rounds of the same circuit, at init.",
	specs: {
		standard: ["GB/T 32907-2016", "RFC 8998"],
		security: "128 bit",
		lengths: { block: "16", key: "16" },
		random: "none",
	},
	sca: {
		status: "masked",
		note: "Boolean shares of the state and of every round key. The S-box, including the key schedule, is the Boyar-Peralta circuit (32 ANDs) through mp_crypto_mask_and, with the fixed SM4 affines applied share by share and the affine constant on share 0. L and L' are rotations and xors, share by share. FK and CK are public and enter on share 0. Shares are refreshed at every block. Public input enters as (block, 0) and is refreshed; the public block is unmasked at the end. mp_crypto_sm4_block_shares keeps the block masked. Rounds are dependent, so they are not shuffled. First order; fails closed without entropy under MP_CRYPTO_SCA. No accelerator.",
	},
	define: "SUPPORT_COMMON_CRYPTO_CIPHER_SM4",
	requires: ["CRYPTO_CT", "CRYPTO_MASK"],
	sources: ["sm4.c"],
	headers: ["sm4.h"],
	headerDir: "crypto",
	settings: [
		{
			name: "MP_CRYPTO_SM4_RAM",
			label: "RAM",
			type: "number",
			unit: "bytes",
			default: 512,
			min: 256,
			max: 4096,
			ram: true,
		},
	],
	tests: ["test/vec.c"],
	tvla: ["test/tvla.c"],
	/* No exemption: the round-constant helper multiplies only the public index. */
	ctlint: { exempt: [] },
}
