# Usage

## Public API

| Function | Contract |
| --- | --- |
| [[mp_crypto_rng_start()]] | Create and reset the running generator; called by the kernel after task initialization |
| [[mp_crypto_rng_stop()]] | Set `stopping`, reject draws, invalidate the generation, and serialize final publication and the DRBG wipe under the RNG lock; must not be called by the RNG callback or an entropy hook |
| [[mp_crypto_rng_bytes()]] | Draw 1 to `MP_CRYPTO_HMAC_DRBG_MAX` bytes on the strong path without tail cache; return `TRUE` only on success |
| [[mp_crypto_rng_bytes_ex()]] | Extended draw: flags 0 selects the strong path; `MP_CRYPTO_RNG_FLAG_NONCRITICAL` selects the separate non-critical context and tail cache; unknown flags fail |
| [[mp_crypto_rng_noncritical_bytes()]] | Convenience wrapper for the non-critical cached path; never use it for keys, tokens or nonces |
| [[mp_crypto_rng_generator()]] | Return the construction label, currently `HMAC-DRBG` |
| [[mp_crypto_rng_hash()]] | Return the selected hash label, or null when no usable hash is available |

## Drawing bytes

```c
uint8_t secret[32];

if(mp_crypto_rng_bytes(secret, sizeof(secret)) != TRUE) {
	/* The generator is not seeded or the draw failed. Do not use secret. */
}
/* Use secret only after a TRUE return, then wipe it when done. */
mp_crypto_wipe(secret, sizeof(secret));
```

A null pointer, an empty request, an unseeded generator, an oversized request, or a DRBG generate failure returns `FALSE`. Callers must check the return value before using the output.

Before the first seed, this `FALSE` return does not trigger or accelerate initialization. [[mp_crypto_rng_start()]] and the first seed are separate events; the task's initial 100 ms delay and retry schedule control the seed.

The generator state is shared by tasks and cores under its dedicated lock. An interrupt must not call the draw function. Fallback warnings are emitted under that lock before a new seed or reseed becomes visible. The API does not expose the current source mix or per-source health flags; those masks are internal to the combiner. Source and fallback warnings are logs, not a queryable security property.

## Configuration highlights

- `MP_CRYPTO_RNG_HASH` chooses the hash. `AUTO` prefers SHA-256 and then the first usable registered hash; an absent or unusable named hash refuses the seed.
- `MP_CRYPTO_RNG_JITTER` enables cycle-delta sampling only on targets declaring `MP_ARCH_CYCLE_COUNTER`. It is false by default.
- `MP_CRYPTO_RNG_SAMPLES` and `MP_CRYPTO_RNG_LEVELS` control ADC collection and its health threshold. `MP_CRYPTO_RNG_ADC_POLICY=COMBINE` samples ADC whenever available; `FALLBACK` samples it only when HSM did not contribute. Jitter has independent sample, level, and run settings.

The generated Configuration page lists every setting and its range.

## Cache and security domains

The strong API keeps the standard Generate path without a tail cache. The extended non-critical API uses a separate DRBG context with personalization `miniPhi/RNG/noncritical-v1` applied only at init, and a FIFO cache containing only unconsumed tail bytes. Consumed bytes are wiped as they are returned, and reseed/stop wipes the cache. See the Cache page for the security tradeoff and the Generate-based reseed accounting.

## Consumers

- KEM and signature modules use [[mp_crypto_rng_bytes()]] for coins, seeds, blinding values, and related secrets. A failed draw must fail the operation rather than substitute predictable bytes.
- The Cryptography page in `sysinfo` displays the generator and hash labels and draws fresh bytes for its RNG display. It shows `Seeding...` while the draw returns `FALSE`.
- Under `MP_CRYPTO_SCA`, [[mp_crypto_mask_start()]] draws a 32-byte key for a per-operation ChaCha8-based mask generator. `MP_CRYPTO_MASK_ENTROPY` can override that entropy callback; otherwise it uses [[mp_crypto_rng_bytes()]]. Masked operations fail when no entropy is available rather than running unmasked.
- After the first seed, the RNG task attempts [[mp_mem_rekey()]] so memory-pool canaries and free-list links leave their boot key.

The HMAC-DRBG context API in [[module:CRYPTO_RNG_HMAC_DRBG]] is a lower-level interface for callers that need their own deterministic or explicitly seeded generator. It is not a replacement for the shared running generator.
