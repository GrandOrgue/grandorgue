/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2024-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundBufferMutable.h"

#include <cmath>
#include <iostream>

#include "sound/buffer/GOSoundBufferMutable.h"

#include "GOTestScope.h"

const std::string GOTestPerfSoundBufferMutable::TEST_NAME
  = "GOTestPerfSoundBufferMutable";

// Number of channels (stereo)
static constexpr unsigned NUM_CHANNELS = 2;

// Baseline values for each function and buffer size
// Format: {buffer_size, min_MItems_per_second}
// The 2026-12-12 conversion from Mframes/s multiplied each full-buffer
// operation's values and observed figures below by its two channels, and
// MonoCopyThenAdd+coeff's by two (it copies a channel and adds a mono block
// per frame). Single-channel operations already process one item per frame;
// their values were not changed.
// Baseline values updated based on actual performance measurements
// from Intel i7-8700K (bare-metal) and AMD EPYC 7763 (Azure VM).
// Baselines are set ~10% below the minimum observed value across all CI runs.
// A recalibration pass (2026-08-29..09-01, ~9 CI runs across both
// GrandOrgue/grandorgue and oleg68/GrandOrgue-official) found a couple of
// entries were still failing under contention from concurrently-running
// jobs on the shared runners; those were rebaselined to -20% of the lowest
// throughput actually observed. See per-entry comments below.
// A later recalibration pass (2026-10-17..31, the CI runs of both
// GrandOrgue/grandorgue and oleg68/GrandOrgue-official made after commit
// 341191074 changed the iteration count) recalculated every entry as -10% of
// the worst throughput observed in that window, rounded down to 2
// significant figures; entries above that value were left unchanged.
// A recalibration pass (2026-11-26..12-10) lowered the entries that fell
// below their baselines on the shared runners: -10% of the worst throughput
// observed in that window, rounded down to 2 significant figures.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_FILL_WITH_SILENCE[] = {
#ifdef NDEBUG
  {32, 4740},   // 4740 MItems/s (lowered: min observed 5270.4, -10% margin)
  {128, 10800}, // 10800 MItems/s (lowered: min observed 10240.6, -10% margin)
  {512, 9680},  // 9680 MItems/s (lowered: min observed 10765.0, -10% margin)
  {2048, 17200} // 17200 MItems/s (lowered: min observed 19306.8, -10% margin)
#else
  {32, 2940}, // 2940 MItems/s (debug, rebaselined 2026-09-01: min
              // observed 3686.0 under contention, -20% margin)
  {128,
   8100}, // 8100 MItems/s (debug, lowered: min observed 9014.6, -10% margin)
  {512, 7560}, // 7560 MItems/s (debug, rebaselined 2026-09-21: min observed
               // 9451.4 under contention, -20% margin)
  {2048,
   16160} // 16160 MItems/s (debug, lowered: min observed 17958.4, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_COPY_FROM[] = {
#ifdef NDEBUG
  {32, 3480},   // 3480 MItems/s (lowered: min observed 3869.4, -10% margin)
  {128, 8960},  // 8960 MItems/s (lowered: min observed 9964.4, -10% margin)
  {512, 11340}, // 11340 MItems/s (lowered: min observed 12621.8, -10% margin)
  {2048, 17060} // 17060 MItems/s (lowered: min observed 18966.4, -10% margin)
#else
  {32,
   3100}, // 3100 MItems/s (debug, lowered: min observed 3454.2, -10% margin)
  {128, 7240}, // 7240 MItems/s (debug, rebaselined 2026-09-17: min observed
               // 8066.0, -10% margin)
  {512,
   10820}, // 10820 MItems/s (debug, lowered: min observed 12036.0, -10% margin)
  {2048,
   14800} // 14800 MItems/s (debug, lowered: min observed 16463.2, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_FROM[] = {
#ifdef NDEBUG
  {32, 4200},  // 4200 MItems/s (rebaselined 2026-10-16: min observed
               // 4814.2 on CI, -10% margin, rounded down to 2 significant
               // figures)
  {128, 8000}, // 8000 MItems/s (lowered: min observed 8971.2, -10% margin)
  {512, 8480}, // 8480 MItems/s (lowered: min observed 9440.4, -10% margin)
  {2048, 8020} // 8020 MItems/s (rebaselined 2026-09-04: min observed 10041.8,
               // -20% margin)
#else
  {32, 960}, // 960 MItems/s (debug, lowered: min observed 1067.2, -10% margin)
  {128,
   1160}, // 1160 MItems/s (debug, lowered: min observed 1301.0, -10% margin)
  {512,
   1240}, // 1240 MItems/s (debug, rebaselined 2026-10-31: min observed 1390.0
          // on CI, -10% margin, rounded down to 2 significant figures)
  {2048,
   1240}     // 1240 MItems/s (debug, lowered: min observed 1383.6, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_FROM_COEFF[] = {
#ifdef NDEBUG
  {32, 3200},  // 3200 MItems/s (rebaselined 2026-12-10: min observed 3570.4
               // on CI, -10% margin, rounded down to 2 significant figures)
  {128, 7800}, // 7800 MItems/s (rebaselined 2026-10-31: min observed 8824.8
               // on CI, -10% margin, rounded down to 2 significant figures)
  {512, 8440}, // 8440 MItems/s (lowered: min observed 9378.6, -10% margin)
  {2048, 8600} // 8600 MItems/s (lowered: min observed 9562.2, -10% margin)
#else
  {32, 860}, // 860 MItems/s (debug, rebaselined 2026-09-25 after adding a
             // size barrier to defeat constant-folding: min observed 974.2,
             // -10% margin)
  {128, 900}, // 900 MItems/s (debug, rebaselined 2026-09-25: min observed
              // 1021.0, -10% margin)
  {512, 960}, // 960 MItems/s (debug, rebaselined 2026-09-25: min observed
              // 1069.2, -10% margin)
  {2048, 940} // 940 MItems/s (debug, rebaselined 2026-09-25: min observed
              // 1066.4, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_COPY_CHANNEL_FROM[] = {
#ifdef NDEBUG
  {32, 2000},  // 2000 MItems/s (rebaselined 2026-10-31: min observed 2324.3
               // on CI, -10% margin, rounded down to 2 significant figures)
  {128, 2060}, // 2060 MItems/s (lowered: min observed 2293.9, -10% margin)
  {512, 2400}, // 2400 MItems/s (rebaselined 2026-10-31: min observed 2755.6
               // on CI, -10% margin, rounded down to 2 significant figures)
  {2048, 2500} // 2500 MItems/s (rebaselined 2026-10-31: min observed 2813.7
               // on CI, -10% margin, rounded down to 2 significant figures)
#else
  {32, 710},  // 710 MItems/s (debug, lowered: min observed 790.2, -10% margin)
  {128,
   1080}, // 1080 MItems/s (debug, lowered: min observed 1197.9, -10% margin)
  {512,
   1100}, // 1100 MItems/s (debug, rebaselined 2026-10-31: min observed
          // 1300.1 on CI, -10% margin, rounded down to 2 significant figures)
  {2048,
   1100} // 1100 MItems/s (debug, rebaselined 2026-10-31: min observed
         // 1256.8 on CI, -10% margin, rounded down to 2 significant figures)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM[] = {
#ifdef NDEBUG
  {32, 1550},  // 1550 MItems/s (lowered: min observed 1724.9, -10% margin)
  {128, 2100}, // 2100 MItems/s (rebaselined 2026-10-31: min observed 2442.7
               // on CI, -10% margin, rounded down to 2 significant figures)
  {512, 1700}, // 1700 MItems/s (rebaselined 2026-12-10: min observed 1902.9
               // on CI, -10% margin, rounded down to 2 significant figures)
  {2048, 1400} // 1400 MItems/s (rebaselined 2026-12-10: min observed 1601.5
               // on CI, -10% margin, rounded down to 2 significant figures)
#else
  {32, 810}, // 810 MItems/s (debug, rebaselined 2026-10-31: min observed
             // 910.0 on CI, -10% margin, rounded down to 2 significant figures)
  {128,
   1020}, // 1020 MItems/s (debug, lowered: min observed 1132.4, -10% margin)
  {512,
   1100}, // 1100 MItems/s (debug, rebaselined 2026-10-31: min observed
          // 1296.1 on CI, -10% margin, rounded down to 2 significant figures)
  {2048,
   1200} // 1200 MItems/s (debug, rebaselined 2026-10-31: min observed
         // 1366.9 on CI, -10% margin, rounded down to 2 significant figures)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM_COEFF[]
  = {
#ifdef NDEBUG
    {32, 1500},  // 1500 MItems/s (rebaselined 2026-12-10: min observed
                 // 1693.2 on CI, -10% margin, rounded down to 2 significant
                 // figures)
    {128, 1900}, // 1900 MItems/s (rebaselined 2026-09-28: min observed
                 // 2181.2 under CI contention, -10% margin, rounded down to 2
                 // significant figures)
    {512, 1900}, // 1900 MItems/s (rebaselined 2026-10-31: min observed
                 // 2215.6 on CI, -10% margin, rounded down to 2 significant
                 // figures)
    {2048, 1500} // 1500 MItems/s (rebaselined 2026-10-31: min observed
                 // 1730.0 on CI, -10% margin, rounded down to 2 significant
                 // figures)
#else
    {32, 850},   // 850 MItems/s (debug, rebaselined 2026-10-31: min
                 // observed 945.1 on CI, -10% margin, rounded down to 2
                 // significant figures)
    {128, 930},  // 930 MItems/s (debug, rebaselined 2026-10-31: min
                 // observed 1034.0 on CI, -10% margin, rounded down to 2
                 // significant figures)
    {512, 1200}, // 1200 MItems/s (debug, rebaselined 2026-09-28: min
                 // observed 1386.7 under CI contention, -10% margin, rounded
                 // down to 2 significant figures)
    {2048, 1200} // 1200 MItems/s (debug, rebaselined 2026-09-28: min
                 // observed 1409.0 under CI contention, -10% margin, rounded
                 // down to 2 significant figures)
#endif
};

// Extract one channel from stereo source to mono, then vectorizable AddFrom —
// compare with AddChannelFrom+coeff (stereo dst) to evaluate benefit of
// using a mono destination buffer with channel extraction.
static constexpr GOTestPerfSoundBufferBaseline
  BASELINE_MONO_COPY_ADD_FROM_COEFF[]
  = {
#ifdef NDEBUG
    {32, 2080},  // 2080 MItems/s (rebaselined 2026-09-04: min observed
                 // 2602.4, -20% margin)
    {128, 3400}, // 3400 MItems/s (rebaselined 2026-10-31: min observed
                 // 3979.8 on CI, -10% margin, rounded down to 2 significant
                 // figures)
    {512, 3280}, // 3280 MItems/s (rebaselined 2026-09-04: min observed
                 // 4100.8, -20% margin)
    {2048, 3380} // 3380 MItems/s (rebaselined 2026-09-04: min observed
                 // 4242.8, -20% margin)
#else
    {32,
     900}, // 900 MItems/s (debug, lowered: min observed 1005.0, -10% margin)
    {128, 1000}, // 1000 MItems/s (debug, widened to -20% margin: CI runner
                 // variance exceeds 10%, observed as low as 1095.6 on
                 // 2026-08-26/28)
    {512,
     1060}, // 1060 MItems/s (debug, rebaselined 2026-12-10: min observed
            // 1197.6 on CI, -10% margin, rounded down to 2 significant figures)
    {2048,
     1080} // 1080 MItems/s (debug, rebaselined 2026-12-10: min observed
           // 1214.4 on CI, -10% margin, rounded down to 2 significant figures)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM_MONO[]
  = {
#ifdef NDEBUG
    {32, 1100},  // 1100 MItems/s (rebaselined 2026-09-04: min observed
                 // 1382.9, -20% margin)
    {128, 2050}, // 2050 MItems/s (widened to -20% margin: CI runs
                 // 33182952642/33186258064 observed 2763.5/2568.0)
    {512, 2110}, // 2110 MItems/s (widened to -20% margin: CI runs
                 // 33182952642/33186258064 observed 2937.9/2648.2)
    {2048, 2150} // 2150 MItems/s (widened to -20% margin: CI runs
                 // 33182952642/33186258064 observed 3028.5/2696.7)
#else
    {32, 640},   // 640 MItems/s (debug, rebaselined 2026-12-10: min
                 // observed 719.2 on CI, -10% margin, rounded down to 2
                 // significant figures)
    {128, 940},  // 940 MItems/s (debug, rebaselined 2026-09-01: min
                 // observed 1176.2 under contention, -20% margin)
    {512, 1080}, // 1080 MItems/s (debug, rebaselined 2026-09-04: min
                 // observed 1352.2, -20% margin)
    {2048, 1120} // 1120 MItems/s (debug, rebaselined 2026-09-04: min
                 // observed 1400.3, -20% margin)
#endif
};

// Helper function to fill buffer with sine wave signal
// Each channel gets a different frequency to make data more realistic
static void fill_with_sine_wave(GOSoundBufferMutable &buffer) {
  constexpr double PI = 3.14159265358979323846;
  constexpr double baseFrequency = 440.0; // A4 note
  constexpr double frameRate = 48000.0;

  const unsigned nChannels = buffer.GetNChannels();
  const unsigned nFrames = buffer.GetNFrames();
  GOSoundBuffer::Item *pData = buffer.GetData();

  for (unsigned frameI = 0; frameI < nFrames; ++frameI) {
    for (unsigned channelI = 0; channelI < nChannels; ++channelI) {
      // Different frequency for each channel
      double frequency = baseFrequency * (channelI + 1);
      double phase = 2.0 * PI * frequency * frameI / frameRate;

      *pData++ = static_cast<float>(std::sin(phase));
    }
  }
}

void GOTestPerfSoundBufferMutable::TestPerfFillWithSilence() {
  std::cout << "\nPerformance test: FillWithSilence\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_FILL_WITH_SILENCE) {
    // Use macro to declare local buffer on stack
    GO_DECLARE_LOCAL_SOUND_BUFFER(buffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(buffer);

    // The view gets a size the optimizer cannot prove constant: see
    // getOpaqueSize(). Without it, the compiler fully unrolls
    // FillWithSilence() into straight-line code that runtime-sized buffers
    // never take.
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable view(buffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("FillWithSilence", baseline, NUM_CHANNELS, [&view]() {
      view.FillWithSilence();
    });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfCopyFrom() {
  std::cout << "\nPerformance test: CopyFrom\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_COPY_FROM) {
    // Declare source and destination buffers using macro
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    dstBuffer.FillWithSilence();

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "CopyFrom", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.CopyFrom(srcView);
      });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfAddFrom() {
  std::cout << "\nPerformance test: AddFrom\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_ADD_FROM) {
    // Declare source and destination buffers using macro
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddFrom", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.AddFrom(srcView);
      });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfAddFromWithCoefficient() {
  std::cout << "\nPerformance test: AddFrom (with coefficient)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_FROM_COEFF) {
    // Declare source and destination buffers using macro
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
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
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddFrom+coeff", baseline, NUM_CHANNELS, [&dstView, &srcView]() {
        dstView.AddFrom(srcView, coeff);
      });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfCopyChannelFrom() {
  std::cout << "\nPerformance test: CopyChannelFrom\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_COPY_CHANNEL_FROM) {
    // Declare source and destination buffers using macro
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    dstBuffer.FillWithSilence();

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("CopyChannelFrom", baseline, 1, [&dstView, &srcView]() {
      dstView.CopyChannelFrom(srcView, 0, 1);
    });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfAddChannelFrom() {
  std::cout << "\nPerformance test: AddChannelFrom\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_CHANNEL_FROM) {
    // Declare source and destination buffers using macro
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("AddChannelFrom", baseline, 1, [&dstView, &srcView]() {
      dstView.AddChannelFrom(srcView, 0, 1);
    });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfAddChannelFromWithCoefficient() {
  std::cout << "\nPerformance test: AddChannelFrom (with coefficient)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_CHANNEL_FROM_COEFF) {
    // Declare source and destination buffers using macro
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      dstBuffer, NUM_CHANNELS, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstBuffer);

    constexpr float coeff = 0.5f;

    // See TestPerfAddFromWithCoefficient() above for why this view exists.
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddChannelFrom+coeff", baseline, 1, [&dstView, &srcView]() {
        dstView.AddChannelFrom(srcView, 0, 1, coeff);
      });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfAddChannelFromMonoRecipient() {
  std::cout << "\nPerformance test: extract channel to mono + AddFrom+coeff\n";
  std::cout << "  Compare with AddChannelFrom+coeff (stereo dst) above\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_MONO_COPY_ADD_FROM_COEFF) {
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(srcMono, 1, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(dstMono, 1, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstMono);

    constexpr float coeff = 0.5f;

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable srcMonoView(srcMono.GetData(), 1, nFrames);
    GOSoundBufferMutable dstMonoView(dstMono.GetData(), 1, nFrames);

    RunAndEvaluateTest(
      "MonoCopyThenAdd+coeff",
      baseline,
      2,
      [&dstMonoView, &srcMonoView, &srcView]() {
        srcMonoView.CopyChannelFrom(srcView, 0, 0);
        dstMonoView.AddFrom(srcMonoView, coeff);
      });
  }
}

void GOTestPerfSoundBufferMutable::TestPerfAddChannelFromMono() {
  std::cout << "\nPerformance test: AddChannelFrom (mono destination)\n";
  std::cout << "  Compare with MonoCopyThenAdd+coeff (two-step) above\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ADD_CHANNEL_FROM_MONO) {
    GO_DECLARE_LOCAL_SOUND_BUFFER(
      srcBuffer, NUM_CHANNELS, baseline.m_BufferSize)
    GO_DECLARE_LOCAL_SOUND_BUFFER(dstMono, 1, baseline.m_BufferSize)

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstMono);

    // Opaque size: see getOpaqueSize().
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstMonoView(dstMono.GetData(), 1, nFrames);

    RunAndEvaluateTest(
      "AddChannelFromMono", baseline, 1, [&dstMonoView, &srcView]() {
        dstMonoView.AddChannelFrom(srcView, 0, 0);
      });
  }
}

bool GOTestPerfSoundBufferMutable::setUp() {
  m_failedTests.clear();

  std::cout << "\n========== Performance Tests for GOSoundBufferMutable "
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

bool GOTestPerfSoundBufferMutable::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}

void GOTestPerfSoundBufferMutable::run() {
  GO_RUN_TEST(TestPerfFillWithSilence())
  GO_RUN_TEST(TestPerfCopyFrom())
  GO_RUN_TEST(TestPerfAddFrom())
  GO_RUN_TEST(TestPerfAddFromWithCoefficient())
  GO_RUN_TEST(TestPerfCopyChannelFrom())
  GO_RUN_TEST(TestPerfAddChannelFrom())
  GO_RUN_TEST(TestPerfAddChannelFromWithCoefficient())
  GO_RUN_TEST(TestPerfAddChannelFromMonoRecipient())
  GO_RUN_TEST(TestPerfAddChannelFromMono())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}
