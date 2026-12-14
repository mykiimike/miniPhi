# Threat model of the miniPhi cryptographic layer

Written on 11 December 2026 by Michael Vergoz, as part of the audit in [`AUDIT-2026-12-11.md`](AUDIT-2026-12-11.md).

This document states what `common/crypto` and the accelerators under
`arch/*/crypto` try to protect, against whom, and what stays out of reach.
It is the reference for the audit report (`AUDIT-2026-12-11.md`): a guarantee that is
not listed here is not claimed.

## 1. System

- Single-image RTOS with no privilege separation: no MPU or PMP is
  configured, and every task shares the kernel address space.
- Cores: Cortex-M3 (STM32F1), Cortex-M4F (STM32F4), Cortex-M33 (RP2350,
  2 cores), RISC-V rv32imc (ESP32-C3) and rv32imac (ESP32-C6), Xtensa LX6
  (ESP32, 2 cores) and LX7 (ESP32-S3), MSP430.
- Cooperative, priority or preemptive schedulers; SMP on RP2350 and ESP32.
- Crypto is serialised by `mp_crypto_lock()`, recursive, owned by the
  calling task. The holder runs at the priority ceiling
  `MP_CRYPTO_LOCK_CEILING` (the kernel ceiling by default) on one core or
  several. A task above a lowered ceiling prints one notice and that call
  runs at the kernel ceiling. It cannot be used from an interrupt.

## 2. Assets

| Asset | Where it lives |
|---|---|
| RSA, ECDSA P-256, Ed25519, ML-DSA, SLH-DSA private keys | caller context, stack and static module buffers |
| LMS state (leaf index q) | caller's private key structure, then caller-provided persistent storage |
| AES, ChaCha20, HMAC keys, GHASH subkeys | caller context, accelerator registers |
| X25519, X448, ML-KEM, HQC, RSA-KEM shared secrets | caller output |
| DRBG state (K, V) and seed | `common/crypto/rng` |
| eFuse keys (ESP32-C6 HMAC, DS) | eFuse, never read by software |

## 3. Attackers

| Ref. | Capability | Addressed? |
|---|---|---|
| A1 | Network: reads, replays, modifies and forges messages; times responses remotely | Yes: authenticity checked before use, comparisons without early exit, no secret-dependent branch or index on the audited paths |
| A2 | Legitimate concurrent task that also uses crypto (another task, another core) | Yes: `mp_crypto_lock()` serialises the DRBG and the engines |
| A3 | Malicious or compromised code running in the firmware | No: without memory isolation it reads all of RAM; no guarantee |
| A4 | Passive physical: local timing, power, electromagnetic emanation | Partly: coarse timing leaks are reduced (software constant time, 16×16 multiply on M3, table-free AES); RSA base blinding (`MP_CRYPTO_RSA_BLINDING`, on by default). Power and EM analysis (DPA, CPA) are covered only by `MP_CRYPTO_SCA` (off by default) for the modules in section 8; nothing here has been measured on a device |
| A5 | Active physical: clock or voltage glitch, laser faults | Partly: `s^e = m` check after RSA-CRT (mandatory, in signing and RSA-KEM decapsulation), verify-after-sign for ECDSA and Ed25519 (settings on by default), hedged ECDSA (RFC 6979 §3.6), ML-DSA (FIPS 204) and SLH-DSA signatures; no countermeasure on other primitives; never tested by physical injection, only with software fault hooks |
| A6 | Flash or debugger (JTAG/SWD) readout | No: this is each chip's secure boot, flash encryption and debug lock, outside this repository |

## 4. Assumptions

- H1. The compiler honours C semantics; the `asm volatile` barriers of
  `ct.h` prevent the branch rewrites observed with GCC 14 and 16. This is
  not guaranteed for other compilers or options.
- H2. Constant-time checks apply to code compiled by GCC at -O2 for the 7
  targets of `config/ctlint.js`. Another optimisation level or compiler
  version must be checked again.
- H3. The M4, M33, RISC-V and Xtensa cores in scope execute `MUL/UMULL` in
  fixed time; only the Cortex-M3 is known to exit early (ARM Cortex-M3
  documentation, 3 to 5 cycles). Hardware divides are variable-time
  everywhere and are banned on secrets.
- H4. Without a data cache (M3, cacheless M4, RP2350 M33), secret-indexed
  memory accesses leak little timing; with the flash cache of the ESP32 and
  the RP2350 (XIP) they can leak. The audited code indexes no table with a
  secret, cache or not.
- H5. Hardware entropy is only a safe source if the chip actually produces
  it (see 6). The health tests catch a stuck or strongly biased source, not
  a predictable but varied one.

## 5. Intended guarantees

- G1. Input from an A1 attacker causes no out-of-bounds read or write
  (tests under ASan and UBSan).
- G2. The public AEAD APIs never return unauthenticated plaintext; on
  failure the output is wiped.
- G3. On the modules that declare `ctlint` in their `_phi.js`, the code
  compiled for the 7 linted targets contains no hardware divide, no libgcc
  division call and (on Cortex-M3) no long multiply outside the exempted
  functions, which handle public data only. The tool checks this. The
  absence of secret-dependent branches or memory indices is not checked by
  the tool: `ctlint` does not see branches. It rests on source review, on
  manual inspection of the assembly of a few functions (`mp_ct_cmov`,
  `mp_ct_mask`), and, for `ct.h` and AES, on a dudect run on an x86 host.
  This is not a formal proof.
- G4. Temporary secrets are wiped with `mp_crypto_wipe()`, which the
  compiler cannot remove, including on the error paths of the fixed
  modules.
- G5. The shared DRBG is never used by two contexts at once.
- G6. An LMS key never reuses a leaf index if the caller provides reliable
  persistent storage. The leaf is reserved under the crypto lock before
  `persist` runs, outside the lock; a refused `persist`, or a `load`
  read-back below the reserved index, burns the leaf and signs nothing.

## 6. Known limits per architecture

| Target | Limit |
|---|---|
| STM32F1 (M3) | Variable-time `UMULL`: replaced by 4 16×16 products when `MP_ARCH_MUL_VARTIME` is 1; no TRNG; ADC entropy only (warning at boot) |
| STM32F4 (M4F) | The hardware RNG exists but is not declared as an accelerator; ADC entropy only (warning at boot) |
| RP2350 (M33) | The TRNG exists but is not used; ADC entropy only (warning at boot); 2 cores, serialised by a CPU mutex |
| ESP32-C3, S3, ESP32 | Hardware RNG, AES and SHA not declared; no port defines `MP_ADC_CHANNEL_TEMP`: the DRBG is never seeded and `mp_crypto_rng_bytes()` always fails (fail closed, see 7) |
| ESP32-C6 | AES, SHA and eFuse HMAC engines serialised, with a software fallback when an engine fails; the HSM refuses to serve (`mp_arch_hsm_entropy` returns NO) because the port enables no noise source (radio or SAR ADC); as on the other ESP32 chips, the DRBG is never seeded |
| MSP430 | No GCC in the audit environment: no assembly lint, no verified cross build |
| All | No memory isolation; power and EM analysis only as in section 8; no fault countermeasure outside signatures |

## 7. Behaviour when the generator is unavailable

When `mp_crypto_rng_bytes()` fails (ESP32 today, or an HSM that refuses with
no possible ADC fallback), each module behaves as follows:

| Operation | Behaviour | Setting |
|---|---|---|
| RSA key generation | refused | none |
| RSA signature | refused (no blinding without randomness) | `MP_CRYPTO_RSA_BLINDING` off: unblinded signature |
| RSA-KEM decapsulation | refused (`NO`) | same |
| ML-DSA signature | refused | `MP_CRYPTO_MLDSA_DETERMINISTIC`: deterministic FIPS 204 variant |
| ECDSA P-256 signature | falls back to deterministic RFC 6979 | `MP_CRYPTO_ECDSA_DETERMINISTIC` forces that mode |
| SLH-DSA signature | falls back to `opt_rand = PK.seed` (FIPS 205) | macro `MP_CRYPTO_SLH_DETERMINISTIC` |
| Ed25519, LMS, verification, AEAD, hashing | unaffected | none |

On the ADC-only targets the generator runs but announces at boot that it
is not fit for keys: that is the "warn" policy chosen for this audit, not
an entropy guarantee.

## 8. Side-channel inventory

`MP_CRYPTO_SCA` is off by default. When it is on, a module whose status
below is `masked`, `blinded`, `hedged` or `partial` runs the countermeasure
named in its note, and the operation fails if the mask generator has no
entropy. `none` means there is nothing to protect. `todo` is not a
countermeasure. `node config/scalint.js` checks the declarations;
`node config/scalint.js --doc` rewrites the table between the markers.
The model, the rules and the limits are in [`SCA.md`](SCA.md).

<!-- sca:begin -->
| Module | Status | Note |
|---|---|---|
| BN | none | arithmetic only, no long-term secret. mp_crypto_bn_modexp_blind scans a fixed-width blinded exponent for RSA; the low words of that accumulator are host leakage probes. ECDSA blinds its own operands. |
| CIPHER | none | dispatch only |
| AES | masked | Boolean shares of the state and of every round key. SubBytes and InvSubBytes are the Boyar-Peralta circuit (32 ANDs) through mp_crypto_mask_and; ShiftRows, MixColumns and AddRoundKey are share by share, and the schedule's SubWord uses the same circuit. Shares are refreshed at every block. Public input enters as (block, 0) and is refreshed; the public block is unmasked at the end. mp_crypto_aes_block_shares keeps the block masked for GCM, CCM, XTS and CBC decryption. Hardware only with MP_ARCH_AES_SCA. First order; fails closed without entropy. |
| CHACHA20 | masked | Key words and the 16-word state are Boolean shares through all 20 rounds. Each 32-bit addition is mp_crypto_mask_add; xor and rotations run share by share. Counter, nonce and constants enter as (word, 0). The key is stored as shares and refreshed on every update and on every block. The keystream is recombined only in the xor that writes the caller's buffer. |
| XTS | masked | T = E_K2(i) is two Boolean shares, refreshed by the masked AES block. Multiplication by alpha is linear and runs share by share. The data block enters as (P ^ T0, T1); the ciphertext is unmasked only after the XOR with both tweak shares. Ciphertext stealing mixes public ciphertext bytes. The fuse path mp_crypto_xts_crypt is not masked (key inside the accelerator). Fails closed without entropy. |
| CT | none | helpers, no secret of their own |
| FUSE | none | slot roles; a fused key never leaves the hardware |
| HASH | none | dispatch only |
| BLAKE2 | masked | Keyed BLAKE2s and keyed BLAKE2b: the key block and the chaining value are Boolean shares through every compression. The key is masked a byte at a time, or accepted already shared. G additions are mp_crypto_mask_add (s) or mp_crypto_mask_add64 (b). xor and rotations run share by share. update() takes a public message as (byte, 0). update_secret() and update_shares() share the message. final() recombines the digest; final_shares() can leave it shared. Public unkeyed hashing is not masked. init_secret() is unkeyed BLAKE2b with a masked chaining value and the same domain. An accelerator (MP_ARCH_BLAKE2, used as MP_ARCH_BLAKE2S) is unkeyed BLAKE2s-256 only. |
| SHA1 | none | public input; keyed uses are HMAC |
| SHA256 | none | public input; keyed uses are HMAC and the masked SHA-256 of MASK |
| SHA384 | none | public input; keyed uses are HMAC and the masked SHA-384 of MASK |
| SHA512 | none | public input; keyed uses are HMAC and the masked SHA-512 of MASK |
| SHAKE | none | public input; secret inputs go through the masked Keccak of MASK |
| KDF | none | dispatch only |
| HKDF | masked | Extract and expand use masked HMAC. The IKM is a masked message. The one-shot PRK stays in shares between the two steps. Extract's PRK and the OKM are unmasked for the caller. No entropy returns 0 and writes nothing. |
| ARGON2 | masked | With MP_CRYPTO_SCA, d, i and id run on Boolean shares. H0, H' and the matrix stay shared: a leak of those early values would be a cheap offline dictionary filter that skips the memory. fBlaMka uses Goubin conversion, a DOM product and masked addition. Argon2i addresses stay a function of the public counters. Argon2d and the data-dependent half of Argon2id recombine one 64-bit word, the first word of the previous block (RFC 9106 section 3.4, _open_ref64), and use it as an address. That word is not passed through mp_ct_public. There is no oblivious scan. Argon2i is the variant to use under SCA. Argon2id's data-dependent half is a filter of about half a pass per guess. The raw tag is recombined only at the caller's buffer, or left shared by mp_crypto_argon2_shares(). PHC verify opens only the equality bit. PIN and password records recombine the raw tag only to feed the fuse HMAC, because that record is bound to the fuse key. The PIN or password is also a clear message of both fuse HMACs; that exposure is covered by the fuse engine, not by this masking. A missing generator does not fall back to the plain compression. Host tests are not a physical assessment. |
| KEM | none | dispatch only |
| FRODO | masked | Decapsulation keeps S as arithmetic shares mod 2^D and s as Boolean shares, and refreshes both on every call. B'S, the message decode, the CDF sampler, re-encryption and the ciphertext comparison stay on shares; masked Keccak absorbs mu' and the key that becomes the shared secret. Only the shared secret is unmasked. The Fujisaki-Okamoto bit stays masked and selects k or s with a masked AND. Key generation keeps S as arithmetic shares from the sampler and s as Boolean shares; only B is opened. With MP_CRYPTO_SCA_ENCAPS, encapsulation keeps mu and the noise on shares and opens the ciphertext and the shared secret. mp_crypto_frodo_encaps_rng builds mu as two shares and never combines them; the salt stays in the clear. mp_crypto_frodo_encaps still receives mu in the clear and splits it. Without MP_CRYPTO_SCA_ENCAPS encapsulation stays unmasked. MP_CRYPTO_SCA_SHUFFLE reorders the masked CDF samples (within a chunk that fits in the four-row buffer), the 64 decode and encode coefficients, the ciphertext comparison and the rows and columns of the matrix products. A row of A is generated when its turn comes. Outputs do not change and the scratch figure does not grow. Still in the clear: matrix A and seedA, the opened public key and ciphertext, the salt, the shared secret returned to the caller, and encapsulation when MP_CRYPTO_SCA_ENCAPS is off. mp_crypto_frodo_decaps_to commits the refreshed shares into a second buffer. The fuse path is unchanged. First order. |
| HQC | masked | HQC-KEM v5.1. Decapsulation stores seed_kem as two Boolean shares and refreshes them on every call. seed_pke, sigma and seed_dk are re-derived with masked Keccak and are not stored. y is the first fixed-weight sample of seed_dk: a fixed budget of 4*omega three-byte candidates, the rejection decision on shares, and the secret byte offset of x is not opened. u*y is the two products u*y0 and u*y1. v-u*y stays shared. Reed-Muller gathers bits with the v5.1 byte reversal, maps each bit to a +/-1 arithmetic share, runs the Hadamard transform share by share, and selects the peak with masked comparisons. Reed-Solomon syndromes are linear over GF(2^8) with polynomial 0x11B. Berlekamp and the message-only correction use an ISW field product; the batch inverse replaces a zero through mp_crypto_mask_zero_mask and never indexes a table by a share. Re-encryption samples r2, e and r1 on shares. The ciphertext check stays masked and selects K' or K_bar; only the 32-byte shared secret is unmasked. The stored key is seed0 \|\| seed1 \|\| ek. ek is a public cache and is not exported. mp_crypto_hqc_priv_export returns seed_kem. mp_crypto_hqc_decaps_to writes the refreshed shares and the same ek into a second buffer. Key generation samples y then x on shares and opens seed_ek and s. With MP_CRYPTO_SCA_ENCAPS, encapsulation keeps the message on shares and opens the ciphertext and the shared secret. mp_crypto_hqc_encaps still receives the message in the clear and splits it. mp_crypto_hqc_encaps_rng keeps the message as two shares; the salt is drawn in the clear. Without the option encapsulation stays unmasked. MP_CRYPTO_SCA_SHUFFLE reorders support2 slots before collision repair, Reed-Muller symbols, syndromes, Chien positions and the ciphertext comparison. Rejection trials and Berlekamp stay in order. No entropy fails the operation and writes nothing. The fuse path is unchanged. First order. |
| MLKEM | masked | Decapsulation keeps s_hat as two arithmetic shares mod q and z as two Boolean shares. The refreshed shares are computed in scratch and copied back in one pass at the end of a successful call. The inner product, NTT and noise are linear, one share across the polynomial then the other. Compress_1 and the re-encryption comparison are an a2b_q conversion plus a masked range test. The equality bit stays masked: an all-ones or all-zero Boolean mask selects K' or J(z\|\|c) share by share, and only the shared secret is unmasked for the caller. G, the CBD PRF and J run on the masked Keccak. Key generation keeps s as arithmetic shares from the masked CBD through the NTT and stores them; t is opened into the public key. d and sigma stay Boolean shares through the masked Keccak. z is split immediately. Encapsulation does not touch the long-term secret. It stays unmasked unless MP_CRYPTO_SCA_ENCAPS is set, in which case it is the masked re-encryption and opens K and the ciphertext. mp_crypto_mlkem_encaps still receives m in the clear. mp_crypto_mlkem_encaps_rng keeps the two shares and does not form m on that path. With MP_CRYPTO_SCA_SHUFFLE, Compress_1, the ciphertext comparison, CBD and the message-bit conversion use one mask-generator permutation per polynomial. The NTT stays ordered. rho, t, K, the ciphertext and the shared secret handed to the caller are still opened. mp_crypto_mlkem_decaps_to commits the refreshed shares into a second buffer. The fuse path is the accelerator's and is not masked. First order only; a biased mask or a higher-order attack is outside this. |
| RSAKEM | blinded | Exponent blinding of dp and dq is mandatory in every build. Base blinding is mandatory under MP_CRYPTO_SCA and follows MP_CRYPTO_RSA_BLINDING otherwise. The stored d is d mod lambda(n) and is not exponentiated. m1 and m2 are fresh values in [2^32, 2^64); under MP_CRYPTO_SCA they and r come from one mask generator, otherwise from mp_crypto_rng_bytes. The scan is len(p)+64 bits. The private key is only read. A failed draw returns NO and does not write the secret. Garner sees residues multiplied by the secret base blind r when base blinding is on. The z^e check stays. Generated primes are 3 (mod 4), so v2(p-1) = 1 and every bit of dp except the lowest is hidden. Residual: after unblinding, that check and the KDF of z see the secret integer; an existing key with v2(p-1) > 1 still exposes those bits of dp, because every exponent congruent to dp modulo (p-1) shares them; encapsulation and key generation are unchanged; the fuse path is the accelerator and is unchanged. |
| X25519 | blinded | Projective re-randomisation of the Montgomery ladder, refreshed every step. Each secret scalar multiplication (keypair, encaps, decaps) starts at (λu : λ). After every conditional swap the step multiplies (X2, Z2) by a fresh non-zero field element and (X3, Z3) by another: four field multiplications and two 32-byte mask-generator draws per step. The scalar is split per 32-bit word before the clamp; clearing is an AND on both shares and the set bit is one XOR into share 0. Before each of the 255 bits, mp_crypto_mask_refresh runs on the word that holds it: 255 extra mask words per ladder, on top of the two 32-byte draws per step. b_i XOR b_{i-1} is two cswaps, one share then the other. No k+r*order blinding, so low-order and twist inputs stay the RFC 7748 value. Fails closed without entropy: keypair, encaps and decaps write nothing, and the raw ladder writes 32 zero bytes. The stored private key stays 32 clear bytes. Coins are the clear API input, split at each ladder and not recombined. Fuse path unchanged. Residual: the caller scalar, seed, coins and stored private key are clear; the final affine u is public and the KDF runs on that clear DH output; first order only; the previous bit is two 1-bit shares held for one step. |
| X448 | blinded | Projective re-randomisation of the Montgomery ladder, refreshed every step. Each secret scalar multiplication (keypair, encaps, decaps) starts at (λu : λ). After every conditional swap the step multiplies (X2, Z2) by a fresh non-zero field element and (X3, Z3) by another: four field multiplications and two 56-byte mask-generator draws per step. The scalar is split per 32-bit word before the clamp; clearing is an AND on both shares and the set bit is one XOR into share 0. Before each of the 448 bits, mp_crypto_mask_refresh runs on the word that holds it: 448 extra mask words per ladder, on top of the two 56-byte draws per step. b_i XOR b_{i-1} is two cswaps, one share then the other. No k+r*order blinding, so the RFC 7748 value and the all-zero rejection are unchanged. Fails closed without entropy: keypair, encaps and decaps write nothing, and the raw ladder writes 56 zero bytes. The stored private key stays 56 clear bytes. Coins are the clear API input, split at each ladder and not recombined. Fuse path unchanged. Residual: the caller scalar, seed, coins and stored private key are clear; the final affine u is public and the KDF runs on that clear DH output; the all-zero rejection opens that public output; first order only; the previous bit is two 1-bit shares held for one step. |
| LOCK | none | no secret |
| MAC | none | dispatch only |
| HMAC | masked | Key schedule (post-ipad state and opad block) stored as Boolean shares and refreshed at each use. Compressions are masked SHA-1, SHA-256, SHA-384 and SHA-512. The message is public and the tag is unmasked. BLAKE2s, BLAKE2b and SHA3 are refused under MP_CRYPTO_SCA. The fuse path is unchanged (key in hardware). An accelerator runs only with MP_ARCH_HMAC_SCA. |
| POLY1305 | none | one-time key: a key is never used on two messages, so there is nothing to average |
| MASK | none | the masking itself |
| MODE | none | dispatch only; the mode holds no key |
| CBC | masked | Encryption XORs the public chaining value into the block and runs the masked cipher. Decryption runs the masked inverse cipher, XORs the public chaining value into one share, and unmasks the plaintext at the output. A block fails closed without entropy. First order. |
| CCM | masked | The CBC-MAC chaining value is two Boolean shares across every masked AES block. A public block is XORed into one share. CTR keystream is produced by the masked cipher and unmasked before the XOR. open() XORs it into a 16-byte scratch for the MAC, then into the caller buffer only after the tag matches. The tag is unmasked at the end. Fails closed without entropy. First order. |
| CHACHA20_POLY1305 | masked | The long-term key stays in ChaCha20 Boolean shares through every block, refreshed on each call. Block 0 is recombined into the one-time Poly1305 key because that key is used once; Poly1305 itself is unmasked. The tag is public. |
| CTR | masked | Each counter block is a masked AES encryption. The keystream is unmasked at the output and XORed into the data. The counter itself is public. Init fails closed without entropy. First order. |
| GCM | masked | H = E_K(0) and the running GHASH value Y are two Boolean shares. GF(2^128) multiplication of two shared operands is ISW: the four products, with the cross terms blinded by mp_crypto_mask_fill. Public blocks are XORed into one share of Y. The tag is unmasked at the end. E_K(J0) is a masked block. CTR keystream is unmasked before the XOR into the payload. Fails closed without entropy on seal and open. First order. |
| RNG | none | the generator state changes at every draw |
| HMAC_DRBG | none | the state is updated after every draw: no fixed secret meets many known inputs |
| HSM | none | hardware entropy source |
| SELFTEST | none | known-answer data only |
| SIGN | none | dispatch only |
| ECDSA_P256 | blinded | Signing, key generation and import. The stored key is additive shares d0, d1 mod n, Boolean shares of int2octets(d), and the public key. RFC 6979, including the section 3.6 hedge, is HMAC-SHA-256 on Boolean shares of K, V and that encoding. Each candidate is compared in shares; only the accept bit is unmasked. The accepted nonce is converted with mp_crypto_mask_b2a_wide (x = k0 + k1 - 2^(256+64)); each share is reduced mod n and the public offset is subtracted from one share, so k is not formed. R = k0*G + k1*G, each a 288-bit ladder of share+m*n on a Jacobian base (λ^2 x : λ^3 y : λ). Inversion opens t = (k0+k1)*b mod n with b random, then multiplies by b again. s multiplies the stored shares. Key generation and import split the seed or raw scalar into Boolean shares immediately, reduce with the same conversion, and rebuild int2octets(d) by a masked addition and a conditional subtraction of n; the select uses mp_crypto_mask_zero_mask and is not opened. The public key is d0*G + d1*G. Import opens only the bit 0<d<n. Key generation opens only the bit that the reduced scalar is 0. sign() commits refreshed shares into priv; sign_to() commits them into a second buffer and does not write priv. MP_CRYPTO_SCA_SHUFFLE reorders the two ladders, the two products r*d_i, and the per-limb arithmetic-to-Boolean conversions. Field products stay in limb order: each product feeds a carry. No entropy fails closed and writes nothing. Export adds the shares. t = k*b is opened; k and d are not. Verification of a supplied signature is not blinded. Fuse path unchanged. First order only. |
| ED25519 | blinded | Import and signing, and the nonce is hedged. The stored key is a0 \|\| a1 (additive mod L) \|\| prefix0 \|\| prefix1 (Boolean) \|\| A. Import and keypair run masked SHA-512 of the seed once, clamp on the shares, then mp_crypto_mask_b2a_wide at 255 bits: x = x0 + x1 - 2^(255+64) over the integers. Each share is reduced mod L and the public offset is subtracted from one, so a is not recombined. A = a0*B + a1*B. The seed is not stored. Each signature refreshes a0 += r, a1 -= r mod L and prefix0 ^= m, prefix1 ^= m in scratch. sign writes those shares back into priv in one pass on success. sign_to writes them into priv_out and does not write priv; overlap is refused and failure writes nothing. Without SCA, sign_to copies the seed. r = SHA-512(Z \|\| prefix \|\| 0^64 \|\| M) stays on Boolean shares through b2a_wide at 512 bits (19 words) and the same public-offset reduction, so r is not formed. R = r0*B + r1*B. When MP_CRYPTO_SCA_SHUFFLE is on, the two share reductions, the two base multiplications and the two products k*ai run in an order from mp_crypto_mask_shuffle. Each multiplication is one share plus a random 32-bit multiple of L, as a fixed 288-bit scalar, on extended coordinates scaled by a random field element. s = r0 + r1 + k*a0 + k*a1 mod L, accumulated so that neither r nor k*a is a standalone sum; only s is opened. H(R \|\| A \|\| M) is public and stays unmasked. Opened values are A, R, s and that digest. The integer shares are independent of the secret up to 2^-64. Fails closed without entropy: no signature, and priv and priv_out stay as they were. Signatures are not RFC 8032 deterministic while SCA is on; they still verify, and A matches the RFC 8032 public key of the seed. Verification and the fuse path are unchanged. First order only. |
| LMS | partial | The LM-OTS seed derivation H(I \|\| q \|\| i \|\| 0xff \|\| SEED) and the C derivation H(I \|\| q \|\| u16str(0xfffd) \|\| 0xff \|\| SEED) run on masked SHA-256, with I and SEED as fresh Boolean shares per signature and per keygen. A 32-byte keygen seed derives I as the first 16 bytes of SHA-256(SEED \|\| u16str(0xffff) \|\| 0xff) on that masked hash and opens it. A 48-byte seed supplies I beside SEED. SEED does not enter plain SHA-256. C is opened because the signature carries it. MP_CRYPTO_SCA_HASHSIG defaults to 0 in lms.h; the setting belongs on MASK. At 1, x[i] stays shared and each chain step below the revealed coefficient stays on masked SHA-256; the signer opens the signature element. Full chains of the other leaves are opened at the chain end, then D_PBLC, the leaf hash and the Merkle tree stay on plain SHA-256. At 0 those chain and Merkle hashes stay on plain SHA-256. A missing entropy source fails the signature before q advances and before persist, and fails key generation before it writes the key. The fuse path is not masked. Host gcc -O2, clock(), seed 0x11, message miniPhi, one key generation and one signature: plain 0.087 s + 0.085 s, option 0 is 0.176 s + 0.180 s (about 2 times), option 1 is 22.827 s + 23.182 s (about 267 times). |
| MLDSA | masked | First-order Boolean and arithmetic shares. The stored key is rho \|\| K0 \|\| K1 \|\| tr \|\| s1_0 \|\| s1_1 \|\| s2_0 \|\| s2_1 \|\| t0_0 \|\| t0_1. K0 XOR K1 is K. Each polynomial share is 3 bytes per coefficient in [0, q). Key generation splits xi into Boolean shares and hashes it with masked SHAKE-256. rho is opened (it is public). rho' and K stay shares. ExpandS runs on masked SHAKE-256. The eta sampler opens only its accept bit: for eta 2 a reject means the nibble was 15, for eta 4 that it was in 9..15. The coefficient stays shared. t = A*s1 + s2 is computed share by share in the NTT domain. Power2Round opens t1 into the public key and keeps t0 as shares. tr = H(pk) is public. Import splits a FIPS 204 key; it does not open it. Export recombines (add mod q, XOR of K) and declassifies before the FIPS packer, so the exported bytes are in the clear. That is the point of export. Signing copies the key into scratch, refreshes every share, and writes the scratch back once on success. sign_to writes that copy to a second buffer and leaves the input key unchanged. y comes from a masked SHAKE-256 of K\|\|rnd\|\|mu (rnd and mu are not long-term secrets) and ExpandMask, bits converted with b2a_q. c*s1, c*s2, c*t0, w = A*y and z = y + c*s1 stay on shares; the NTT is share by share because it is linear and A and c are public. HighBits is a2b_q plus masked arithmetic and stays on Boolean shares. w1Encode(w1) is absorbed, still shared, into a masked SHAKE-256 together with mu (public). c~ is opened only after the squeeze. It is in the signature when the iteration is accepted. A rejected iteration reveals c~ as well: it is a hash, and w1 itself is not opened (Azouaoui et al., CHES 2023; Migliore et al., ACNS 2019, opened w1 before this hash). MakeHint compares HighBits on Boolean shares and does not open the bit. The hint weight is an arithmetic sum of those bits and is compared with omega by a masked subtraction; that bit is OR'd with the \|\|c t0\|\| decision and only the combined bit is opened. Hint bits are opened only when the iteration is accepted, because the signature carries them. The r0 check and the norm checks open only the decision bit. z is opened only when the signature is accepted. With MP_CRYPTO_SCA_SHUFFLE (default 1) the coefficient loops of HighBits, the z norm, LowBits, MakeHint and Power2Round run in an order drawn from the mask RNG. The signature bytes do not change. b2a_q opens one uniform value independent of the secret. Same rnd, same signature as the unmasked path. No mask entropy: keygen, import, export and sign return failure and write nothing. The message, the hedged rnd, mu, ExpandA, the accepted signature and the fuse path stay in the clear. The fuse path is the accelerator's, unchanged. Level 2 static data, measured with size on one gcc -O2 host translation unit of this file plus SHAKE, the constant-time helpers and the lock, is 230564 bytes with MP_CRYPTO_SCA and 175236 without it. The same measurement at level 5 with MP_CRYPTO_SCA is 499876 bytes, which is the RAM setting maximum. |
| RSA | blinded | Exponent blinding of dp and dq is mandatory in every build. Base blinding is mandatory under MP_CRYPTO_SCA and follows MP_CRYPTO_RSA_BLINDING otherwise. The stored d is d mod lambda(n) and is not exponentiated. Each private call uses dp' = dp + m1*(p-1) and dq' = dq + m2*(q-1) with fresh m1, m2 in [2^32, 2^64), scanned at len(p)+64 bits. Under MP_CRYPTO_SCA the masks and r come from one mask generator; otherwise from mp_crypto_rng_bytes. A failed draw refuses the signature. Garner recombines residues already multiplied by the secret base blind r when base blinding is on. The s^e check stays. Generated primes are 3 (mod 4), so v2(p-1) = 1 and the multiple of (p-1) hides every bit of dp except the lowest. Residual: that check and the multiply by r^{-1} see the unblinded signature, which is the public output; an existing key with v2(p-1) > 1 still exposes those bits of dp, because every exponent congruent to dp modulo (p-1) shares them and a second exponentiation cancelling an additive tweak would reveal the tweak; key generation's gcd is fixed-iteration and one-time; the fuse path is the accelerator and is unchanged. |
| SLH | partial | PRF (SHA-256 of PK.seed, ADRS and SK.seed) and PRF_msg (HMAC-SHA-256 under SK.prf) run on masked SHA-256 with fresh Boolean shares per signature. R is opened because the signature carries it. MP_CRYPTO_SCA_HASHSIG defaults to 0 in slh.h; put the setting on MASK so an LMS-only build can turn it on. At 1, WOTS+ steps below the revealed position and FORS secret leaves stay on that masked hash, starting from the PRF shares, and a value is opened only when it is published (a signature field, an authentication-path node, or the public root). H_msg, pkFromSig of published signature bytes, and the fuse path stay on plain SHA-256. At 0 the chains and trees stay on plain SHA-256. opt_rand stays hedged. Host gcc -O2, clock(), seed 0x11, message miniPhi, one key generation and one signature: plain 0.169 s + 1.237 s, option 0 is 3.103 s + 31.206 s (about 24 times), option 1 is 47.787 s + 362.582 s (about 292 times). |
<!-- sca:end -->
