/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDRESAMPLE_H
#define GOTESTSOUNDRESAMPLE_H

#include <string>

#include "GOTest.h"

/**
 * Exercises GOSoundResample::ResampleBlockVariableRatePlanar() and
 * RingPlanarFrameVector, the variable-rate resampling path added for the
 * upcoming pitch-modulated tremulant (#709). GOSoundVibratoProcessor is the
 * only production consumer, and it only ever calls the planar entry point
 * (it always writes into a GOSoundBufferPlanarMutable), so these tests
 * check that path directly rather than through an interleaved variant that
 * doesn't exist in this class.
 */
class GOTestSoundResample : public GOTest {
private:
  static const std::string TEST_NAME;

  /** Checks interpolation images at +50 cents and foldback at 2:1. */
  void TestBandlimitedInterpolation();

  /** Compares variable-rate planar sinc playback with interleaved playback. */
  void TestBandlimitedVariableRatePlanar();

  /** ResampleBlockVariableRatePlanar() fed a constant-increment array must
   * match ResampleBlock()'s own output (within a small relative tolerance -
   * see the test's own comment) and final ResamplingPosition state
   * exactly, for both LINEAR and POLYPHASE. */
  void TestConstantRateEquivalence();

  /** ResampleBlockVariableRatePlanar() over a hand-picked varying-increment
   * array, checked against an independently hand-computed
   * index/fraction/output trajectory (LINEAR only, exact arithmetic). */
  void TestVaryingRateCorrectness();

  /** ResampleBlockVariableRatePlanar() with the largest uint16_t increments
   * (UINT16_MAX) advances the position as repeated Inc(UINT16_MAX). */
  void TestVaryingRateMaxIncrement();

  /** RingPlanarFrameVector reads, confined to [0, nLogicalFrames) and not
   * needing the mirrored tail, match an equivalent PtrFrameVector's
   * reads of the same logical values. */
  void TestRingNonWrappingReads();

  /** RingPlanarFrameVector reads whose nPoints-wide window crosses the
   * logical-frame-count boundary, including a read starting exactly at
   * the seam, are answered correctly from the mirrored tail. */
  void TestRingMirroredSeamReads();

  /** RingPlanarFrameVector::NormalizePosition(): driven through many
   * Inc()/NormalizePosition() call pairs (mimicking ResampleBlock()'s/
   * ResampleBlockVariableRatePlanar()'s own per-frame sequence), including
   * several full wraps, GetIndex() must stay below nLogicalFrames and
   * match an independently computed (unbounded index) % nLogicalFrames
   * trajectory. */
  void TestRingNormalizePosition();

  /** ResampleBlockVariableRatePlanar() with PolyphaseResampler, reading
   * stereo through a RingPlanarFrameVector whose window crosses the ring's
   * seam, must match the same function reading the equivalent
   * manually-unwrapped source via PtrFrameVector - the combination a
   * modulated delay line uses. Stereo also exercises the ring's
   * per-channel stride (channel * nPhysicalFrames) through the resampler,
   * which the mono-only correctness tests above never touch. */
  void TestRingResamplerIntegration();

  /** rateToFractionIncrement() as constexpr: usable in a static_assert and
   * equal to the former roundf() version on the rates the code uses and on a
   * grid of non-negative rates. */
  void TestRateToFractionIncrement();

  /** rateToFractionIncrement(MAX_RATE) equals MAX_FRACTION_INCREMENT, and
   * Inc(MAX_FRACTION_INCREMENT) from several fractions (including the largest)
   * gives the exact 64-bit sum without wrapping; IsValid() holds. */
  void TestMaxFractionIncrement();

  /** A one-frame ring at the rate 1: AssertIncrementFits() accepts the
   * increment that advances exactly one whole ring, and
   * NormalizePosition() keeps the index at 0. */
  void TestRingOneFrameStep();

  /** getIndexIncrementByUnits() must equal the real index growth of a
   * ResamplingPosition after random Inc() sequences, for several starting
   * fractions. */
  void TestGetIndexIncrementByUnits();

  /** computeMinNUnitsToReach() and computeMaxNUnitsToReach() must land
   * exactly on index + k with a zero fraction, and the neighbouring sums must
   * be on the right side of the bound. */
  void TestComputeNUnitsToReach();

  /** ChunkedIncrements never moves the position above the exact straight line
   * from the start to the end, and ends short of the exact end by less than
   * the last chunk, for several rates and chunk lengths, including a
   * one-frame last chunk and a rate near MIN_RATE. */
  void TestChunkedIncrementsError();

  /** ChunkedIncrements gives the same increment to every chunk when the rate
   * is exact (whole ratios and MIN_RATE), and GetDoneTargetFrames() follows
   * the chunks. */
  void TestChunkedIncrementsExactRates();

  /** Near MAX_RATE the rounding of the earlier chunks cannot push the last
   * increment above MAX_FRACTION_INCREMENT. */
  void TestChunkedIncrementsNearMaxRate();

  /** ChunkedIncrements::IsSupported() is exact at both bounds of the average
   * increment, and false for no frames. */
  void TestChunkedIncrementsIsSupported();

  /** GOSoundResample::isSameRate() is true only for the exact unity
   * increment, also after scaling it by the ratio 1.0. */
  void TestIsSameRate();

  /** RingPlanarFrameVector::GetChannelVector() reads the same items as Seek()
   * of that channel on the full vector, also across the ring's seam. */
  void TestRingGetChannelVector();

  /** ResampleBlockConstantRatePlanar() equals ResampleBlockVariableRatePlanar()
   * fed constant increments bit-for-bit (output and final position), for
   * mono, stereo and 3 channels, the ring seam, rates 0.5, 1.0, 1.5, both
   * resamplers. */
  void TestConstantRatePlanar();

  /** GOSoundResample::scaleResamplerPosIncrement() scales the base increment,
   * does not accumulate rounding errors over many calls because the result
   * depends on the base and the ratio only, is limited to
   * MIN_FRACTION_INCREMENT..MAX_FRACTION_INCREMENT,
   * and keeps a zero increment. */
  void TestScaleResamplerPosIncrement();

  /** The interleaved stereo output, which may use SIMD, matches the plain
   * scalar products for every item type, mono and stereo sources, and both
   * long-window resamplers. The source ends with the last window, so a memory
   * checker finds reads beyond it. */
  void TestStereoMatchesScalar();

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTSOUNDRESAMPLE_H */
