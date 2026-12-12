/* cttaint-sca */
/* Same SLH harness with MP_CRYPTO_SCA_HASHSIG=1. config/cttaint.js adds
 * -DMP_CRYPTO_SCA=1 and does not pass this define, so it has to live in
 * the source. The body is common/test/cttaint/slh.c.
 */
#define CTTAINT_SLH_HASHSIG 1
#include "slh.c"
