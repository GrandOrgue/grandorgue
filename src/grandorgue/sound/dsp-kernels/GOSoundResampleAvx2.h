/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDRESAMPLEAVX2_H
#define GOSOUNDRESAMPLEAVX2_H

#if defined(__AVX2__) && defined(__FMA__)
#define GO_HAS_AVX2_RESAMPLE 1

#include <cstdint>

#include <immintrin.h>

#include "GOFloat32.h"
#include "GOInt.h"
#include "go_compiler.h"

/**
 * AVX2 kernels for GOSoundResample. Each load8() reads exactly eight
 * consecutive items, never a byte more, and converts them to float.
 */
namespace GOSoundResampleAvx2 {

GO_FORCE_INLINE __m256 load8(const float *p) { return _mm256_loadu_ps(p); }

GO_FORCE_INLINE __m256 load8(const GOFloat32 *p) {
  return _mm256_loadu_ps(reinterpret_cast<const float *>(p));
}

GO_FORCE_INLINE __m256 load8(const int *p) {
  return _mm256_cvtepi32_ps(
    _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p)));
}

GO_FORCE_INLINE __m256 load8(const GOInt32 *p) {
  return _mm256_cvtepi32_ps(
    _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p)));
}

GO_FORCE_INLINE __m256 load8(const GOInt16 *p) {
  return _mm256_cvtepi32_ps(_mm256_cvtepi16_epi32(
    _mm_loadu_si128(reinterpret_cast<const __m128i *>(p))));
}

GO_FORCE_INLINE __m256 load8(const GOInt8 *p) {
  return _mm256_cvtepi32_ps(_mm256_cvtepi8_epi32(
    _mm_loadl_epi64(reinterpret_cast<const __m128i *>(p))));
}

GO_FORCE_INLINE __m256 load8(const GOInt24 *p) {
  const char *pBytes = reinterpret_cast<const char *>(p);
  // Items 0-3 are bytes 0-11. Items 4-7 are bytes 12-23, loaded from byte 8 so
  // that the load ends with the last item
  const __m256i bytes = _mm256_inserti128_si256(
    _mm256_castsi128_si256(
      _mm_loadu_si128(reinterpret_cast<const __m128i *>(pBytes))),
    _mm_loadu_si128(reinterpret_cast<const __m128i *>(pBytes + 8)),
    1);
  // Put each item to the upper three bytes of an int32
  // clang-format off
  const __m256i shuffle = _mm256_setr_epi8(
    -1, 0, 1, 2, -1, 3, 4, 5, -1, 6, 7, 8, -1, 9, 10, 11,
    -1, 4, 5, 6, -1, 7, 8, 9, -1, 10, 11, 12, -1, 13, 14, 15);
  // clang-format on

  // The arithmetic shift extends the sign
  return _mm256_cvtepi32_ps(
    _mm256_srai_epi32(_mm256_shuffle_epi8(bytes, shuffle), 8));
}

/** Adds the upper half to the lower one */
GO_FORCE_INLINE __m128 addHalves(__m256 v) {
  return _mm_add_ps(_mm256_castps256_ps128(v), _mm256_extractf128_ps(v, 1));
}

/**
 * Computes one interleaved stereo output frame as the scalar products of the
 * input window and the coefficients. A mono input is copied to both channels.
 * @tparam nPoints the window length in frames, a multiple of 8
 * @tparam nChannels number of the interleaved input channels, 1 or 2
 * @param pIn the first item of the window of nPoints * nChannels items
 * @param pCoef the first of nPoints coefficients
 * @param pOut the two output items
 */
template <unsigned nPoints, unsigned nChannels, class ItemT>
GO_FORCE_INLINE void computeStereoFrame(
  const ItemT *pIn, const float *pCoef, float *pOut) {
  static_assert(nPoints % 8 == 0);
  static_assert(nChannels == 1 || nChannels == 2);

  __m128 frame;

  if constexpr (nChannels == 2) {
    const __m256i lowIdx = _mm256_setr_epi32(0, 0, 1, 1, 2, 2, 3, 3);
    const __m256i highIdx = _mm256_setr_epi32(4, 4, 5, 5, 6, 6, 7, 7);
    __m256 sumLow = _mm256_setzero_ps();
    __m256 sumHigh = _mm256_setzero_ps();

    for (unsigned i = 0; i < nPoints; i += 8, pIn += 16) {
      const __m256 coefs = _mm256_loadu_ps(pCoef + i);

      sumLow = _mm256_fmadd_ps(
        load8(pIn), _mm256_permutevar8x32_ps(coefs, lowIdx), sumLow);
      sumHigh = _mm256_fmadd_ps(
        load8(pIn + 8), _mm256_permutevar8x32_ps(coefs, highIdx), sumHigh);
    }

    // left, right, left, right
    const __m128 pairs = addHalves(_mm256_add_ps(sumLow, sumHigh));

    frame = _mm_add_ps(pairs, _mm_movehl_ps(pairs, pairs));
  } else {
    __m256 sum = _mm256_setzero_ps();

    for (unsigned i = 0; i < nPoints; i += 8, pIn += 8)
      sum = _mm256_fmadd_ps(load8(pIn), _mm256_loadu_ps(pCoef + i), sum);

    const __m128 quad = addHalves(sum);
    const __m128 pair = _mm_add_ps(quad, _mm_movehl_ps(quad, quad));

    frame = _mm_moveldup_ps(_mm_add_ss(pair, _mm_movehdup_ps(pair)));
  }
  _mm_storel_pi(reinterpret_cast<__m64 *>(pOut), frame);
}

} // namespace GOSoundResampleAvx2

#endif /* __AVX2__ && __FMA__ */

#endif /* GOSOUNDRESAMPLEAVX2_H */
