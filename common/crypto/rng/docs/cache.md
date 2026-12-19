# Tail cache and security domains

## Two APIs, two DRBG contexts

| API | Domain | Cache | Intended use |
| --- | --- | --- | --- |
| `mp_crypto_rng_bytes()` or `mp_crypto_rng_bytes_ex(..., 0)` | Strong | None | Wallet keys, private keys, tokens, cryptographic nonces and other secrets |
| `mp_crypto_rng_bytes_ex(..., MP_CRYPTO_RNG_FLAG_NONCRITICAL)` or `mp_crypto_rng_noncritical_bytes()` | Non-critical | Unconsumed tail only | Non-sensitive identifiers, test data and other uniqueness-only needs |

The non-critical context is a separate `mp_crypto_hmac_drbg_t`. It receives the same combined seed material as the strong context but uses the personalization string `miniPhi/RNG/noncritical-v1`; the strong context keeps its existing empty personalization. Outputs are therefore domain-separated even though entropy collection is shared.

The non-critical API is **not suitable for keys, tokens, nonces or other security-sensitive output**. Unknown flags return `FALSE`.

## Tail capture

`mp_crypto_hmac_drbg_generate_ex()` extends Generate with an optional tail output. The tail is copied from the last `V` **before** the final Update. The existing `mp_crypto_hmac_drbg_generate()` is a wrapper around the extended function with no tail output, so its behavior is unchanged.

For a 40-byte SHA-256 request:

- 40 bytes are returned immediately;
- the remaining 24 bytes of the second `V` are captured as tail;
- the final Update runs normally.

The tail is at most `digest_size - 1` bytes. An exact digest-multiple request produces an empty tail.

## FIFO cache rules

The non-critical path stores only `V[n .. digest_size-1]`, never bytes already copied to the caller. Later calls drain the cache in FIFO order before calling Generate again. Consumed bytes are wiped as they are copied out.

Example with SHA-256:

1. A 40-byte call returns 40 bytes and caches 24.
2. An 8-byte call returns the first 8 cached bytes without calling Generate.
3. A 32-byte call drains the remaining 16, then calls Generate for 16 and caches the new 16-byte tail.

The cache is wiped on every successful non-critical init/reseed and on `mp_crypto_rng_stop()`. Start also wipes it. Stop rejects draws immediately through `stopping` and the non-critical ready flag.

## Reseed accounting

The non-critical draw counter increments only when `mp_crypto_hmac_drbg_generate_ex()` is actually called. A cache-only call does not increment it, but still checks the age-based reseed policy and can wake the task. The task reseeds both contexts with the same combined seed and no additional input. The non-critical personalization string is applied only during instantiation; domain separation is preserved by the different initial `K`/`V` states.

Consequently, `MP_CRYPTO_RNG_RESEED` counts Generate operations on the non-critical path, not application calls that merely drain the cache.

## Security tradeoff

Cached tail bytes are already determined by the previous `V`. Reading the cache can reveal output before the application receives it and keeps output-dependent data alive longer. This is an extension of the standard per-call Generate behavior and is why the cache is restricted to the explicitly non-critical domain.

The strong domain keeps the standard path without a tail cache and preserves its existing backtracking behavior. Domain separation prevents non-critical callers from sharing state or cached output with strong callers.

On the non-critical path, a failure after a cache drain can leave an output prefix written. Callers must never use output unless the return value is `TRUE`.

## Measured host example

For 16-byte requests with SHA-256 and reseed 256, two active 2-second host runs measured:

| Path | Active draws/s | Active MiB/s |
| --- | ---: | ---: |
| Strong, no cache | 134 973 | 2.06 |
| Non-critical, tail cache | 263 040 | 4.01 |

The non-critical path was about **1.95× faster**, close to the expected factor of two because every other 16-byte call can be satisfied from cache. These are simulated-source host measurements, not a target performance guarantee.

`test/cache.c` checks the extended API, standard-output compatibility, FIFO drainage, consumed-byte wipes, domain separation, unknown flags, and reseed/stop wipes.
