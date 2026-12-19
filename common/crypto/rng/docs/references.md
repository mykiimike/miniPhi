# References and source map

## Normative and algorithm references

| Reference | Use in this module | Official source |
| --- | --- | --- |
| **NIST SP 800-90A Rev. 1**, especially §10.1.2 | HMAC-DRBG construction: `K`/`V`, init, reseed, Generate and the final Update | [DOI](https://doi.org/10.6028/NIST.SP.800-90A) · [PDF](https://nvlpubs.nist.gov/nistpubs/SpecialPublications/NIST.SP.800-90A.pdf) |
| **NIST SP 800-90B**, especially §4.4 | Entropy-source health tests: repetition count and adaptive proportion tests, plus startup testing | [DOI](https://doi.org/10.6028/NIST.SP.800-90B) · [PDF](https://nvlpubs.nist.gov/nistpubs/SpecialPublications/NIST.SP.800-90B.pdf) |
| **FIPS 180-4**, Secure Hash Standard | SHA-1 and SHA-2 algorithms, digest sizes and block sizes used by the DRBG | [DOI](https://doi.org/10.6028/NIST.FIPS.180-4) · [PDF](https://nvlpubs.nist.gov/nistpubs/FIPS/NIST.FIPS.180-4.pdf) |
| **RFC 2104**, HMAC: Keyed-Hashing for Message Authentication | The keyed HMAC construction used as the DRBG mixer | [RFC Editor](https://www.rfc-editor.org/rfc/rfc2104.html) · [DOI](https://doi.org/10.17487/RFC2104) |
| **RFC 4231**, HMAC-SHA-224/256/384/512 test vectors | Known-answer vectors used by `test/sca.c` | [RFC Editor](https://www.rfc-editor.org/rfc/rfc4231.html) · [DOI](https://doi.org/10.17487/RFC4231) |

### What the standards do — and do not — settle

- **SP 800-90A defines the construction, not our default interval.** The local default of 256 draws is a policy choice, well below the implementation limit of 2^20 generates and the standard limit of 2^48 requests.
- **SP 800-90B health tests detect failures; they do not prove min-entropy.** Target characterization remains necessary before trusting ADC or jitter for keys.
- **The strong API keeps the standard Generate path.** The non-critical tail cache is an application-level extension for uniqueness-only workloads, not a claim of a different NIST DRBG algorithm.
- **RFC 2104 and FIPS 180-4 define primitives, not system policy.** Source selection, fallback warnings, cache usage and reseed scheduling remain local security decisions.

## Source map

| Question | Implementation to read |
| --- | --- |
| How do start, first seed, draws, reseeds and stop work? | `common/crypto/rng/index.c` and `docs/architecture.md` |
| How are `K` and `V` initialized and updated? | `common/crypto/rng/hmac_drbg/hmac_drbg.c` and `docs/hmac-drbg.md` |
| Where are HSM health tests, locking and the failure window? | `common/crypto/rng/hsm/hsm.c` and `docs/hsm.md` |
| How are ADC samples accepted or refused? | `_mp_crypto_rng_noise()` in `common/crypto/rng/index.c` and `docs/adc.md` |
| How are counter deltas sampled and checked? | `_mp_crypto_rng_jitter()` in `common/crypto/rng/index.c` and `docs/jitter.md` |
| How are healthy sources combined? | `_mp_crypto_rng_reseed()` in `common/crypto/rng/index.c` and `docs/overview.md` |
| How does the non-critical tail cache work? | `_mp_crypto_rng_noncritical_draw()` in `common/crypto/rng/index.c` and `docs/cache.md` |
| Where are the architecture counters implemented? | `arch/esp32/c6/clock.c`, `arch/rp2/rp2350/clock.c`, `arch/rp2/cpu.c`, `arch/stm32/f1/clock.c`, `arch/stm32/f4/clock.c` |
| Where are nonce and domain-separation rules documented? | `docs/security.md` and `docs/cache.md` |

## Validation references

| Evidence | Files |
| --- | --- |
| DRBG known-answer and boundary tests | `common/crypto/rng/hmac_drbg/test/vec.c` |
| HSM health, sliding-window and concurrency tests | `common/crypto/rng/hsm/test/health.c` |
| Source combination and fallback tests | `common/crypto/rng/test/fallback.c`, `test/combiner.c`, `test/policy.c` |
| Hash selection and missing-hash tests | `common/crypto/rng/test/hash.c`, `test/hashmiss.c` |
| Jitter and counter-read-failure tests | `common/crypto/rng/test/jitter.c` |
| Tail API and cache lifecycle tests | `common/crypto/rng/test/cache.c` |
| Stop/start and concurrent-stop tests | `common/crypto/rng/test/lifecycle.c` |
| Ten-second throughput and robustness soak | `common/crypto/rng/test/soak.c` |

These tests validate implementation behavior. They do not replace the target entropy characterization listed as remaining work in `security.md`.
