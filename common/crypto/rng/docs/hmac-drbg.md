# {{phi.label}}

{{prose phi.description}}

## Context

The caller owns an `mp_crypto_hmac_drbg_t` when using the generic interface. The running RNG module keeps one static instance shared by its callers. The context contains:

| Field | Meaning |
| --- | --- |
| `algo` | Selected hash algorithm; null before init and after free |
| `key` | HMAC key `K`, one digest long |
| `v` | Chaining value `V`, one digest long |
| `reseed` | Successful generates since the last init or reseed |

[[mp_crypto_hmac_drbg_free()]] wipes the complete context, including the key.

## Init and Update

[[mp_crypto_hmac_drbg_init()]] validates the hash and input spans, sets `K` to zero bytes and `V` to `0x01` bytes, then applies the DRBG Update function to entropy, nonce, and personalization data.

For nonempty provided data, Update computes:

```text
K = HMAC(K, V || 0x00 || provided_data)
V = HMAC(K, V)
K = HMAC(K, V || 0x01 || provided_data)
V = HMAC(K, V)
```

With no provided data, the `0x01` step is skipped. This keyed Update is the mixer used for init, reseed, additional input, and the post-generate state update.

For generic callers, a null entropy pointer reads the HSM through [[module:CRYPTO_RNG_HSM]]. An explicit buffer is deterministic seed material. An explicitly supplied but empty entropy buffer is refused.

For the running generator, init is distinct from [[mp_crypto_rng_start()]]: start only resets state and creates the task. On the first task seed, the ready flag is clear, so the combiner calls DRBG init with the combined explicit buffer rather than reseed. HSM, ADC, and optional jitter sampling all happen before that final call. Generic callers can initialize their own contexts directly and may still use the null-entropy HSM convention.

## Generate

[[mp_crypto_hmac_drbg_generate()]] optionally mixes additional input, then repeatedly computes `V = HMAC(K, V)` and copies digest-sized chunks to the output. A final Update provides backtracking resistance, and the generate counter increments.

Generate returns `FALSE` when the context is not started, the request is empty or exceeds `MP_CRYPTO_HMAC_DRBG_MAX` (2^16 bytes), the input spans are invalid, or the reseed counter has passed the implementation limit of 2^20 generates. The output is left unchanged on these failures.

Prediction resistance is not provided by this interface: Generate does not obtain fresh entropy itself. The outer RNG task supplies fresh combined seed material on its own schedule.

## Extended Generate and tail capture

[[mp_crypto_hmac_drbg_generate_ex()]] accepts an optional tail buffer and length. When the last output block is shorter than the digest, it copies the unconsumed bytes `V[n .. digest_size-1]` to that buffer **before** the final Update. The tail is at most `digest_size - 1` bytes and its length is zero for an exact digest-multiple request or on failure.

[[mp_crypto_hmac_drbg_generate()]] remains a wrapper with null tail arguments, so existing callers keep the standard behavior. The running non-critical domain uses the extended form to populate its FIFO tail cache; the strong domain continues to use the standard form.

## Reseed

[[mp_crypto_hmac_drbg_reseed()]] mixes new entropy and optional additional input through Update and resets the generate counter to one. On failure, the context is unchanged. Generic callers may pass null entropy to read one HSM digest; the running combiner instead passes its explicit combined buffer.

## Hash choice

`MP_CRYPTO_RNG_HASH` selects the running generator's hash. `AUTO`, the default, picks SHA-256 when usable and otherwise the first usable registered hash. A named hash that is absent or fails the HMAC-DRBG size checks refuses the seed with one warning instead of selecting a fallback hash.

The selected algorithm pointer remains fixed in the context until free and restart. The hash must satisfy `size <= block <= MP_CRYPTO_HASH_BLOCK_MAX` and fit `MP_CRYPTO_HASH_SIZE_MAX`. NIST approves HMAC-DRBG with SHA-1, SHA-256, SHA-384, and SHA-512. Other registered hashes run the same construction but are not thereby NIST-approved DRBGs.

## SCA recursion avoidance

Masked HMAC obtains mask randomness from [[mp_crypto_rng_bytes()]]. Letting the DRBG call that masked HMAC would make the generator wait on its own output and fail before the first seed. Under `MP_CRYPTO_SCA`, the DRBG therefore computes its HMAC directly over the plain hash instead of calling the masked HMAC path. This is recursion avoidance, not a claim that the DRBG state itself is masked.
