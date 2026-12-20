/* Included from hqc.c. Level constants and the Reed-Solomon generator. */

#define _N MP_CRYPTO_HQC_N
#define _NW MP_CRYPTO_HQC_NW
#define _N1 MP_CRYPTO_HQC_N1
#define _N1N2W (MP_CRYPTO_HQC_N1N2 / 64u)
#define _VEC_N MP_CRYPTO_HQC_VEC_N
#define _VEC_N1N2 MP_CRYPTO_HQC_VEC_N1N2
#define _OMEGA MP_CRYPTO_HQC_OMEGA
#define _OMEGA_E MP_CRYPTO_HQC_OMEGA_E
#define _OMEGA_R MP_CRYPTO_HQC_OMEGA_R
#define _T MP_CRYPTO_HQC_T
#define _K MP_CRYPTO_HQC_K
#define _MU MP_CRYPTO_HQC_MU
#define _THRESH MP_CRYPTO_HQC_THRESHOLD
#define _RED ((1ull << (_N & 63u)) - 1ull)
#define _R (_N & 63u)
#define _TRIALS (4u * _OMEGA)
#define _SAMP_N (_TRIALS * 2u * 3u)
#define _SCA_STREAM (2u * _TRIALS * 3u)
#define _SCA_ENC (4u * (2u * _OMEGA_R + _OMEGA_E))
#define _SCA_PERM ((_VEC_N + 3u) / 4u)
#define _DOM_G 0u
#define _DOM_H 1u
#define _DOM_I 2u
#define _DOM_J 3u

#if MP_CRYPTO_HQC_LEVEL == 1
	#define _MULT 3u
#elif MP_CRYPTO_HQC_LEVEL == 3 || MP_CRYPTO_HQC_LEVEL == 5
	#define _MULT 5u
#endif

#if MP_CRYPTO_HQC_OMEGA > MP_CRYPTO_HQC_OMEGA_R || MP_CRYPTO_HQC_OMEGA_E > MP_CRYPTO_HQC_OMEGA_R
	#error HQC support scratch is sized from omega_r
#endif
#if defined(MP_CRYPTO_HQC_RAM) && (MP_CRYPTO_HQC_RAM + 0u < MP_CRYPTO_HQC_SCRATCH * MP_CRYPTO_HQC_SLOTS)
	#ifdef MP_CRYPTO_SCA
		#error MP_CRYPTO_HQC_RAM is below the masked scratch of this level times MP_CRYPTO_HQC_SLOTS
	#else
		#error MP_CRYPTO_HQC_RAM is below the scratch of this level times MP_CRYPTO_HQC_SLOTS
	#endif
#endif
#if _SCA_ENC > _SCA_STREAM
	#error HQC encryption stream exceeds the masked sample buffer
#endif

#if MP_CRYPTO_HQC_LEVEL == 1
static const uint8_t _rs_g[] = {
	74, 81, 224, 114, 221, 115, 110, 88, 91, 151, 139, 151, 84, 184, 21, 242,
	97, 199, 87, 113, 104, 184, 197, 111, 89, 81, 156, 71, 128, 217, 1
};
#elif MP_CRYPTO_HQC_LEVEL == 3
static const uint8_t _rs_g[] = {
	56, 180, 145, 30, 131, 105, 28, 60, 107, 33, 206, 184, 155, 249, 153, 231,
	112, 11, 231, 1, 144, 201, 71, 62, 8, 150, 142, 246, 33, 214, 26, 150, 1
};
#else
static const uint8_t _rs_g[] = {
	35, 203, 35, 52, 165, 121, 125, 73, 136, 42, 235, 82, 232, 122, 67, 98,
	51, 188, 230, 82, 164, 117, 103, 184, 209, 218, 244, 181, 122, 10, 25, 138,
	216, 182, 225, 145, 100, 244, 5, 142, 213, 238, 15, 150, 59, 28, 244, 222,
	252, 85, 125, 59, 52, 215, 180, 34, 173, 208, 1
};
#endif

