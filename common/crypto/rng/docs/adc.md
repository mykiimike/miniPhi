# ADC entropy

## Purpose and availability

With the default `MP_CRYPTO_RNG_ADC_POLICY=COMBINE`, the ADC source is sampled on every combiner attempt when the target defines `MP_ADC_CHANNEL_TEMP`, including attempts where the HSM is healthy. With `FALLBACK`, it is sampled only when the HSM did not contribute to that attempt; a skipped ADC is not marked as failed. Healthy ADC bytes are concatenated with bytes from the other sampled healthy sources.

The sampler alternates `MP_ADC_CHANNEL_TEMP` and `MP_ADC_CHANNEL_VREF`. It keeps the low byte of each successful `mp_adc_convert()` result; negative results are skipped. A target without a usable temperature channel contributes no ADC bytes.

On RP2350, `MP_ADC_CHANNEL_VREF` is `-1`, so reference-channel conversions fail and only temperature samples contribute. Other targets can provide both channels.

## Sampling and health check

By default, one attempt performs at most `MP_CRYPTO_RNG_SAMPLES` iterations, currently 128. Fewer bytes are collected when conversions fail.

A 256-bit bitmap counts distinct low-byte values across the ADC sample stream. Fewer than `MP_CRYPTO_RNG_LEVELS` distinct values, currently 8, refuses this source:

- the ADC sample buffer is wiped;
- the ADC verdict is failed while other source verdicts remain independent;
- when samples were collected, one warning reports `RNG: the die sensors carry too few levels, source refused`;
- if another source is healthy, the combiner still seeds; otherwise the task retries after 100 ms.

This is a heuristic stuck/flat-source check, not an entropy estimate. It is evaluated on the combined TEMP/VREF stream rather than independently per channel, but its verdict is separate from the HSM and jitter verdicts.

## Combined seed material

Accepted ADC bytes are concatenated with healthy HSM and optional jitter bytes. After all sources have been sampled, the combiner appends once:

- four little-endian bytes of `mp_clock_ticks()`;
- four little-endian bytes of `_mp_crypto_rng_stir`, then increments that counter.

For the initial init, four clock bytes also form the nonce. The combined buffer is passed as explicit entropy to [[mp_crypto_hmac_drbg_init()]] or [[mp_crypto_hmac_drbg_reseed()]]. Seed and nonce buffers are wiped afterwards.

Clock ticks and the stir counter add variation, but they are not treated as validated entropy sources.

## Warning and failure behavior

When ADC fails but another source is healthy, one source-specific warning says that ADC was refused and that the combiner continues with the remaining sources. Whenever a seed completes without HSM entropy, a separate fallback warning says that the result is not fit for long-term keys. Each warning is emitted once per start.

If no source passes, no first seed lands and [[mp_crypto_rng_bytes()]] returns `FALSE`. If an earlier seed exists, a failed reseed leaves the previous DRBG state in place.

The ADC source is not a validated entropy source. See the Security page for the level-test limitations, the cost of the selected sampling policy, and the missing public source-quality API.
