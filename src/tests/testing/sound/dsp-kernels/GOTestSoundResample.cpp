/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundResample.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <numbers>
#include <vector>

#include "sound/buffer/GOSoundBufferMutable.h"
#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/dsp-kernels/GOSoundResample.h"

#include "../GOSoundTestSignals.h"
#include "GOFloat32.h"
#include "GOInt.h"
#include "GOTestScope.h"

const std::string GOTestSoundResample::TEST_NAME = "GOTestSoundResample";

void GOTestSoundResample::TestBandlimitedInterpolation() {
  using Resample = GOSoundResample;
  constexpr unsigned N_FRAMES = 16 * Resample::UPSAMPLE_FACTOR;
  constexpr double TWO_PI = 2.0 * std::numbers::pi;
  const unsigned increment
    = Resample::rateToFractionIncrement(std::exp2(50.0f / 1200));
  const unsigned imageBin = N_FRAMES - 15 * increment;
  const Resample resample;
  const Resample::BandlimitedResampler retuner(resample, increment);
  const Resample::BandlimitedResampler decimator(
    resample, 2 * Resample::UPSAMPLE_FACTOR);
  using Stereo = Resample::PtrFrameVector<float, float, 2>;
  float window[2 * Resample::BANDLIMITED_POINTS];
  float stereo[2];
  Resample::ResamplingPosition position;
  double wanted = 0;
  double imageSine = 0;
  double imageCosine = 0;

  GOAssert(
    Resample::getVectorLength(Resample::GO_BANDLIMITED_INTERPOLATION)
      == Resample::BANDLIMITED_POINTS,
    "High-quality sinc must report its full input window length");

  // Stereo quadrature checks both channel strides and the stopband gain
  // independently of the phase of the input tone.
  for (unsigned tapI = 0; tapI < Resample::BANDLIMITED_POINTS; ++tapI) {
    const double phase = TWO_PI * 0.251 * tapI;

    window[2 * tapI] = float(std::cos(phase));
    window[2 * tapI + 1] = float(std::sin(phase));
  }
  Stereo stopband(window);

  position.Init(0, Resample::UPSAMPLE_FACTOR / 3);
  decimator.ResampleBlock<Stereo, 2>(
    2 * Resample::UPSAMPLE_FACTOR, position, stopband, stereo, 1);
  GOAssert(
    std::hypot(stereo[0], stereo[1]) < 0.00032f,
    "2:1 playback should reject a tone just above the output Nyquist limit");

  // Analyze a complete fixed-point period to avoid spectral leakage.
  const unsigned nSourceFrames
    = Resample::getIndexIncrementByUnits(0, uint64_t(N_FRAMES) * increment)
    + Resample::BANDLIMITED_POINTS;
  std::vector<float> source(2 * nSourceFrames);
  std::vector<float> output(2 * N_FRAMES);
  Stereo tone(source.data());

  for (unsigned frameI = 0; frameI < nSourceFrames; ++frameI) {
    const double phase
      = TWO_PI * (double(frameI % 16) - Resample::BANDLIMITED_LEFT) / 16;

    source[2 * frameI] = float(std::cos(phase));
    source[2 * frameI + 1] = float(std::sin(phase));
  }
  position.Init();
  retuner.ResampleBlock<Stereo, 2>(
    increment, position, tone, output.data(), N_FRAMES);

  for (unsigned frameI = 0; frameI < N_FRAMES; ++frameI) {
    const double outputPhase
      = TWO_PI * ((frameI * increment) % N_FRAMES) / N_FRAMES;
    const double imagePhase = TWO_PI * imageBin * frameI / N_FRAMES;
    const float left = output[2 * frameI];
    const float right = output[2 * frameI + 1];

    wanted += left * std::cos(outputPhase) + right * std::sin(outputPhase);
    imageSine += left * std::sin(imagePhase);
    imageCosine += left * std::cos(imagePhase);
  }
  GOAssert(wanted / N_FRAMES > 0.99, "The retuned fundamental should pass");
  GOAssert(
    2 * std::hypot(imageSine, imageCosine) < wanted * 0.0001,
    "The retuning image should be at least 80 dB below the fundamental");
}

/**
 * Relative comparison for two outputs computed by the same mathematical
 * formula along different code paths. Not bit-exact ==: under the Release
 * flags (-O3 -ffast-math) each ComputeOutputItem() instantiation may be
 * reassociated independently, so results differ by a few ULPs.
 */
static bool are_close(float expected, float actual) {
  return std::fabs(expected - actual)
    <= 1e-4f * std::max(1.0f, std::fabs(expected));
}

void GOTestSoundResample::TestBandlimitedVariableRatePlanar() {
  using Resample = GOSoundResample;
  using Ring = Resample::RingPlanarFrameVector<float, float>;
  constexpr unsigned N_CHANNELS = 2;
  constexpr unsigned N_RING_FRAMES = 127;
  constexpr unsigned N_TAIL_FRAMES = Resample::BANDLIMITED_POINTS - 1;
  constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;
  constexpr uint16_t INCREMENTS[] = {7391, 10325, 8839, 6943, 10051, 9027};
  constexpr unsigned N_OUTPUT_FRAMES = std::size(INCREMENTS);
  const Resample resample;
  const Resample::BandlimitedResampler sinc(
    resample, *std::max_element(std::begin(INCREMENTS), std::end(INCREMENTS)));
  std::vector<float> input(N_CHANNELS * N_PHYSICAL_FRAMES);
  float interleaved[N_CHANNELS * N_OUTPUT_FRAMES];
  float planar[N_CHANNELS * N_OUTPUT_FRAMES];
  Ring ring(input.data(), N_CHANNELS, N_RING_FRAMES, N_TAIL_FRAMES);
  Resample::ResamplingPosition reference;

  for (unsigned channelI = 0; channelI < N_CHANNELS; ++channelI)
    for (unsigned frameI = 0; frameI < N_PHYSICAL_FRAMES; ++frameI)
      input[channelI * N_PHYSICAL_FRAMES + frameI]
        = std::sin(float(frameI % N_RING_FRAMES) * (0.07f + 0.01f * channelI));

  reference.Init(N_RING_FRAMES - 2, 27);
  Resample::ResamplingPosition position = reference;

  for (unsigned frameI = 0; frameI < N_OUTPUT_FRAMES; ++frameI)
    sinc.ResampleBlock<Ring, N_CHANNELS>(
      INCREMENTS[frameI],
      reference,
      ring,
      interleaved + N_CHANNELS * frameI,
      1);
  sinc.ResampleBlockVariableRatePlanar(
    position,
    ring,
    INCREMENTS,
    N_OUTPUT_FRAMES,
    N_CHANNELS,
    planar,
    N_OUTPUT_FRAMES);

  for (unsigned channelI = 0; channelI < N_CHANNELS; ++channelI)
    for (unsigned frameI = 0; frameI < N_OUTPUT_FRAMES; ++frameI)
      GOAssert(
        are_close(
          interleaved[frameI * N_CHANNELS + channelI],
          planar[channelI * N_OUTPUT_FRAMES + frameI]),
        "Variable-rate sinc output must match the interleaved reference");
  GOAssert(
    position.GetIndex() == reference.GetIndex()
      && position.GetFraction() == reference.GetFraction(),
    "Planar playback must advance the position once per frame");
}

template <class ResamplerT>
static void assert_constant_rate_equivalent(
  GOTestSoundResample &test,
  const GOSoundResample &resampler,
  ResamplerT typedResampler,
  const std::string &caseName) {
  static constexpr unsigned N_CHANNELS = 2;
  static constexpr unsigned N_OUT_FRAMES = 16;
  static constexpr unsigned N_SRC_FRAMES = 64;
  std::vector<float> src(N_CHANNELS * N_SRC_FRAMES);

  // Per-channel offset so a channel-stride bug shows up as a mismatch, not
  // a coincidentally-equal one.
  for (unsigned frameI = 0; frameI < N_SRC_FRAMES; frameI++)
    for (unsigned ch = 0; ch < N_CHANNELS; ch++)
      src[frameI * N_CHANNELS + ch] = (float)(ch * 1000 + frameI);

  GOSoundResample::ResamplingPosition posInterleaved;
  GOSoundResample::ResamplingPosition posPlanar;

  const unsigned fractionIncrement
    = GOSoundResample::rateToFractionIncrement(1.37f);

  posInterleaved.Init();
  posPlanar.Init();

  GOSoundResample::PtrFrameVector<float, float, N_CHANNELS> fvInterleaved(
    src.data());
  GOSoundResample::PtrFrameVector<float, float, N_CHANNELS> fvPlanar(
    src.data());
  std::vector<uint16_t> increments(N_OUT_FRAMES, (uint16_t)fractionIncrement);

  std::vector<float> outInterleaved(N_CHANNELS * N_OUT_FRAMES);

  GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(planarOut, N_CHANNELS, N_OUT_FRAMES)
  std::vector<float> planarAsInterleaved(N_CHANNELS * N_OUT_FRAMES);
  GOSoundBufferMutable planarAsInterleavedBuf(
    planarAsInterleaved.data(), N_CHANNELS, N_OUT_FRAMES);

  typedResampler.template ResampleBlock<
    GOSoundResample::PtrFrameVector<float, float, N_CHANNELS>,
    N_CHANNELS>(
    fractionIncrement,
    posInterleaved,
    fvInterleaved,
    outInterleaved.data(),
    N_OUT_FRAMES);
  typedResampler.template ResampleBlockVariableRatePlanar<
    GOSoundResample::PtrFrameVector<float, float, N_CHANNELS>>(
    posPlanar,
    fvPlanar,
    increments.data(),
    N_OUT_FRAMES,
    N_CHANNELS,
    planarOut.GetData(),
    N_OUT_FRAMES);
  planarOut.InterleaveTo(planarAsInterleavedBuf);

  // Relative tolerance, not bit-exact ==: ResampleBlock() and
  // ResampleBlockVariableRatePlanar() both call the same ComputeOutputItem(),
  // but from different surrounding loop shapes (frame-outer/channel-inner
  // vs. channel-outer/frame-inner) - under this project's Release build
  // flags (-ffast-math is on, confirmed via GOTestPerfSoundResample's own
  // build), the compiler is free to reassociate/contract each call site's
  // floating-point ops independently, so the two paths can differ by a few
  // ULPs even though they compute the same mathematical value from the same
  // inputs. Debug (no -ffast-math) matches bit-exactly.
  for (unsigned itemI = 0, n = N_CHANNELS * N_OUT_FRAMES; itemI < n; itemI++) {
    test.GOAssert(
      are_close(outInterleaved[itemI], planarAsInterleaved[itemI]),
      caseName + ": output item " + std::to_string(itemI)
        + " must match within tolerance");
  }
  test.GOAssert(
    posInterleaved.GetIndex() == posPlanar.GetIndex(),
    caseName + ": final index must match");
  test.GOAssert(
    posInterleaved.GetFraction() == posPlanar.GetFraction(),
    caseName + ": final fraction must match");
}

void GOTestSoundResample::TestConstantRateEquivalence() {
  GOSoundResample resampler;

  assert_constant_rate_equivalent(
    *this, resampler, GOSoundResample::LinearResampler(resampler), "LINEAR");
  assert_constant_rate_equivalent(
    *this,
    resampler,
    GOSoundResample::PolyphaseResampler(resampler),
    "POLYPHASE");
}

void GOTestSoundResample::TestVaryingRateCorrectness() {
  // Hand-picked increments, in 1/UPSAMPLE_FACTOR units.
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;
  const uint16_t increments[] = {
    UPSAMPLE_FACTOR / 2,
    UPSAMPLE_FACTOR,
    UPSAMPLE_FACTOR * 3 / 2,
    UPSAMPLE_FACTOR / 4};
  static constexpr unsigned N_OUT_FRAMES = 4;

  std::vector<float> src(8);

  GOSoundTestSignals::fillWithRamp(src);

  // Independently derived trajectory (index, fraction) -> Inc(unsigned)'s
  // documented formula, and LINEAR_INTERPOLATION's coefficients are
  // (1 - fraction/UPSAMPLE_FACTOR, fraction/UPSAMPLE_FACTOR):
  //   S0 = (index=0, fraction=0)
  //   frame0: coefs=(1, 0), reads src[0],src[1] -> 1*0 + 0*1 = 0.0
  //     Inc(4096): fraction=4096, index+=0 -> S1=(0, 4096)
  //   frame1: coefs=(0.5, 0.5), reads src[0],src[1] -> 0.5*0+0.5*1 = 0.5
  //     Inc(8192): fraction=12288&8191=4096, index+=1 -> S2=(1, 4096)
  //   frame2: coefs=(0.5, 0.5), reads src[1],src[2] -> 0.5*1+0.5*2 = 1.5
  //     Inc(12288): fraction=16384&8191=0, index+=2 -> S3=(3, 0)
  //   frame3: coefs=(1, 0), reads src[3],src[4] -> 1*3+0*4 = 3.0
  //     Inc(2048): fraction=2048, index+=0 -> S4=(3, 2048)
  const float expectedOutput[N_OUT_FRAMES] = {0.0f, 0.5f, 1.5f, 3.0f};
  constexpr unsigned expectedFinalIndex = 3;
  constexpr unsigned expectedFinalFraction = 2048;

  GOSoundResample resampler;
  GOSoundResample::LinearResampler linearResampler(resampler);
  GOSoundResample::ResamplingPosition pos;
  std::vector<float> out(N_OUT_FRAMES);

  pos.Init();

  GOSoundResample::PtrFrameVector<float, float, 1> fv(src.data());

  // Mono: planar and interleaved layouts coincide, so this writes directly
  // into out.data() with no conversion needed.
  linearResampler.ResampleBlockVariableRatePlanar<
    GOSoundResample::PtrFrameVector<float, float, 1>>(
    pos, fv, increments, N_OUT_FRAMES, 1, out.data(), N_OUT_FRAMES);

  for (unsigned frameI = 0; frameI < N_OUT_FRAMES; frameI++)
    GOAssert(
      out[frameI] == expectedOutput[frameI],
      "frame " + std::to_string(frameI)
        + ": output must match hand-computed value");
  GOAssert(pos.GetIndex() == expectedFinalIndex, "final index must match");
  GOAssert(
    pos.GetFraction() == expectedFinalFraction, "final fraction must match");
}

void GOTestSoundResample::TestVaryingRateMaxIncrement() {
  static constexpr unsigned N_OUT_FRAMES = 8;
  // Each frame advances by less than 8 source frames
  static constexpr unsigned N_SRC_FRAMES = N_OUT_FRAMES * 8 + 16;

  std::vector<float> src(N_SRC_FRAMES);
  const std::vector<uint16_t> increments(N_OUT_FRAMES, UINT16_MAX);
  std::vector<float> out(N_OUT_FRAMES);

  GOSoundTestSignals::fillWithRamp(src);

  GOSoundResample resampler;
  GOSoundResample::LinearResampler linearResampler(resampler);
  GOSoundResample::ResamplingPosition pos;
  GOSoundResample::ResamplingPosition expectedPos;
  GOSoundResample::PtrFrameVector<float, float, 1> fv(src.data());

  pos.Init();
  expectedPos.Init();
  linearResampler.ResampleBlockVariableRatePlanar<
    GOSoundResample::PtrFrameVector<float, float, 1>>(
    pos, fv, increments.data(), N_OUT_FRAMES, 1, out.data(), N_OUT_FRAMES);
  for (unsigned frameI = 0; frameI < N_OUT_FRAMES; frameI++)
    expectedPos.Inc(UINT16_MAX);
  GOAssert(
    pos.GetIndex() == expectedPos.GetIndex()
      && pos.GetFraction() == expectedPos.GetFraction(),
    "UINT16_MAX increments must advance the position as Inc(UINT16_MAX)");
}

void GOTestSoundResample::TestRingNonWrappingReads() {
  static constexpr uint8_t N_CHANNELS = 2;
  static constexpr unsigned N_RING_FRAMES = 10;
  static constexpr unsigned N_TAIL_FRAMES = 4;
  static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;

  std::vector<float> planar(N_CHANNELS * N_PHYSICAL_FRAMES, -1.0f);
  std::vector<float> interleaved(N_CHANNELS * N_RING_FRAMES);

  for (uint8_t ch = 0; ch < N_CHANNELS; ch++)
    for (unsigned frameI = 0; frameI < N_RING_FRAMES; frameI++) {
      const float value = ch * 1000.0f + frameI;

      planar[ch * N_PHYSICAL_FRAMES + frameI] = value;
      interleaved[frameI * N_CHANNELS + ch] = value;
    }

  GOSoundResample::RingPlanarFrameVector<float, float> ring(
    planar.data(), N_CHANNELS, N_RING_FRAMES, N_TAIL_FRAMES);
  GOSoundResample::PtrFrameVector<float, float, N_CHANNELS> ref(
    interleaved.data());
  const unsigned testIndices[] = {0, 1, 5, 6};
  static constexpr unsigned N_READS = 3;

  for (uint8_t ch = 0; ch < N_CHANNELS; ch++)
    for (unsigned index : testIndices) {
      ring.Seek(index, ch);
      ref.Seek(index, ch);
      for (unsigned readI = 0; readI < N_READS; readI++)
        GOAssert(
          ring.NextItem() == ref.NextItem(),
          "index=" + std::to_string(index) + " ch=" + std::to_string(ch)
            + " read=" + std::to_string(readI) + ": must match PtrFrameVector");
    }
}

void GOTestSoundResample::TestRingMirroredSeamReads() {
  static constexpr uint8_t N_CHANNELS = 2;
  static constexpr unsigned N_RING_FRAMES = 12;
  static constexpr unsigned N_POINTS = GOSoundResample::POLYPHASE_POINTS;
  static constexpr unsigned N_TAIL_FRAMES = N_POINTS;
  static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;

  std::vector<float> planar(N_CHANNELS * N_PHYSICAL_FRAMES);

  for (uint8_t ch = 0; ch < N_CHANNELS; ch++) {
    for (unsigned frameI = 0; frameI < N_RING_FRAMES; frameI++)
      planar[ch * N_PHYSICAL_FRAMES + frameI] = ch * 100.0f + frameI;
    // Mirror the first N_POINTS logical frames (wrapped) into the tail, as
    // the documented contract requires the ring owner to do.
    for (unsigned pointI = 0; pointI < N_POINTS; pointI++)
      planar[ch * N_PHYSICAL_FRAMES + N_RING_FRAMES + pointI]
        = ch * 100.0f + (pointI % N_RING_FRAMES);
  }

  GOSoundResample::RingPlanarFrameVector<float, float> ring(
    planar.data(), N_CHANNELS, N_RING_FRAMES, N_TAIL_FRAMES);
  // Starting indices whose N_POINTS-wide read crosses the seam (the seam
  // itself is at index == N_RING_FRAMES; Seek() only accepts indices below
  // that, so the highest start tested is N_RING_FRAMES - 1, whose read runs
  // entirely past the seam except for its first item).
  const unsigned startIndices[] = {
    N_RING_FRAMES - 7,
    N_RING_FRAMES - 6,
    N_RING_FRAMES - 5,
    N_RING_FRAMES - 4,
    N_RING_FRAMES - 3,
    N_RING_FRAMES - 2,
    N_RING_FRAMES - 1};

  for (uint8_t ch = 0; ch < N_CHANNELS; ch++)
    for (unsigned startIndex : startIndices) {
      ring.Seek(startIndex, ch);
      for (unsigned pointI = 0; pointI < N_POINTS; pointI++) {
        const float expected
          = ch * 100.0f + ((startIndex + pointI) % N_RING_FRAMES);

        GOAssert(
          ring.NextItem() == expected,
          "ch=" + std::to_string(ch) + " start=" + std::to_string(startIndex)
            + " step=" + std::to_string(pointI) + ": must read wrapped value");
      }
    }
}

void GOTestSoundResample::TestRingNormalizePosition() {
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;
  static constexpr unsigned N_POINTS = GOSoundResample::POLYPHASE_POINTS;

  // Growth of 1 index per Inc() call (fractionIncrement == UPSAMPLE_FACTOR),
  // small ring, enough steps to wrap several times. The ring's data buffer
  // itself is never read here - only NormalizePosition() is exercised. The
  // physical size still follows the class's real margin contract (logical
  // size + N_POINTS), like every other test's ring, even though nothing
  // here reads into that margin.
  {
    static constexpr unsigned N_RING_FRAMES = 5;
    static constexpr unsigned N_TAIL_FRAMES = N_POINTS;
    static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;
    static constexpr unsigned N_STEPS = 17;

    std::vector<float> planar(N_PHYSICAL_FRAMES);
    GOSoundResample::RingPlanarFrameVector<float, float> ring(
      planar.data(), 1, N_RING_FRAMES, N_TAIL_FRAMES);
    GOSoundResample::ResamplingPosition pos;

    pos.Init();
    for (unsigned step = 1; step <= N_STEPS; step++) {
      pos.Inc(UPSAMPLE_FACTOR);
      ring.NormalizePosition(pos);
      GOAssert(
        pos.GetIndex() == step % N_RING_FRAMES,
        "growth=1 step " + std::to_string(step)
          + ": index must match (unbounded index) % nRingFrames");
    }
  }

  // Growth of 2 indices per Inc() call, a different ring size - confirms
  // the single-subtract correction also holds for a larger per-call step.
  {
    static constexpr unsigned N_RING_FRAMES = 7;
    static constexpr unsigned N_TAIL_FRAMES = N_POINTS;
    static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;
    static constexpr unsigned N_STEPS = 20;

    std::vector<float> planar(N_PHYSICAL_FRAMES);
    GOSoundResample::RingPlanarFrameVector<float, float> ring(
      planar.data(), 1, N_RING_FRAMES, N_TAIL_FRAMES);
    GOSoundResample::ResamplingPosition pos;

    pos.Init();
    for (unsigned step = 1; step <= N_STEPS; step++) {
      pos.Inc(UPSAMPLE_FACTOR * 2);
      ring.NormalizePosition(pos);
      GOAssert(
        pos.GetIndex() == (2 * step) % N_RING_FRAMES,
        "growth=2 step " + std::to_string(step)
          + ": index must match (unbounded index) % nRingFrames");
    }
  }
}

void GOTestSoundResample::TestRingResamplerIntegration() {
  static constexpr uint8_t N_CHANNELS = 2;
  static constexpr unsigned N_RING_FRAMES = 12;
  static constexpr unsigned N_POINTS = GOSoundResample::POLYPHASE_POINTS;
  static constexpr unsigned N_TAIL_FRAMES = N_POINTS;
  static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;
  static constexpr unsigned N_OUT_FRAMES = 10;
  static constexpr unsigned N_OUT_ITEMS = N_OUT_FRAMES * N_CHANNELS;
  static constexpr unsigned FLAT_SIZE = 64;
  static constexpr unsigned START_INDEX = 8;
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;

  // A per-channel signal that repeats every N_RING_FRAMES frames - the
  // ring's planar (with mirrored tail) and the flat reference's "manually
  // unwrapped" layout are two different representations of the same
  // logical values. The per-channel offset means a channel-stride bug
  // (e.g. reading channel 1 from channel 0's own tail mirror) shows up as
  // a value mismatch, not a coincidentally-equal one.
  auto logicalValue = [](uint8_t ch, unsigned frameI) {
    return (float)(ch * 100 + frameI % N_RING_FRAMES);
  };

  std::vector<float> planar(N_CHANNELS * N_PHYSICAL_FRAMES);

  for (uint8_t ch = 0; ch < N_CHANNELS; ch++) {
    for (unsigned frameI = 0; frameI < N_RING_FRAMES; frameI++)
      planar[ch * N_PHYSICAL_FRAMES + frameI] = logicalValue(ch, frameI);
    for (unsigned pointI = 0; pointI < N_POINTS; pointI++)
      planar[ch * N_PHYSICAL_FRAMES + N_RING_FRAMES + pointI]
        = logicalValue(ch, pointI);
  }

  std::vector<float> flat(FLAT_SIZE * N_CHANNELS);

  for (unsigned frameI = 0; frameI < FLAT_SIZE; frameI++)
    for (uint8_t ch = 0; ch < N_CHANNELS; ch++)
      flat[frameI * N_CHANNELS + ch] = logicalValue(ch, frameI);

  // Increments varying around 1x - large enough on average that the
  // resampling position crosses the ring's seam and wraps at least once
  // over N_OUT_FRAMES, starting close to the seam (START_INDEX).
  const uint16_t increments[N_OUT_FRAMES] = {
    UPSAMPLE_FACTOR,
    UPSAMPLE_FACTOR * 3 / 2,
    UPSAMPLE_FACTOR / 2,
    UPSAMPLE_FACTOR,
    UPSAMPLE_FACTOR * 5 / 4,
    UPSAMPLE_FACTOR,
    UPSAMPLE_FACTOR * 3 / 4,
    UPSAMPLE_FACTOR * 3 / 2,
    UPSAMPLE_FACTOR,
    UPSAMPLE_FACTOR};

  GOSoundResample::RingPlanarFrameVector<float, float> fvRing(
    planar.data(), N_CHANNELS, N_RING_FRAMES, N_TAIL_FRAMES);
  GOSoundResample::PtrFrameVector<float, float, N_CHANNELS> fvFlat(flat.data());
  GOSoundResample::ResamplingPosition posRing;
  GOSoundResample::ResamplingPosition posFlat;

  posRing.Init(START_INDEX);
  posFlat.Init(START_INDEX);

  GOSoundResample resampler;
  GOSoundResample::PolyphaseResampler polyphaseResampler(resampler);
  // Planar layout: channel c's frame f is at output[c * N_OUT_FRAMES + f].
  std::vector<float> outRing(N_OUT_ITEMS);
  std::vector<float> outFlat(N_OUT_ITEMS);

  polyphaseResampler.ResampleBlockVariableRatePlanar<
    GOSoundResample::RingPlanarFrameVector<float, float>>(
    posRing,
    fvRing,
    increments,
    N_OUT_FRAMES,
    N_CHANNELS,
    outRing.data(),
    N_OUT_FRAMES);
  polyphaseResampler.ResampleBlockVariableRatePlanar<
    GOSoundResample::PtrFrameVector<float, float, N_CHANNELS>>(
    posFlat,
    fvFlat,
    increments,
    N_OUT_FRAMES,
    N_CHANNELS,
    outFlat.data(),
    N_OUT_FRAMES);

  GOAssert(
    posFlat.GetIndex() >= N_RING_FRAMES,
    "test setup must actually cross the ring's seam at least once");
  for (unsigned itemI = 0; itemI < N_OUT_ITEMS; itemI++)
    GOAssert(
      are_close(outFlat[itemI], outRing[itemI]),
      "item " + std::to_string(itemI)
        + ": RingPlanarFrameVector output must match PtrFrameVector output "
          "(within tolerance) over the equivalent unwrapped source");
  GOAssert(
    posRing.GetIndex() == posFlat.GetIndex() % N_RING_FRAMES,
    "final ring index must match the unwrapped index modulo nRingFrames");
}

void GOTestSoundResample::TestRateToFractionIncrement() {
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;

  // Usable at compile time
  static_assert(
    GOSoundResample::rateToFractionIncrement(1.0f) == UPSAMPLE_FACTOR);
  static_assert(
    GOSoundResample::rateToFractionIncrement(0.125f) == UPSAMPLE_FACTOR / 8);
  static_assert(
    GOSoundResample::rateToFractionIncrement(8.0f) == UPSAMPLE_FACTOR * 8);

  const float usedRates[] = {0.125f, 0.25f, 1.0f, 4.0f, 8.0f};

  for (float rate : usedRates)
    GOAssert(
      GOSoundResample::rateToFractionIncrement(rate)
        == (unsigned)roundf(rate * UPSAMPLE_FACTOR),
      "rate " + std::to_string(rate) + " must round as roundf() did");

  // The half-unit boundary: the float just below it must round down to 0 (a
  // float sum 0.5 - 2^-25 + 0.5f would tie to 1.0f and give 1), the boundary
  // itself and the float just above it up to 1
  const float halfUnit = 0.5f / UPSAMPLE_FACTOR;

  GOAssert(
    GOSoundResample::rateToFractionIncrement(std::nextafter(halfUnit, 0.0f))
      == 0,
    "the float just below the half unit must round to 0");
  GOAssert(
    GOSoundResample::rateToFractionIncrement(halfUnit) == 1,
    "the half unit must round up to 1");
  GOAssert(
    GOSoundResample::rateToFractionIncrement(std::nextafter(halfUnit, 1.0f))
      == 1,
    "the float just above the half unit must round to 1");
  GOAssert(
    GOSoundResample::rateToFractionIncrement(0.0f) == 0, "0 must give 0");
  GOAssert(
    GOSoundResample::rateToFractionIncrement(GOSoundResample::MIN_RATE)
      == GOSoundResample::MIN_FRACTION_INCREMENT,
    "MIN_RATE must give the smallest non-zero increment");
  GOAssert(
    GOSoundResample::rateToFractionIncrement(
      std::nextafter(GOSoundResample::MIN_RATE, 0.0f))
      == 0,
    "the float just below MIN_RATE must give 0");

  // Large rates, where the float spacing of the sum would reach 1
  for (float rate : {1024.25f, 2000.3f, 100000.7f})
    GOAssert(
      GOSoundResample::rateToFractionIncrement(rate)
        == (unsigned)roundf(rate * UPSAMPLE_FACTOR),
      "large rate " + std::to_string(rate) + " must round as roundf() did");

  // A grid of non-negative rates, including cents-derived ones
  for (unsigned i = 0; i <= 4000; i++) {
    const float rate = 0.0001f + i * 0.002f;

    GOAssert(
      GOSoundResample::rateToFractionIncrement(rate)
        == (unsigned)roundf(rate * UPSAMPLE_FACTOR),
      "rate " + std::to_string(rate) + " must round as roundf() did");
  }
  for (int cents = -2400; cents <= 2400; cents += 7) {
    const float rate = std::exp2(cents / 1200.0f);

    GOAssert(
      GOSoundResample::rateToFractionIncrement(rate)
        == (unsigned)roundf(rate * UPSAMPLE_FACTOR),
      "cents " + std::to_string(cents) + " must round as roundf() did");
  }
}

void GOTestSoundResample::TestMaxFractionIncrement() {
  static constexpr unsigned MAX_INC = GOSoundResample::MAX_FRACTION_INCREMENT;
  static constexpr unsigned MAX_RATE = GOSoundResample::MAX_RATE;
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;

  static_assert(
    GOSoundResample::rateToFractionIncrement((float)MAX_RATE) == MAX_INC);
  GOAssert(
    GOSoundResample::rateToFractionIncrement((float)MAX_RATE) == MAX_INC,
    "MAX_RATE must give MAX_FRACTION_INCREMENT");

  // The largest increment from the largest fraction must not wrap
  GOSoundResample::ResamplingPosition pos;

  pos.Init(0);
  pos.Inc(UPSAMPLE_FACTOR - 1);
  GOAssert(pos.IsValid(), "a position after Init() and Inc() must be valid");
  GOAssert(
    pos.GetIndex() == 0 && pos.GetFraction() == UPSAMPLE_FACTOR - 1,
    "the fraction must be the largest one");
  pos.Inc(MAX_INC);
  GOAssert(pos.IsValid(), "a position after Inc(MAX) must be valid");
  GOAssert(
    pos.GetIndex() == MAX_RATE && pos.GetFraction() == UPSAMPLE_FACTOR - 1,
    "Inc(MAX_FRACTION_INCREMENT) from the largest fraction must not wrap");

  // The same starting fraction from several other positions, via the 64-bit
  // reference
  for (unsigned startFraction :
       {0u, 1u, UPSAMPLE_FACTOR / 2, UPSAMPLE_FACTOR - 1}) {
    GOSoundResample::ResamplingPosition p;

    p.Init(0);
    p.Inc(startFraction);

    const uint64_t sum = (uint64_t)startFraction + MAX_INC;

    p.Inc(MAX_INC);
    GOAssert(
      p.GetIndex() == (sum >> GOSoundResample::UPSAMPLE_BITS)
        && p.GetFraction() == (sum & GOSoundResample::UPSAMPLE_MASK),
      "Inc(MAX_FRACTION_INCREMENT) from fraction "
        + std::to_string(startFraction) + " must match the 64-bit sum");
  }
}

void GOTestSoundResample::TestRingOneFrameStep() {
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;
  static constexpr unsigned N_POINTS = GOSoundResample::POLYPHASE_POINTS;
  // A one-frame ring at the rate 1: the increment advances exactly one whole
  // ring, which a single subtract of NormalizePosition() still corrects
  static constexpr unsigned N_RING_FRAMES = 1;
  static constexpr unsigned N_TAIL_FRAMES = N_POINTS;
  static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;

  std::vector<float> planar(N_PHYSICAL_FRAMES, 0.0f);
  GOSoundResample::RingPlanarFrameVector<float, float> ring(
    planar.data(), 1, N_RING_FRAMES, N_TAIL_FRAMES);
  GOSoundResample::ResamplingPosition pos;

  pos.Init();
  // Does not trip the assert in a Debug build
  ring.AssertIncrementFits(UPSAMPLE_FACTOR);
  for (unsigned step = 0; step < 4; step++) {
    pos.Inc(UPSAMPLE_FACTOR);
    ring.NormalizePosition(pos);
    GOAssert(
      pos.GetIndex() == 0 && pos.GetFraction() == 0,
      "a one-frame ring at the rate 1 must stay at the index 0");
  }
}

void GOTestSoundResample::TestGetIndexIncrementByUnits() {
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;

  const unsigned startFractions[]
    = {0, 1, UPSAMPLE_FACTOR / 2, UPSAMPLE_FACTOR - 1};
  unsigned seed = 12345;

  for (unsigned startFraction : startFractions) {
    for (unsigned iteration = 0; iteration < 200; iteration++) {
      GOSoundResample::ResamplingPosition pos;
      uint64_t nUnits = 0;

      pos.Init(100);
      // Set the starting fraction by one Inc() from the zero fraction
      pos.Inc(startFraction);

      const unsigned startIndex = pos.GetIndex();

      GOAssert(pos.GetFraction() == startFraction, "the starting fraction");
      for (unsigned stepI = 0; stepI < 1 + iteration % 50; stepI++) {
        seed = seed * 1103515245u + 12345u;

        const unsigned increment = (seed >> 8) % (8 * UPSAMPLE_FACTOR + 1);

        pos.Inc(increment);
        nUnits += increment;
        GOAssert(
          GOSoundResample::getIndexIncrementByUnits(startFraction, nUnits)
            == pos.GetIndex() - startIndex,
          "the index growth must match after " + std::to_string(stepI + 1)
            + " increments");
      }
    }
  }
}

void GOTestSoundResample::TestComputeNUnitsToReach() {
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;

  const unsigned fractions[] = {0, 1, UPSAMPLE_FACTOR - 1};
  const unsigned nFramesCases[] = {1, 2, 10};

  for (unsigned fraction : fractions) {
    GOAssert(
      GOSoundResample::computeMinNUnitsToReach(fraction, 0) == 0,
      "computeMinNUnitsToReach(f, 0) must be 0");
    for (unsigned k : nFramesCases) {
      const uint64_t minUnits
        = GOSoundResample::computeMinNUnitsToReach(fraction, k);
      const uint64_t maxUnits
        = GOSoundResample::computeMaxNUnitsToReach(fraction, k);
      const std::string caseName
        = " (f=" + std::to_string(fraction) + ", k=" + std::to_string(k) + ")";

      GOAssert(minUnits == maxUnits, "both helpers give k * F - f" + caseName);

      // Inc()-ing exactly that many units lands on index + k, fraction 0
      GOSoundResample::ResamplingPosition pos;

      pos.Init(0);
      pos.Inc(fraction);

      const unsigned startIndex = pos.GetIndex();

      pos.Inc((unsigned)minUnits);
      GOAssert(
        pos.GetIndex() == startIndex + k && pos.GetFraction() == 0,
        "the exact sum lands on index + k with a zero fraction" + caseName);

      // One unit fewer: one frame short (min) / still within the bound (max)
      GOAssert(
        GOSoundResample::getIndexIncrementByUnits(fraction, minUnits - 1)
          == k - 1,
        "one unit fewer stays one frame short" + caseName);
      // One unit more: the minimum is exceeded, the maximum bound is passed
      GOAssert(
        GOSoundResample::getIndexIncrementByUnits(fraction, minUnits + 1) >= k,
        "one unit more reaches k frames" + caseName);
      GOAssert(
        GOSoundResample::getIndexIncrementByUnits(fraction, maxUnits + 1) == k,
        "one unit more than the maximum is past index + k" + caseName);
    }
  }

  // The equivalences on a grid of f, n, k
  for (unsigned fraction = 0; fraction < UPSAMPLE_FACTOR; fraction += 1021)
    for (unsigned k = 1; k <= 5; k++)
      for (uint64_t n = 0; n < 6 * (uint64_t)UPSAMPLE_FACTOR; n += 997) {
        const unsigned nFramesAdvanced
          = GOSoundResample::getIndexIncrementByUnits(fraction, n);
        const bool isBeforeOrOn = nFramesAdvanced < k
          || (nFramesAdvanced == k
              && ((fraction + n) & GOSoundResample::UPSAMPLE_MASK) == 0);

        GOAssert(
          (nFramesAdvanced >= k)
            == (n >= GOSoundResample::computeMinNUnitsToReach(fraction, k)),
          "min equivalence on the grid");
        GOAssert(
          isBeforeOrOn
            == (n <= GOSoundResample::computeMaxNUnitsToReach(fraction, k)),
          "max equivalence on the grid");
      }
}

void GOTestSoundResample::TestIsSameRate() {
  static constexpr float STEP = 1.0f / GOSoundResample::UPSAMPLE_FACTOR;
  const unsigned unityIncrement
    = GOSoundResample::rateToFractionIncrement(1.0f);

  GOAssert(
    GOSoundResample::isSameRate(unityIncrement),
    "the rate 1.0f must be the same rate");

  // the ratio scales the base increment
  GOAssert(
    GOSoundResample::isSameRate(
      GOSoundResample::scaleResamplerPosIncrement(unityIncrement, 1.0f)),
    "the ratio 1.0 keeps the rate");
  GOAssert(
    !GOSoundResample::isSameRate(
      GOSoundResample::scaleResamplerPosIncrement(unityIncrement, 0.5f)),
    "the ratio 0.5 changes the rate");

  const float notSameRates[] = {0.5f, 1.5f, 1.0f + STEP, 1.0f - STEP};

  for (float rate : notSameRates)
    GOAssert(
      !GOSoundResample::isSameRate(
        GOSoundResample::rateToFractionIncrement(rate)),
      "rate " + std::to_string(rate) + " is not the same");
}

void GOTestSoundResample::TestRingGetChannelVector() {
  static constexpr unsigned N_CHANNELS = 3;
  static constexpr unsigned N_RING_FRAMES = 12;
  static constexpr unsigned N_POINTS = GOSoundResample::POLYPHASE_POINTS;
  static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_POINTS;

  std::vector<float> planar(N_CHANNELS * N_PHYSICAL_FRAMES);

  for (unsigned ch = 0; ch < N_CHANNELS; ch++)
    for (unsigned frameI = 0; frameI < N_PHYSICAL_FRAMES; frameI++)
      planar[ch * N_PHYSICAL_FRAMES + frameI]
        = ch * 100.0f + (frameI % N_RING_FRAMES);

  GOSoundResample::RingPlanarFrameVector<float, float> ring(
    planar.data(), N_CHANNELS, N_RING_FRAMES, N_POINTS);

  for (unsigned ch = 0; ch < N_CHANNELS; ch++) {
    auto channelRing = ring.GetChannelVector(ch);

    GOAssert(channelRing.m_NChannels == 1, "must be one channel");
    for (unsigned startI = 0; startI < N_RING_FRAMES; startI++) {
      channelRing.Seek(startI, 0);
      ring.Seek(startI, ch);
      for (unsigned pointI = 0; pointI < N_POINTS; pointI++)
        GOAssert(
          channelRing.NextItem() == ring.NextItem(),
          "ch=" + std::to_string(ch) + " start=" + std::to_string(startI)
            + " point=" + std::to_string(pointI));
    }
  }
}

template <class ResamplerT>
static void assert_constant_rate_planar(
  GOTestSoundResample &test,
  const ResamplerT &resampler,
  unsigned nChannels,
  float rate,
  const std::string &caseName) {
  using Ring = GOSoundResample::RingPlanarFrameVector<float, float>;
  static constexpr unsigned N_RING_FRAMES = 40;
  static constexpr unsigned N_TAIL_FRAMES = ResamplerT::VECTOR_LENGTH;
  static constexpr unsigned N_PHYSICAL_FRAMES = N_RING_FRAMES + N_TAIL_FRAMES;
  static constexpr unsigned N_OUT_FRAMES = 30;
  static constexpr unsigned START_INDEX = 30;

  std::vector<float> planar(nChannels * N_PHYSICAL_FRAMES);

  for (unsigned ch = 0; ch < nChannels; ch++)
    for (unsigned frameI = 0; frameI < N_PHYSICAL_FRAMES; frameI++)
      planar[ch * N_PHYSICAL_FRAMES + frameI]
        = std::sin(0.37f * (frameI % N_RING_FRAMES)) + ch;

  Ring ring(planar.data(), nChannels, N_RING_FRAMES, N_TAIL_FRAMES);
  GOSoundResample::ResamplingPosition posConst;
  GOSoundResample::ResamplingPosition posVar;

  const unsigned fractionIncrement
    = GOSoundResample::rateToFractionIncrement(rate);

  posConst.Init(START_INDEX);
  posVar.Init(START_INDEX);
  // a non-zero starting fraction
  posConst.Inc(1000);
  posVar.Inc(1000);

  const std::vector<uint16_t> increments(
    N_OUT_FRAMES, (uint16_t)fractionIncrement);
  std::vector<float> outConst(nChannels * N_OUT_FRAMES);
  std::vector<float> outVar(nChannels * N_OUT_FRAMES);

  resampler.template ResampleBlockConstantRatePlanar<Ring>(
    fractionIncrement,
    posConst,
    ring,
    N_OUT_FRAMES,
    nChannels,
    outConst.data(),
    N_OUT_FRAMES);
  resampler.template ResampleBlockVariableRatePlanar<Ring>(
    posVar,
    ring,
    increments.data(),
    N_OUT_FRAMES,
    nChannels,
    outVar.data(),
    N_OUT_FRAMES);

  // within a tolerance, not bit-exact: see assert_constant_rate_equivalent()
  for (unsigned itemI = 0, n = outConst.size(); itemI < n; itemI++)
    test.GOAssert(
      are_close(outVar[itemI], outConst[itemI]),
      caseName + ": item " + std::to_string(itemI)
        + " must equal the variable-rate one");
  test.GOAssert(
    posConst.GetIndex() == posVar.GetIndex()
      && posConst.GetFraction() == posVar.GetFraction(),
    caseName + ": the final position must be the same");
}

void GOTestSoundResample::TestConstantRatePlanar() {
  GOSoundResample resample;
  const float rates[] = {0.5f, 1.0f, 1.5f};

  for (unsigned nChannels = 1; nChannels <= 3; nChannels++)
    for (float rate : rates) {
      const std::string name
        = std::to_string(nChannels) + "ch rate " + std::to_string(rate);

      assert_constant_rate_planar(
        *this,
        GOSoundResample::LinearResampler(resample),
        nChannels,
        rate,
        "linear " + name);
      assert_constant_rate_planar(
        *this,
        GOSoundResample::PolyphaseResampler(resample),
        nChannels,
        rate,
        "polyphase " + name);
      assert_constant_rate_planar(
        *this,
        GOSoundResample::BandlimitedResampler(
          resample, GOSoundResample::rateToFractionIncrement(rate)),
        nChannels,
        rate,
        "sinc " + name);
    }
}

void GOTestSoundResample::TestScaleResamplerPosIncrement() {
  static constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;
  static constexpr unsigned MAX_INC = GOSoundResample::MAX_FRACTION_INCREMENT;

  // the ratio 1.0 keeps the increment, the ratio 2.0 doubles it
  GOAssert(
    GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, 1.0f)
      == UPSAMPLE_FACTOR,
    "the ratio 1.0 must keep the increment");
  GOAssert(
    GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, 2.0f)
      == 2 * UPSAMPLE_FACTOR,
    "the ratio 2.0 must double the increment");

  // The result is computed from the base only, so 100 cents up from the base
  // and back many times cannot drift
  const float centUp = std::pow(2.0f, 100.0f / 1200.0f);
  unsigned increment = UPSAMPLE_FACTOR;

  for (unsigned i = 0; i < 1000; i++) {
    increment
      = GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, centUp);
    increment
      = GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, 1.0f);
  }
  GOAssert(
    increment == UPSAMPLE_FACTOR, "the ratio 1.0 must return exactly to unity");
  GOAssert(
    GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, centUp)
      == (unsigned)std::lround((double)centUp * UPSAMPLE_FACTOR),
    "the result must depend on the base and the ratio only");

  // limits
  GOAssert(
    GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, 1e9f)
      == MAX_INC,
    "a huge ratio must be limited to MAX_FRACTION_INCREMENT");
  GOAssert(
    GOSoundResample::scaleResamplerPosIncrement(UPSAMPLE_FACTOR, 1e-9f)
      == GOSoundResample::MIN_FRACTION_INCREMENT,
    "a tiny ratio must be limited to MIN_FRACTION_INCREMENT");
}

namespace {
/** The outcome of taking all the chunks of a ChunkedIncrements */
struct ChunkedOutcome {
  // The source position after the last chunk, in source units
  uint64_t nDoneSourceUnits;
  // The length of the last chunk in target frames
  unsigned nLastChunkTargetFrames;
  // Whether the position was never above the exact straight line
  bool isNeverAboveExact;
};
} // namespace

/**
 * Takes all the chunks of a ChunkedIncrements and adds up the source
 * position the way ReadBlock() would advance it.
 * @param nSourceFrames the source frames to consume in total
 * @param nTargetFrames the target frames to render in total
 * @param nChunkTargetFrames the length of a chunk in target frames; the last
 *   chunk may be shorter
 * @return the final position, the last chunk and whether the position stayed
 *   at or below the exact line after every chunk
 */
static ChunkedOutcome take_all_chunks(
  unsigned nSourceFrames, unsigned nTargetFrames, unsigned nChunkTargetFrames) {
  GOSoundResample::ChunkedIncrements increments(nSourceFrames, nTargetFrames);
  const uint64_t nTotalSourceUnits
    = (uint64_t)nSourceFrames * GOSoundResample::UPSAMPLE_FACTOR;
  ChunkedOutcome outcome = {0, 0, true};
  unsigned firstTargetFrameI;

  while ((firstTargetFrameI = increments.GetDoneTargetFrames())
         < nTargetFrames) {
    outcome.nLastChunkTargetFrames
      = std::min(nChunkTargetFrames, nTargetFrames - firstTargetFrameI);
    outcome.nDoneSourceUnits
      += (uint64_t)increments.NextChunkIncrement(outcome.nLastChunkTargetFrames)
      * outcome.nLastChunkTargetFrames;

    // The exact position is nTotalSourceUnits * nDone / nTargetFrames; both
    // sides are multiplied by nTargetFrames to stay in integers
    const uint64_t nDoneTargetFrames = increments.GetDoneTargetFrames();

    outcome.isNeverAboveExact = outcome.isNeverAboveExact
      && outcome.nDoneSourceUnits * nTargetFrames
        <= nTotalSourceUnits * nDoneTargetFrames;
  }
  return outcome;
}

void GOTestSoundResample::TestChunkedIncrementsError() {
  struct Case {
    unsigned nSourceFrames;
    unsigned nTargetFrames;
  };
  // 100001: a 673-frame last chunk, 99329: a 1-frame last chunk,
  // 1900000 / 21168000: a long run (no 64-bit overflow), 48 / 262144: 1.5
  // units per target frame, near MIN_RATE
  const Case cases[] = {
    {480, 100000},
    {480, 100001},
    {480, 99329},
    {1900000, 21168000},
    {48, 262144},
    {48, 262145}};

  for (const Case &testCase : cases)
    for (const unsigned nChunkTargetFrames : {1u, 32u, 1024u}) {
      const ChunkedOutcome outcome = take_all_chunks(
        testCase.nSourceFrames, testCase.nTargetFrames, nChunkTargetFrames);
      const uint64_t nExactSourceUnits
        = (uint64_t)testCase.nSourceFrames * GOSoundResample::UPSAMPLE_FACTOR;

      GOAssert(
        outcome.isNeverAboveExact,
        "the position must never be above the exact line");
      GOAssert(
        outcome.nDoneSourceUnits <= nExactSourceUnits
          && nExactSourceUnits - outcome.nDoneSourceUnits
            < testCase.nTargetFrames,
        "the position must end short of the exact end by less than the number "
        "of the target frames");
    }
}

void GOTestSoundResample::TestChunkedIncrementsNearMaxRate() {
  constexpr unsigned N_TARGET_FRAMES = 130;
  constexpr unsigned MAX_RATE = GOSoundResample::MAX_RATE;
  // Rounding down the first chunk raises the average of the rest above
  // MAX_FRACTION_INCREMENT, so the last increment must be clamped
  const unsigned nSourceFrames = MAX_RATE * N_TARGET_FRAMES - 1;
  GOSoundResample::ChunkedIncrements increments(nSourceFrames, N_TARGET_FRAMES);
  const unsigned firstIncrement
    = increments.NextChunkIncrement(N_TARGET_FRAMES - 1);
  const unsigned lastIncrement = increments.NextChunkIncrement(1);
  const uint64_t nDoneUnits
    = (uint64_t)firstIncrement * (N_TARGET_FRAMES - 1) + lastIncrement;
  const uint64_t nExactUnits
    = (uint64_t)nSourceFrames * GOSoundResample::UPSAMPLE_FACTOR;

  GOAssert(
    firstIncrement <= GOSoundResample::MAX_FRACTION_INCREMENT
      && lastIncrement == GOSoundResample::MAX_FRACTION_INCREMENT,
    "the increments must not exceed MAX_FRACTION_INCREMENT");
  GOAssert(
    nDoneUnits <= nExactUnits && nExactUnits - nDoneUnits < N_TARGET_FRAMES,
    "the clamped position must end short of the exact end by less than the "
    "number of the target frames");
}

void GOTestSoundResample::TestChunkedIncrementsIsSupported() {
  using Increments = GOSoundResample::ChunkedIncrements;
  constexpr unsigned UPSAMPLE_FACTOR = GOSoundResample::UPSAMPLE_FACTOR;
  constexpr unsigned MAX_RATE = GOSoundResample::MAX_RATE;

  GOAssert(
    Increments::IsSupported(1, UPSAMPLE_FACTOR),
    "one source unit per target frame is the slowest supported rate");
  GOAssert(
    !Increments::IsSupported(1, UPSAMPLE_FACTOR + 1),
    "a rate below one source unit per target frame is not supported");
  GOAssert(
    !Increments::IsSupported(0, 5) && !Increments::IsSupported(1, 0),
    "no source or no target frames are not supported");
  GOAssert(
    Increments::IsSupported(MAX_RATE, 1),
    "the fastest supported rate is MAX_RATE");
  GOAssert(
    !Increments::IsSupported(MAX_RATE + 1, 1),
    "a rate above MAX_RATE is not supported");
}

void GOTestSoundResample::TestChunkedIncrementsExactRates() {
  using Resample = GOSoundResample;
  struct Case {
    unsigned nSourceFrames;
    unsigned nTargetFrames;
    unsigned expectedIncrement;
  };
  constexpr unsigned N_CHUNK_TARGET_FRAMES = 100;
  const Case cases[] = {
    {2000, 1000, 2 * Resample::UPSAMPLE_FACTOR},
    {1000, 1000, Resample::UPSAMPLE_FACTOR},
    {1000, 2000, Resample::UPSAMPLE_FACTOR / 2},
    // MIN_RATE: one source frame for UPSAMPLE_FACTOR target frames
    {1, Resample::UPSAMPLE_FACTOR, Resample::MIN_FRACTION_INCREMENT}};

  for (const Case &testCase : cases) {
    Resample::ChunkedIncrements increments(
      testCase.nSourceFrames, testCase.nTargetFrames);
    unsigned nDoneTargetFrames = 0;

    while (nDoneTargetFrames < testCase.nTargetFrames) {
      const unsigned nChunkTargetFrames = std::min(
        N_CHUNK_TARGET_FRAMES, testCase.nTargetFrames - nDoneTargetFrames);

      GOAssert(
        increments.NextChunkIncrement(nChunkTargetFrames)
          == testCase.expectedIncrement,
        "an exact rate must give the same increment to every chunk");
      nDoneTargetFrames += nChunkTargetFrames;
      GOAssert(
        increments.GetDoneTargetFrames() == nDoneTargetFrames,
        "GetDoneTargetFrames() must follow the chunks");
    }
  }
}

/** Hides GetCurrPtr() of a vector, so it is always read item by item */
template <class ItemT, class ResItemT, uint8_t nChannels>
class ScalarFrameVector
  : public GOSoundResample::PtrFrameVector<ItemT, ResItemT, nChannels> {
public:
  using GOSoundResample::PtrFrameVector<ItemT, ResItemT, nChannels>::
    PtrFrameVector;
  const ItemT *GetCurrPtr() const = delete;
};

template <class ResamplerT, class ItemT, class ResItemT, uint8_t nChannels>
static void assert_stereo_matches_scalar(GOTest &test, double fullScale) {
  using Resample = GOSoundResample;
  using Vector = Resample::PtrFrameVector<ItemT, ResItemT, nChannels>;
  using ScalarVector = ScalarFrameVector<ItemT, ResItemT, nChannels>;
  constexpr unsigned N_OUT_FRAMES = 200;
  constexpr unsigned INCREMENT = Resample::UPSAMPLE_FACTOR * 21 / 20;
  constexpr unsigned FRACTION = 1234;
  const unsigned nItems = (Resample::getIndexIncrementByUnits(
                             FRACTION, uint64_t(N_OUT_FRAMES - 1) * INCREMENT)
                           + ResamplerT::VECTOR_LENGTH)
    * nChannels;
  // Not a vector: the memory must end exactly after the last item
  const auto pItems = std::make_unique<ItemT[]>(nItems);
  uint32_t random = 1;

  for (unsigned itemI = 0; itemI < nItems; ++itemI) {
    random = random * 1664525u + 1013904223u;
    // -1..1 including the extremes of both signs
    const double value
      = itemI % 16 < 2 ? (itemI % 2 ? 1.0 : -1.0) : random / 2147483648.0 - 1.0;

    pItems[itemI] = ItemT(ResItemT(value * fullScale));
  }

  const Resample resample;
  const ResamplerT resampler(resample, INCREMENT);
  Vector vector(pItems.get());
  ScalarVector scalarVector(pItems.get());
  Resample::ResamplingPosition position;
  Resample::ResamplingPosition scalarPosition;
  float actual[2 * N_OUT_FRAMES];
  float expected[2 * N_OUT_FRAMES];

  position.Init(0, FRACTION);
  scalarPosition.Init(0, FRACTION);
  resampler.template ResampleBlock<Vector, 2>(
    INCREMENT, position, vector, actual, N_OUT_FRAMES);
  resampler.template ResampleBlock<ScalarVector, 2>(
    INCREMENT, scalarPosition, scalarVector, expected, N_OUT_FRAMES);
  for (unsigned i = 0; i < 2 * N_OUT_FRAMES; ++i)
    test.GOAssert(
      std::abs(actual[i] - expected[i]) <= 2e-6 * fullScale,
      std::format(
        "{} bytes, {} channels, {} points, item {}: {} instead of {}",
        sizeof(ItemT),
        nChannels,
        ResamplerT::VECTOR_LENGTH,
        i,
        actual[i],
        expected[i]));
  test.GOAssert(
    position.GetIndex() == scalarPosition.GetIndex()
      && position.GetFraction() == scalarPosition.GetFraction(),
    "The final positions must be the same");
}

template <class ItemT, class ResItemT>
static void assert_stereo_matches_scalar(GOTest &test, double fullScale) {
  using Polyphase = GOSoundResample::PolyphaseResampler;
  using Bandlimited = GOSoundResample::BandlimitedResampler;

  assert_stereo_matches_scalar<Polyphase, ItemT, ResItemT, 1>(test, fullScale);
  assert_stereo_matches_scalar<Polyphase, ItemT, ResItemT, 2>(test, fullScale);
  assert_stereo_matches_scalar<Bandlimited, ItemT, ResItemT, 1>(
    test, fullScale);
  assert_stereo_matches_scalar<Bandlimited, ItemT, ResItemT, 2>(
    test, fullScale);
}

void GOTestSoundResample::TestStereoMatchesScalar() {
  assert_stereo_matches_scalar<GOInt8, int>(*this, 0x7f);
  assert_stereo_matches_scalar<GOInt16, int>(*this, 0x7fff);
  assert_stereo_matches_scalar<GOInt24, int>(*this, 0x7fffff);
  assert_stereo_matches_scalar<GOInt32, int>(*this, 0x7fffff);
  assert_stereo_matches_scalar<int, int>(*this, 0x7fffff);
  assert_stereo_matches_scalar<GOFloat32, float>(*this, 1.0);
  assert_stereo_matches_scalar<float, float>(*this, 1.0);
}

void GOTestSoundResample::run() {
  GO_RUN_TEST(TestBandlimitedInterpolation())
  GO_RUN_TEST(TestBandlimitedVariableRatePlanar())
  GO_RUN_TEST(TestScaleResamplerPosIncrement())
  GO_RUN_TEST(TestIsSameRate())
  GO_RUN_TEST(TestRingGetChannelVector())
  GO_RUN_TEST(TestConstantRatePlanar())
  GO_RUN_TEST(TestConstantRateEquivalence())
  GO_RUN_TEST(TestVaryingRateCorrectness())
  GO_RUN_TEST(TestVaryingRateMaxIncrement())
  GO_RUN_TEST(TestRingNonWrappingReads())
  GO_RUN_TEST(TestRingMirroredSeamReads())
  GO_RUN_TEST(TestRingNormalizePosition())
  GO_RUN_TEST(TestRingResamplerIntegration())
  GO_RUN_TEST(TestRateToFractionIncrement())
  GO_RUN_TEST(TestMaxFractionIncrement())
  GO_RUN_TEST(TestRingOneFrameStep())
  GO_RUN_TEST(TestGetIndexIncrementByUnits())
  GO_RUN_TEST(TestComputeNUnitsToReach())
  GO_RUN_TEST(TestChunkedIncrementsError())
  GO_RUN_TEST(TestChunkedIncrementsExactRates())
  GO_RUN_TEST(TestChunkedIncrementsNearMaxRate())
  GO_RUN_TEST(TestChunkedIncrementsIsSupported())
  GO_RUN_TEST(TestStereoMatchesScalar())
}
