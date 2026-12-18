/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host vectors. Not linked into the firmware.
 *
 * NIST CAVP KBKDF, CAVS 14.4 / 12.0, CounterMode.zip,
 * FeedbackModenocounter.zip, FeedbackModewzeroiv.zip,
 * PipelineModeWOCounter.zip, PipelineModewithCounter.zip:
 * https://csrc.nist.gov/projects/cryptographic-algorithm-validation-program/key-derivation
 *
 * CAVP supplies FixedInputData already encoded, so these cases pass
 * flags 0, an empty label, and context = FixedInputData. Counter
 * location is BEFORE_FIXED for counter mode and AFTER_ITER for
 * feedback and pipeline, matching SP 800-108r1 sections 4.1 to 4.3.
 *
 * The SPEC cases use Label || 0x00 || Context || [L]_2 with [L]_2 the
 * bit length. Empty label and empty context are included.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA1
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_CIPHER_AES
#define MP_CRYPTO_AES_BITS 256
#define SUPPORT_COMMON_CRYPTO_MAC_CMAC
#define SUPPORT_COMMON_CRYPTO_KDF_SP800108
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha1.h>
#include <crypto/sha256.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/aes.h>
#include <crypto/cmac.h>
#include <crypto/sp800108.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/sha1/sha1.c"
#include "../../../hash/sha256/sha256.c"
#undef ROR
#include "../../../hash/sha512/sha512.c"
#undef ROR
#include "../../../hash/sha384/sha384.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../../../cipher/aes/aes.c"
#include "../../../mac/cmac/cmac.c"
#include "../sp800108.c"

static int hex(const char *s, uint8_t *out, unsigned int n) {
	unsigned int i;
	unsigned int v;

	for(i = 0; i < n; i++) {
		if(sscanf(s + 2u * i, "%2x", &v) != 1)
			return(0);
		out[i] = (uint8_t)v;
	}
	return(s[2u * n] == 0);
}

static int match_cavp(const char *prf, unsigned int mode, unsigned int r, const char *ki, const char *iv, const char *fixed, const char *ko, unsigned int L) {
	uint8_t kdk[64], ivb[64], ctx[64], expect[64], out[64];
	unsigned int kilen, ivlen, ctxlen;

	kilen = (unsigned int)strlen(ki) >> 1;
	ivlen = iv ? (unsigned int)strlen(iv) >> 1 : 0;
	ctxlen = (unsigned int)strlen(fixed) >> 1;
	if(kilen > sizeof(kdk) || ivlen > sizeof(ivb) || ctxlen > sizeof(ctx) || L > sizeof(out))
		return(0);
	if(!hex(ki, kdk, kilen) || !hex(fixed, ctx, ctxlen) || !hex(ko, expect, L))
		return(0);
	if(ivlen && !hex(iv, ivb, ivlen))
		return(0);
	if(mp_crypto_sp800108(prf, mode, r, 0, kdk, kilen, NULL, 0, ctx, ctxlen, ivlen ? ivb : NULL, ivlen, out, L) != L)
		return(0);
	return(memcmp(out, expect, L) == 0);
}

int main(void) {
	uint8_t out[64], held[32], kdk[32];
	uint8_t spec[32], empty[16];
	unsigned int i;

	/* CAVS 14.4 KDFCTR_gen.rsp [PRF=HMAC_SHA256][CTRLOCATION=BEFORE_FIXED][RLEN=8_BITS] COUNT=0 L=128 */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8,
		"3edc6b5b8f7aadbd713732b482b8f979286e1ea3b8f8f99c30c884cfe3349b83",
		NULL,
		"98e9988bb4cc8b34d7922e1c68ad692ba2a1d9ae15149571675f17a77ad49e80c8d2a85e831a26445b1f0ff44d7084a17206b4896c8112daad18605a",
		"6c037652990674a07844732d0ad985f9", 16))
		return(host_fail("cavp ctr sha256"));
	/* same section COUNT=20 L=160, last block truncated */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8,
		"6ed1b41a1fc2ca8c7e09d5bccc410661683ec29d41a0fd01dd820a2e824ff672",
		NULL,
		"f6dc72adbd8ad4ea91259b61237a042a02546f37d58d933d3efadc54a5e1936a8faf70c33e707c473125bd5006b7dfa6883c04bf27cf53010e1d10bc",
		"4090ee711fa361f03267a6ff2a5ace977c8c1db5", 20))
		return(host_fail("cavp ctr sha256 trunc"));
	/* same section COUNT=30 L=320, two blocks */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8,
		"63a657fb6c5bacb9a124d3e7db8bbb7d42bfdfaf8f04cb6359cd888c70669652",
		NULL,
		"2697b6ec112cab4d6f1714c991c17d44fb36a0b6ef0b0f5451619ab248950f56f403215c78711aa563683ced05be7246f32574fa294f162dbbeb3dee",
		"1992e75756fa64734d5caecc5f6420fcb28b8b90421eee97dc8b6140ce18518405688bea489d2aaa", 40))
		return(host_fail("cavp ctr sha256 two"));
	/* [PRF=HMAC_SHA256][RLEN=32_BITS] COUNT=0 */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 32,
		"dd1d91b7d90b2bd3138533ce92b272fbf8a369316aefe242e659cc0ae238afe0",
		NULL,
		"01322b96b30acd197979444e468e1c5c6859bf1b1cf951b7e725303e237e46b864a145fab25e517b08f8683d0315bb2911d80a0e8aba17f3b413faac",
		"10621342bfb0fd40046c0e29f2cfdbf0", 16))
		return(host_fail("cavp ctr sha256 r32"));
	/* [PRF=HMAC_SHA1] COUNT=0 */
	if(!match_cavp("HMAC-SHA1", MP_CRYPTO_SP800108_COUNTER, 8,
		"00a39bd547fb88b2d98727cf64c195c61e1cad6c",
		NULL,
		"98132c1ffaf59ae5cbc0a3133d84c551bb97e0c75ecaddfc30056f6876f59803009bffc7d75c4ed46f40b8f80426750d15bc1ddb14ac5dcb69a68242",
		"0611e1903609b47ad7a5fc2c82e47702", 16))
		return(host_fail("cavp ctr sha1"));
	/* [PRF=HMAC_SHA384][RLEN=32_BITS] COUNT=0 */
	if(!match_cavp("HMAC-SHA384", MP_CRYPTO_SP800108_COUNTER, 32,
		"216ed044769c4c3908188ece61601af8819c30f501d12995df608e06f5e0e607ab54f542ee2da41906dfdb4971f20f9d",
		NULL,
		"638e9506a2c7be69ea346b84629a010c0e225b7548f508162c89f29c1ddbfd70472c2b58e7dc8aa6a5b06602f1c8ed4948cda79c62708218e26ac0e2",
		"d4b144bb40c7cabed13963d7d4318e72", 16))
		return(host_fail("cavp ctr sha384"));
	/* [PRF=HMAC_SHA512][RLEN=32_BITS] COUNT=0 */
	if(!match_cavp("HMAC-SHA512", MP_CRYPTO_SP800108_COUNTER, 32,
		"dd5dbd45593ee2ac139748e7645b450f223d2ff297b73fd71cbcebe71d41653c950b88500de5322d99ef18dfdd30428294c4b3094f4c954334e593bd982ec614",
		NULL,
		"b50b0c963c6b3034b8cf19cd3f5c4ebe4f4985af0c03e575db62e6fdf1ecfe4f28b95d7ce16df85843246e1557ce95bb26cc9a21974bbd2eb69e8355",
		"e5993bf9bd2aa1c45746042e12598155", 16))
		return(host_fail("cavp ctr sha512"));
	/* [PRF=CMAC_AES128] COUNT=0 */
	if(!match_cavp("CMAC", MP_CRYPTO_SP800108_COUNTER, 8,
		"dff1e50ac0b69dc40f1051d46c2b069c",
		NULL,
		"c16e6e02c5a3dcc8d78b9ac1306877761310455b4e41469951d9e6c2245a064b33fd8c3b01203a7824485bf0a64060c4648b707d2607935699316ea5",
		"8be8f0869b3c0ba97b71863d1b9f7813", 16))
		return(host_fail("cavp ctr cmac128"));
	/* [PRF=CMAC_AES256][RLEN=32_BITS] COUNT=0 */
	if(!match_cavp("CMAC", MP_CRYPTO_SP800108_COUNTER, 32,
		"d0b1b3b70b2393c48ca05159e7e28cbeadea93f28a7cdae964e5136070c45d5c",
		NULL,
		"dd2f151a3f173492a6fbbb602189d51ddf8ef79fc8e96b8fcbe6dabe73a35b48104f9dff2d63d48786d2b3af177091d646a9efae005bdfacb61a1214",
		"8c449fb474d1c1d4d2a33827103b656a", 16))
		return(host_fail("cavp ctr cmac256"));

	/* CAVS 12.0 FeedbackModenocounter HMAC_SHA256 COUNT=0, IV present, no counter */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_FEEDBACK, 0,
		"4b02ffb1cb9987496e19872597b026f7409d92433f9135068c29307985598586",
		"5c2a2262d14994904c9c2de36d66c7ebdaed32b5cc441c222258857f5af29bea",
		"a38f30844136c33e00d4254a8bc5f51e8473ac20e5628e77e4d91a704d58bf0d4d0fefb5f92d897f1958b0af188180b2e2d2f7",
		"ef46a7cc3f2fd3aac2d55c7386b99279098ad8af07e113c683e43601d3e0c9a48165a580d60b9c2df75cdfc066855607c0dd51ad8fc0296c3f72e83d3d5742e2", 64))
		return(host_fail("cavp fb sha256 noctr"));
	/* FeedbackModenocounter HMAC_SHA256 COUNT=5, empty IV */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_FEEDBACK, 0,
		"1505f4a0902c59feed020c34a34f59ce21091e8cce43a2b69be5324b15e2cb86",
		NULL,
		"9c369f208367a3d5ae27ef50939cb582da0e44ccf2786fa0f0ed050f4951b8ba723ed62d4ca914d13a3808dd940f71dee823d9",
		"5b9537a0889bf60891e20e3e078541de238526026df804172995968ba82298c9ce159d1156e90536f24e2743f6b8e91a1a0ae8c0b553246f4848e2525a4c1d19", 64))
		return(host_fail("cavp fb sha256 empty iv"));
	/* FeedbackModewzeroiv HMAC_SHA256 AFTER_ITER RLEN=8 COUNT=0 */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_FEEDBACK, 8,
		"08f1d928d466e9a709832c93ea5f32384f3517e06a9c639c1ad543b2b23841c3",
		"836c1a8933e60dcde0031c8fac9141db0b56f638851815320cfd87d1fcf7a636",
		"7f34e1f4cc56773f6c1016717393d47a7c271dd1024335d913b804817254a59da3ee1fc66f26de9753c9fa9d83b3413dd963d5",
		"ea643447585d9cc52ad64b7034fad8c032ac187d83c30c0f6d7523f3eca1f184202ae2fa304d2e6f16d73036db084799ddffabb59d22bfe59b962432e5d1ef23", 64))
		return(host_fail("cavp fb sha256 ctr"));
	/* FeedbackModewzeroiv CMAC_AES128 AFTER_ITER RLEN=32 COUNT=0 */
	if(!match_cavp("CMAC", MP_CRYPTO_SP800108_FEEDBACK, 32,
		"607a069650470c92021850add7506fed",
		"bcc557c72df7ed5163e39bf201d2354f",
		"d465d19beb40b57d51eb30f9b8170f33a07ffbf03e41b6ade6338cb85d75b910bc0af62e3a228bacaf68eb099d1d315ce09395",
		"d5741964649e1a4f825493f933cdc02a8edb6001a3986050cf7511184e4794cdec967e631d5b323f39315bf4bd2c45b692d632dfb6bdb86d509845fe63df550d", 64))
		return(host_fail("cavp fb cmac"));

	/* PipelineModeWOCounter HMAC_SHA256 COUNT=0 */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_PIPELINE, 0,
		"7d4f86fdfd1c4ba04c674a68d60316d12c99c1b1f44f0a8e02bd2601377ebcd9",
		NULL,
		"921ab061920b191de12f746ac9de08004f2c20f01775e27bcacdc21ee4a5ff0387758f36d8ec71c7a8c8208284f650b611837e",
		"506bc2ba51410b2a6e7c05d33891520ddd5f702ad3d6203d76d8dae1216d0783d8c59fae2e821d8eff2d8ddd93a6741c8f144fb96e9ca7d7c532468f213f5efe", 64))
		return(host_fail("cavp pipe sha256 noctr"));
	/* PipelineModewithCounter HMAC_SHA256 AFTER_ITER RLEN=8 COUNT=0 */
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_PIPELINE, 8,
		"abd3b2464d5312d8cb2807ef4e3bf7cf91c7e4e990adac11f29afa513934cd08",
		NULL,
		"5872e2962f8467f7895189abb7d1f5f2d301498ac2f9de8faaac4a4e79b3a2b5ded58aed6d619e12045a0273df9845750a50a3",
		"da7e3b5c5d5b3c8623ce56d855e0737dd6f086d96054ebc1a588a147e7a68a157bd2abddbe1fccadc4499782e763908a914005f2767dca36395abec5efb39cb7", 64))
		return(host_fail("cavp pipe sha256 ctr"));
	/* PipelineModewithCounter CMAC_AES128 AFTER_ITER RLEN=32 COUNT=0 */
	if(!match_cavp("CMAC", MP_CRYPTO_SP800108_PIPELINE, 32,
		"34f0c2542bfe13c7149b68c8a1ef636b",
		NULL,
		"daefcc52d6e32e1614109268933087fce3d64a5a6f111ba1a8d343a1e388a1752aaea93853be52864997a81c84b04c4f3ff3bd",
		"fc0eae673e7db3c4660668e187bcd81d5ca9b89213d8d741e71c9bab89bb4fb3c4df541d89a8117f0f56b0f15111ae28abf81fb7d7349fbbcaf01137e4d73527", 64))
		return(host_fail("cavp pipe cmac"));

	/* SPEC encoding: KDK = 00..1f, Label "label", Context "context",
	 * L = 32 bytes, r = 32, HMAC-SHA256 counter. [L]_2 is 256 bits. */
	for(i = 0; i < 32u; i++)
		kdk[i] = (uint8_t)i;
	if(!hex("303790cfe363abe9682dbfff5941f23b32addc96da72f4c7e5b20e9f59a4e570", spec, 32))
		return(host_fail("spec hex"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 32, MP_CRYPTO_SP800108_SPEC, kdk, 32, "label", 5, "context", 7, NULL, 0, out, 32) != 32 || memcmp(out, spec, 32) != 0)
		return(host_fail("spec encoding"));
	/* empty label and empty context, r = 8, L = 16 */
	if(!hex("5c03875562d6407e94b20d4bb66a590a", empty, 16))
		return(host_fail("empty hex"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, MP_CRYPTO_SP800108_SPEC, kdk, 32, NULL, 0, NULL, 0, NULL, 0, out, 16) != 16 || memcmp(out, empty, 16) != 0)
		return(host_fail("empty label context"));

	memset(held, 0xa5, sizeof(held));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 0, "x", 1, NULL, 0, held, 0) != 0 || held[0] != 0xa5)
		return(host_fail("L 0"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, NULL, 16, NULL, 0, "x", 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("missing key"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, NULL, 0, NULL, 0, "x", 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("empty key"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 0, "x", 1, NULL, 0, NULL, 16) != 0)
		return(host_fail("out missing"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 1, "x", 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("label missing"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 0, NULL, 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("context missing"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 0, "x", 1, NULL, 0, held, 255u * 32u + 1u) != 0)
		return(host_fail("work bound"));
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 0, 0, kdk, 32, NULL, 0, "x", 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("counter r 0"));
	if(mp_crypto_sp800108("HMAC-BLAKE2B", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 0, "x", 1, NULL, 0, held, 16) != 0)
		return(host_fail("prf refused"));
	if(mp_crypto_sp800108("CMAC", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 15, NULL, 0, "x", 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("cmac keylen"));

#ifdef MP_CRYPTO_SCA
	memset(held, 0xa5, sizeof(held));
	test_mask_entropy_fail = 1;
	if(mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8, 0, kdk, 32, NULL, 0, "x", 1, NULL, 0, held, 16) != 0 || held[0] != 0xa5)
		return(host_fail("sp800108 entropy"));
	test_mask_entropy_fail = 0;
	if(!match_cavp("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 8,
		"3edc6b5b8f7aadbd713732b482b8f979286e1ea3b8f8f99c30c884cfe3349b83",
		NULL,
		"98e9988bb4cc8b34d7922e1c68ad692ba2a1d9ae15149571675f17a77ad49e80c8d2a85e831a26445b1f0ff44d7084a17206b4896c8112daad18605a",
		"6c037652990674a07844732d0ad985f9", 16))
		return(host_fail("sp800108 entropy recover"));
#endif
	host_report("sp800108");
	return(0);
}
