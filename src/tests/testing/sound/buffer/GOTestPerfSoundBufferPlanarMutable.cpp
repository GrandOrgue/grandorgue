/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2024-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundBufferPlanarMutable.h"

#include <cmath>
#include <iostream>

#include "sound/buffer/GOSoundBufferMutable.h"
#include "sound/buffer/GOSoundBufferPlanarMutable.h"

#include "GOTestScope.h"

const std::string GOTestPerfSoundBufferPlanarMutable::TEST_NAME
  = "GOTestPerfSoundBufferPlanarMutable";

// Number of channels (stereo)
static constexpr unsigned NUM_CHANNELS = 2;

// Baseline values for each function and buffer size
// Format: {buffer_size, min_MItems_per_second}
// The 2026-12-12 conversion from Mframes/s multiplied each full-buffer
// operation's values and observed figures below by its two channels. Channel
// operations already process one item per frame; no values were changed.
// Baseline values updated based on CI history (5 GitHub Actions runs of
// this branch, 2026-08-19..08-24, Debug and Release). The original
// baselines were seeded from a handful of local dev-machine runs and were
// consistently too high for GitHub's shared runners; retuned to -10% of
// the observed CI minimum, matching the convention used in
// GOTestPerfSoundBufferMutable.cpp.
// A subsequent round of CI runs (2026-08-26..08-28, both upstream and a
// fork's runners) showed runner-to-runner variance exceeding 10% for
// several entries (e.g. AddChannelFrom+coeff{512} ranged 7762.8..9305.8
// MItems/s across runs) and repeated near-baseline/false-positive FAILs
// for others. Those entries were widened to a -20% margin; see per-entry
// comments below.
// A further recalibration pass (2026-08-29..09-01, ~9 CI runs across both
// GrandOrgue/grandorgue and oleg68/GrandOrgue-official) found several
// entries were still failing under contention from concurrently-running
// jobs on the shared runners. Those were rebaselined to -20% of the
// lowest throughput actually observed across all of these runs.
// A further pass (2026-09-21..09-23, reviewing 3 days of CI history across
// both repos) found CopyFrom{32}, CopyChannelFrom{128}, and
// AddChannelFrom+coeff{32,128} each hit a single-run collapse to roughly
// half their usual throughput while every other run in the same window
// stayed in its normal range and no related code had changed - shared-
// runner contention, not a regression. Those entries were rebaselined to
// -20% of the lowest throughput actually observed.
// A further pass (2026-10-17..31, the CI runs of both
// GrandOrgue/grandorgue and oleg68/GrandOrgue-official made after commit
// 341191074 changed the iteration count) recalculated every entry as -10%
// of the worst throughput observed in that window, rounded down to 2
// significant figures; entries above that value were left unchanged.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_FILL_WITH_SILENCE[] = {
#ifdef NDEBUG
  {32, 3760},   // rebaselined 2026-09-17: min observed 4179.6, -10% margin
  {128, 9980},  // widened to -20% margin: CI run 33184580207 observed
                // 12478.8, well below the previous 18175.8 minimum
  {512, 11400}, // lowered: min observed 12711.4, -10% margin
  {2048, 18000} // lowered: min observed 20044.6, -10% margin
#else
  {32, 3200},  // debug, rebaselined 2026-09-01: min observed 4046.4
               // under contention, -20% margin
  {128, 9800}, // debug, rebaselined 2026-09-01: min observed 12246.6
               // under contention, -20% margin
  {512,
   10320}, // debug, rebaselined 2026-09-17: min observed 11488.4, -10% margin
  {2048, 17800} // debug, lowered: min observed 19669.2, -10% margin
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_COPY_FROM[] = {
#ifdef NDEBUG
  {32, 4160},   // rebaselined 2026-09-21: min observed 5205.2 under
                // contention, -20% margin
  {128, 9000},  // rebaselined 2026-10-16: min observed 10107.0 on CI, -10%
                // margin, rounded down to 2 significant figures
  {512, 12620}, // rebaselined 2026-09-01: min observed 15782.0 under
                // contention, -20% margin
  {2048, 16600} // widened to -20% margin: CI runner variance exceeds 10%
                // (observed as low as 18692.2 on 2026-08-26/28)
#else
  {32, 3000},   // debug, lowered: min observed 3372.6, -10% margin
  {128,
   7420}, // debug, rebaselined 2026-09-17: min observed 8259.8, -10% margin
  {512, 13200}, // debug, rebaselined 2026-10-31: min observed 14738.6 on CI,
                // -10% margin, rounded down to 2 significant figures
  {2048, 15000} // debug, rebaselined 2026-10-31: min observed 16682.4 on CI,
                // -10% margin, rounded down to 2 significant figures
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_FROM[] = {
#ifdef NDEBUG
  {32, 4080},  // rebaselined 2026-09-17: min observed 4542.0, -10% margin
  {128, 7540}, // rebaselined 2026-09-04: min observed 9439.4, -20% margin
  {512, 6400}, // rebaselined 2026-10-16: min observed 7207.4 on CI, -10%
               // margin, rounded down to 2 significant figures
  {2048, 7840} // rebaselined 2026-09-01: min observed 9815.8 under
               // contention, -20% margin
#else
  {32, 1040},   // debug, rebaselined 2026-10-31: min observed 1177.6 on CI,
                // -10% margin, rounded down to 2 significant figures
  {128, 1200},  // debug, rebaselined 2026-10-31: min observed 1355.0 on CI,
                // -10% margin, rounded down to 2 significant figures
  {512, 1240},  // debug, rebaselined 2026-10-31: min observed 1392.8 on CI,
                // -10% margin, rounded down to 2 significant figures
  {2048, 1260}  // debug, rebaselined 2026-10-31: min observed 1414.0 on CI,
                // -10% margin, rounded down to 2 significant figures
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_FROM_COEFF[] = {
#ifdef NDEBUG
  {32, 4200},  // rebaselined 2026-09-28: min observed 4789.6 under CI
               // contention, -10% margin, rounded down to 2 significant
               // figures
  {128, 7000}, // rebaselined 2026-09-01: min observed 8771.6 under
               // contention, -20% margin
  {512, 7400}, // rebaselined 2026-09-01: min observed 9254.2 under
               // contention, -20% margin
  {2048, 8600} // rebaselined 2026-10-31: min observed 9683.6 on CI, -10%
               // margin, rounded down to 2 significant figures
#else
  {32, 760},    // debug, rebaselined 2026-09-25 after adding a size barrier to
                // defeat constant-folding: min observed 844.4, -10% margin
  {128, 900},   // debug, rebaselined 2026-09-25: min observed 1018.4, -10%
                // margin
  {512, 960},   // debug, rebaselined 2026-09-25: min observed 1067.8, -10%
                // margin
  {2048, 980}   // debug, rebaselined 2026-09-25: min observed 1088.8, -10%
                // margin
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_COPY_CHANNEL_FROM[] = {
#ifdef NDEBUG
  {32, 2700},   // rebaselined 2026-09-28: min observed 3003.4 under CI
                // contention, -10% margin, rounded down to 2 significant
                // figures
  {128, 6570},  // rebaselined 2026-09-22: min observed 8222.2 under
                // contention, -20% margin
  {512, 12330}, // rebaselined 2026-09-17: min observed 13700.6, -10% margin
  {2048, 17000} // rebaselined 2026-10-31: min observed 19580.4 on CI, -10%
                // margin, rounded down to 2 significant figures
#else
  {32, 1390}, // debug, rebaselined 2026-09-17: min observed 1544.6, -10% margin
  {128, 5400},  // debug, rebaselined 2026-10-31: min observed 6018.5 on CI,
                // -10% margin, rounded down to 2 significant figures
  {512, 11000}, // debug, rebaselined 2026-10-31: min observed 13223.1 on CI,
                // -10% margin, rounded down to 2 significant figures
  {2048,
   13260}    // debug, rebaselined 2026-09-04: min observed 16585.3, -20% margin
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM[] = {
#ifdef NDEBUG
  {32, 3200},  // rebaselined 2026-10-16: min observed 3563.8 on CI, -10%
               // margin, rounded down to 2 significant figures
  {128, 5100}, // rebaselined 2026-09-01: min observed 6382.6 under
               // contention, -20% margin
  {512, 6300}, // rebaselined 2026-09-01: min observed 7870.8 under
               // contention, -20% margin
  {2048, 8280} // rebaselined 2026-09-04: min observed 10362.2, -20% margin
#else
  {32, 670}, // debug, rebaselined 2026-09-01: min observed 833.8
             // under contention, -20% margin
  {128, 920}, // debug, rebaselined 2026-09-04: min observed 1155.3, -20% margin
  {512, 1020}, // debug, rebaselined 2026-09-01: min observed 1270.6
               // under contention, -20% margin
  {2048, 1080} // debug, rebaselined 2026-09-01: min observed 1352.8
               // under contention, -20% margin
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM_COEFF[]
  = {
#ifdef NDEBUG
    {32, 2570},  // rebaselined 2026-09-21: min observed 3222.4 under
                 // contention, -20% margin
    {128, 3970}, // rebaselined 2026-09-21: min observed 4968.4 under
                 // contention, -20% margin
    {512, 7100}, // widened to -20% margin: CI runner variance exceeds 10%
                 // (observed as low as 7762.8 on 2026-08-26/28, a >20%
                 // spread against other runs of 9305.8)
    {2048, 7200} // rebaselined 2026-09-01: min observed 9009.1 under
                 // contention, -20% margin
#else
    {32, 730}, // debug, rebaselined 2026-09-25 after adding a size barrier to
               // defeat constant-folding: min observed 814.0, -10% margin
    {128,
     860}, // debug, rebaselined 2026-09-25: min observed 960.1, -10% margin
    {512,
     910}, // debug, rebaselined 2026-09-25: min observed 1016.1, -10% margin
    {2048,
     940}    // debug, rebaselined 2026-09-25: min observed 1050.8, -10% margin
#endif
};

// DeinterleaveFrom/InterleaveTo have no interleaved equivalent to compare
// against - this is the raw cost of the conversion boundary itself.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_DEINTERLEAVE_FROM[] = {
#ifdef NDEBUG
  {32, 1920},  // rebaselined 2026-09-04: min observed 2403.6, -20% margin
  {128, 2400}, // widened to -20% margin: CI runner variance exceeds 10%
               // (observed as low as 2767.2 on 2026-08-26/28)
  {512, 2240}, // rebaselined 2026-09-04: min observed 2812.2, -20% margin
  {2048, 2200} // rebaselined 2026-09-04: min observed 2753.0, -20% margin
#else
  {32, 740}, // debug, rebaselined 2026-10-31: min observed 836.8 on CI,
             // -10% margin, rounded down to 2 significant figures
  {128, 1020},   // debug, rebaselined 2026-10-31: min observed 1149.4 on CI,
                 // -10% margin, rounded down to 2 significant figures
  {512, 1200},   // debug, lowered: min observed 1339.4, -10% margin
  {2048, 1180}   // debug, rebaselined 2026-10-31: min observed 1319.4 on CI,
                 // -10% margin, rounded down to 2 significant figures
#endif
};

// AddDeinterleavedFrom has no interleaved equivalent to compare against -
// this is the raw cost of the conversion boundary itself, same as
// BASELINE_DEINTERLEAVE_FROM above.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_DEINTERLEAVE_FROM[]
  = {
#ifdef NDEBUG
    {32, 1800},  // rebaselined 2026-09-04: min observed 2273.4, -20% margin
    {128, 3000}, // widened to -20% margin: CI runner variance exceeds 10%
                 // (observed as low as 3624.6 on 2026-08-26/28)
    {512, 3400}, // rebaselined 2026-10-31: min observed 3973.4 on CI, -10%
                 // margin, rounded down to 2 significant figures
    {2048, 2800} // rebaselined 2026-11-19: min observed 3175.6 on CI, -10%
                 // margin, rounded down to 2 significant figures
#else
    {32, 740},   // debug, rebaselined 2026-10-31: min observed 835.6 on CI,
                 // -10% margin, rounded down to 2 significant figures
    {128, 1040}, // debug, rebaselined 2026-10-31: min observed 1164.2 on CI,
                 // -10% margin, rounded down to 2 significant figures
    {512, 1140}, // debug, rebaselined 2026-10-31: min observed 1280.4 on CI,
                 // -10% margin, rounded down to 2 significant figures
    {2048, 1240} // debug, rebaselined 2026-10-31: min observed 1390.8 on CI,
                 // -10% margin, rounded down to 2 significant figures
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_INTERLEAVE_TO[] = {
#ifdef NDEBUG
  {32, 2120},  // rebaselined 2026-09-17: min observed 2367.8, -10% margin
  {128, 2400}, // widened to -20% margin: CI runner variance exceeds 10%
               // (observed as low as 2836.6 on 2026-08-26/28)
  {512, 2140}, // rebaselined 2026-09-04: min observed 2687.6, -20% margin
  {2048, 2180} // rebaselined 2026-09-04: min observed 2749.0, -20% margin
#else
  {32, 820},     // debug, rebaselined 2026-10-31: min observed 926.8 on CI,
                 // -10% margin, rounded down to 2 significant figures
  {128, 1120},   // debug, lowered: min observed 1251.8, -10% margin
  {512, 1200},   // debug, rebaselined 2026-10-31: min observed 1353.4 on CI,
                 // -10% margin, rounded down to 2 significant figures
  {2048, 1240}   // debug, rebaselined 2026-10-31: min observed 1398.0 on CI,
                 // -10% margin, rounded down to 2 significant figures
#endif
};

// Helper function to fill a planar buffer with sine wave signal
// Each channel gets a different frequency to make data more realistic
static void fill_with_sine_wave(GOSoundBufferPlanarMutable &buffer) {
  constexpr double PI = 3.14159265358979323846;
  constexpr double baseFrequency = 440.0; // A4 note
  constexpr double frameRate = 48000.0;

  const unsigned nChannels = buffer.GetNChannels();
  const unsigned nFrames = buffer.GetNFrames();

  for (unsigned channelI = 0; channelI < nChannels; ++channelI) {
    // Different frequency for each channel
    double frequency = baseFrequency * (channelI + 1);
    GOSoundBuffer::Item *pData = buffer.GetChannelBuffer(channelI).GetData();

    for (unsigned frameI = 0; frameI < nFrames; ++frameI) {
      double phase = 2.0 * PI * frequency * frameI / frameRate;

      *pData++ = static_cast<float>(std::sin(phase));
    }
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfFillWithSilence() {
  std::cout << "\nPerformance test: FillWithSilence (planar)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_FILL_WITH_SILENCE) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(buffer);

    // The view gets a size the optimizer cannot prove constant: see
    // getOpaqueSize(). Without it, the compiler fully unrolls
    // FillWithSilence() into straight-line code that runtime-sized buffers
    // never take.
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable view(buffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("FillWithSilence", baseline, NUM_CHANNELS, [&view]() {
      view.FillWithSilence();
    });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfCopyFrom() {
  std::cout << "\nPerformance test: CopyFrom (planar)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_COPY_FROM) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    dstBuffer.FillWithSilence();

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "CopyFrom", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.CopyFrom(srcView);
      });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfAddFrom() {
  std::cout << "\nPerformance test: AddFrom (planar)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_ADD_FROM) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddFrom", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.AddFrom(srcView);
      });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfAddFromWithCoefficient() {
  std::cout << "\nPerformance test: AddFrom (planar, with coefficient)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_FROM_COEFF) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    constexpr float coeff = 0.5f;

    // Opaque view with a size the optimizer can no longer prove constant -
    // without this, the compiler fully unrolls AddFrom() into straight-line
    // scalar code instead of the packed vector loop real (runtime-sized)
    // buffers get, making this test measure a code path production traffic
    // never actually takes.
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddFrom+coeff", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.AddFrom(srcView, coeff);
      });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfCopyChannelFrom() {
  std::cout << "\nPerformance test: CopyChannelFrom (planar)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_COPY_CHANNEL_FROM) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    dstBuffer.FillWithSilence();

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("CopyChannelFrom", baseline, 1, [&dstView, &srcView]() {
      dstView.CopyChannelFrom(srcView, 0, 1);
    });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfAddChannelFrom() {
  std::cout << "\nPerformance test: AddChannelFrom (planar)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_CHANNEL_FROM) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("AddChannelFrom", baseline, 1, [&dstView, &srcView]() {
      dstView.AddChannelFrom(srcView, 0, 1);
    });
  }
}

void GOTestPerfSoundBufferPlanarMutable::
  TestPerfAddChannelFromWithCoefficient() {
  std::cout
    << "\nPerformance test: AddChannelFrom (planar, with coefficient)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_CHANNEL_FROM_COEFF) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    constexpr float coeff = 0.5f;

    // See TestPerfAddFromWithCoefficient() above for why this view exists.
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddChannelFrom+coeff", baseline, 1, [&dstView, &srcView]() {
        dstView.AddChannelFrom(srcView, 0, 1, coeff);
      });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfDeinterleaveFrom() {
  std::cout << "\nPerformance test: DeinterleaveFrom\n";
  std::cout << "  No interleaved equivalent - this is the raw cost of the "
               "conversion boundary\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_DEINTERLEAVE_FROM) {
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    srcBuffer.FillWithSilence();
    dstBuffer.FillWithSilence();

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "DeinterleaveFrom", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.DeinterleaveFrom(srcView);
      });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfAddDeinterleaveFrom() {
  std::cout << "\nPerformance test: AddDeinterleavedFrom\n";
  std::cout << "  No interleaved equivalent - this is the raw cost of the "
               "conversion boundary\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_DEINTERLEAVE_FROM) {
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    srcBuffer.FillWithSilence();
    fill_with_sine_wave(dstBuffer);

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferPlanarMutable dstView(
      dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddDeinterleavedFrom", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.AddDeinterleavedFrom(srcView);
      });
  }
}

void GOTestPerfSoundBufferPlanarMutable::TestPerfInterleaveTo() {
  std::cout << "\nPerformance test: InterleaveTo\n";
  std::cout << "  No interleaved equivalent - this is the raw cost of the "
               "conversion boundary\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_INTERLEAVE_TO) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    dstBuffer.FillWithSilence();

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferPlanarMutable srcView(
      srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "InterleaveTo", baseline, NUM_CHANNELS, [&srcView, &dstView]() {
        srcView.InterleaveTo(dstView);
      });
  }
}

bool GOTestPerfSoundBufferPlanarMutable::setUp() {
  m_failedTests.clear();

  std::cout << "\n========== Performance Tests for GOSoundBufferPlanarMutable "
               "==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else
  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  std::cout << "Buffer configuration: " << NUM_CHANNELS
            << " channels (stereo)\n";
  return true;
}

bool GOTestPerfSoundBufferPlanarMutable::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}

void GOTestPerfSoundBufferPlanarMutable::run() {
  GO_RUN_TEST(TestPerfFillWithSilence())
  GO_RUN_TEST(TestPerfCopyFrom())
  GO_RUN_TEST(TestPerfAddFrom())
  GO_RUN_TEST(TestPerfAddFromWithCoefficient())
  GO_RUN_TEST(TestPerfCopyChannelFrom())
  GO_RUN_TEST(TestPerfAddChannelFrom())
  GO_RUN_TEST(TestPerfAddChannelFromWithCoefficient())
  GO_RUN_TEST(TestPerfDeinterleaveFrom())
  GO_RUN_TEST(TestPerfAddDeinterleaveFrom())
  GO_RUN_TEST(TestPerfInterleaveTo())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}
