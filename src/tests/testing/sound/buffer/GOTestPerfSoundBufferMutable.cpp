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
#include "sound/buffer/GOSoundBufferMutableMono.h"

#include "GOTestScope.h"

const std::string GOTestPerfSoundBufferMutable::TEST_NAME
  = "GOTestPerfSoundBufferMutable";

// Number of channels (stereo)
static constexpr unsigned NUM_CHANNELS = 2;

// Baseline values for each function and buffer size
// Format: {buffer_size, min_MFrames_per_second}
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
  {32, 2370},  // 2370 Mframes/sec (lowered: min observed 2635.2, -10% margin)
  {128, 5400}, // 5400 Mframes/sec (lowered: min observed 5120.3, -10% margin)
  {512, 4840}, // 4840 Mframes/sec (lowered: min observed 5382.5, -10% margin)
  {2048, 8600} // 8600 Mframes/sec (lowered: min observed 9653.4, -10% margin)
#else
  {32, 1470}, // 1470 Mframes/sec (debug, rebaselined 2026-09-01: min
              // observed 1843.0 under contention, -20% margin)
  {128,
   4050}, // 4050 Mframes/sec (debug, lowered: min observed 4507.3, -10% margin)
  {512, 3780}, // 3780 Mframes/sec (debug, rebaselined 2026-09-21: min observed
               // 4725.7 under contention, -20% margin)
  {2048,
   8080} // 8080 Mframes/sec (debug, lowered: min observed 8979.2, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_COPY_FROM[] = {
#ifdef NDEBUG
  {32, 1740},  // 1740 Mframes/sec (lowered: min observed 1934.7, -10% margin)
  {128, 4480}, // 4480 Mframes/sec (lowered: min observed 4982.2, -10% margin)
  {512, 5670}, // 5670 Mframes/sec (lowered: min observed 6310.9, -10% margin)
  {2048, 8530} // 8530 Mframes/sec (lowered: min observed 9483.2, -10% margin)
#else
  {32,
   1550}, // 1550 Mframes/sec (debug, lowered: min observed 1727.1, -10% margin)
  {128, 3620}, // 3620 Mframes/sec (debug, rebaselined 2026-09-17: min observed
               // 4033.0, -10% margin)
  {512,
   5410}, // 5410 Mframes/sec (debug, lowered: min observed 6018.0, -10% margin)
  {2048,
   7400} // 7400 Mframes/sec (debug, lowered: min observed 8231.6, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_FROM[] = {
#ifdef NDEBUG
  {32, 2100},  // 2100 Mframes/sec (rebaselined 2026-10-16: min observed
               // 2407.1 on CI, -10% margin, rounded down to 2 significant
               // figures)
  {128, 4000}, // 4000 Mframes/sec (lowered: min observed 4485.6, -10% margin)
  {512, 4240}, // 4240 Mframes/sec (lowered: min observed 4720.2, -10% margin)
  {2048, 4010} // 4010 Mframes/sec (rebaselined 2026-09-04: min observed 5020.9,
               // -20% margin)
#else
  {32,
   480}, // 480 Mframes/sec (debug, lowered: min observed 533.6, -10% margin)
  {128,
   580}, // 580 Mframes/sec (debug, lowered: min observed 650.5, -10% margin)
  {512,
   620}, // 620 Mframes/sec (debug, rebaselined 2026-10-31: min observed 695.0
         // on CI, -10% margin, rounded down to 2 significant figures)
  {2048,
   620} // 620 Mframes/sec (debug, lowered: min observed 691.8, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_FROM_COEFF[] = {
#ifdef NDEBUG
  {32, 1600},  // 1600 Mframes/sec (rebaselined 2026-12-10: min observed 1785.2
               // on CI, -10% margin, rounded down to 2 significant figures)
  {128, 3900}, // 3900 Mframes/sec (rebaselined 2026-10-31: min observed 4412.4
               // on CI, -10% margin, rounded down to 2 significant figures)
  {512, 4220}, // 4220 Mframes/sec (lowered: min observed 4689.3, -10% margin)
  {2048, 4300} // 4300 Mframes/sec (lowered: min observed 4781.1, -10% margin)
#else
  {32, 430},  // 430 Mframes/sec (debug, rebaselined 2026-09-25 after adding a
              // size barrier to defeat constant-folding: min observed 487.1,
              // -10% margin)
  {128, 450}, // 450 Mframes/sec (debug, rebaselined 2026-09-25: min observed
              // 510.5, -10% margin)
  {512, 480}, // 480 Mframes/sec (debug, rebaselined 2026-09-25: min observed
              // 534.6, -10% margin)
  {2048, 470} // 470 Mframes/sec (debug, rebaselined 2026-09-25: min observed
              // 533.2, -10% margin)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_COPY_CHANNEL_FROM[] = {
#ifdef NDEBUG
  {32, 2000},  // 2000 Mframes/sec (rebaselined 2026-10-31: min observed 2324.3
               // on CI, -10% margin, rounded down to 2 significant figures)
  {128, 2060}, // 2060 Mframes/sec (lowered: min observed 2293.9, -10% margin)
  {512, 2400}, // 2400 Mframes/sec (rebaselined 2026-10-31: min observed 2755.6
               // on CI, -10% margin, rounded down to 2 significant figures)
  {2048, 2500} // 2500 Mframes/sec (rebaselined 2026-10-31: min observed 2813.7
               // on CI, -10% margin, rounded down to 2 significant figures)
#else
  {32,
   710}, // 710 Mframes/sec (debug, lowered: min observed 790.2, -10% margin)
  {128,
   1080}, // 1080 Mframes/sec (debug, lowered: min observed 1197.9, -10% margin)
  {512,
   1100}, // 1100 Mframes/sec (debug, rebaselined 2026-10-31: min observed
          // 1300.1 on CI, -10% margin, rounded down to 2 significant figures)
  {2048,
   1100} // 1100 Mframes/sec (debug, rebaselined 2026-10-31: min observed
         // 1256.8 on CI, -10% margin, rounded down to 2 significant figures)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM[] = {
#ifdef NDEBUG
  {32, 1550},  // 1550 Mframes/sec (lowered: min observed 1724.9, -10% margin)
  {128, 2100}, // 2100 Mframes/sec (rebaselined 2026-10-31: min observed 2442.7
               // on CI, -10% margin, rounded down to 2 significant figures)
  {512, 1700}, // 1700 Mframes/sec (rebaselined 2026-12-10: min observed 1902.9
               // on CI, -10% margin, rounded down to 2 significant figures)
  {2048, 1400} // 1400 Mframes/sec (rebaselined 2026-12-10: min observed 1601.5
               // on CI, -10% margin, rounded down to 2 significant figures)
#else
  {32, 810}, // 810 Mframes/sec (debug, rebaselined 2026-10-31: min observed
             // 910.0 on CI, -10% margin, rounded down to 2 significant figures)
  {128,
   1020}, // 1020 Mframes/sec (debug, lowered: min observed 1132.4, -10% margin)
  {512,
   1100}, // 1100 Mframes/sec (debug, rebaselined 2026-10-31: min observed
          // 1296.1 on CI, -10% margin, rounded down to 2 significant figures)
  {2048,
   1200} // 1200 Mframes/sec (debug, rebaselined 2026-10-31: min observed
         // 1366.9 on CI, -10% margin, rounded down to 2 significant figures)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM_COEFF[]
  = {
#ifdef NDEBUG
    {32, 1500},  // 1500 Mframes/sec (rebaselined 2026-12-10: min observed
                 // 1693.2 on CI, -10% margin, rounded down to 2 significant
                 // figures)
    {128, 1900}, // 1900 Mframes/sec (rebaselined 2026-09-28: min observed
                 // 2181.2 under CI contention, -10% margin, rounded down to 2
                 // significant figures)
    {512, 1900}, // 1900 Mframes/sec (rebaselined 2026-10-31: min observed
                 // 2215.6 on CI, -10% margin, rounded down to 2 significant
                 // figures)
    {2048, 1500} // 1500 Mframes/sec (rebaselined 2026-10-31: min observed
                 // 1730.0 on CI, -10% margin, rounded down to 2 significant
                 // figures)
#else
    {32, 850},   // 850 Mframes/sec (debug, rebaselined 2026-10-31: min
                 // observed 945.1 on CI, -10% margin, rounded down to 2
                 // significant figures)
    {128, 930},  // 930 Mframes/sec (debug, rebaselined 2026-10-31: min
                 // observed 1034.0 on CI, -10% margin, rounded down to 2
                 // significant figures)
    {512, 1200}, // 1200 Mframes/sec (debug, rebaselined 2026-09-28: min
                 // observed 1386.7 under CI contention, -10% margin, rounded
                 // down to 2 significant figures)
    {2048, 1200} // 1200 Mframes/sec (debug, rebaselined 2026-09-28: min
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
    {32, 1040},  // 1040 Mframes/sec (rebaselined 2026-09-04: min observed
                 // 1301.2, -20% margin)
    {128, 1700}, // 1700 Mframes/sec (rebaselined 2026-10-31: min observed
                 // 1989.9 on CI, -10% margin, rounded down to 2 significant
                 // figures)
    {512, 1640}, // 1640 Mframes/sec (rebaselined 2026-09-04: min observed
                 // 2050.4, -20% margin)
    {2048, 1690} // 1690 Mframes/sec (rebaselined 2026-09-04: min observed
                 // 2121.4, -20% margin)
#else
    {32,
     450}, // 450 Mframes/sec (debug, lowered: min observed 502.5, -10% margin)
    {128, 500}, // 500 Mframes/sec (debug, widened to -20% margin: CI runner
                // variance exceeds 10%, observed as low as 547.8 on
                // 2026-08-26/28)
    {512,
     530}, // 530 Mframes/sec (debug, rebaselined 2026-12-10: min observed
           // 598.8 on CI, -10% margin, rounded down to 2 significant figures)
    {2048,
     540} // 540 Mframes/sec (debug, rebaselined 2026-12-10: min observed
          // 607.2 on CI, -10% margin, rounded down to 2 significant figures)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ADD_CHANNEL_FROM_MONO[]
  = {
#ifdef NDEBUG
    {32, 1100},  // 1100 Mframes/sec (rebaselined 2026-09-04: min observed
                 // 1382.9, -20% margin)
    {128, 2050}, // 2050 Mframes/sec (widened to -20% margin: CI runs
                 // 33182952642/33186258064 observed 2763.5/2568.0)
    {512, 2110}, // 2110 Mframes/sec (widened to -20% margin: CI runs
                 // 33182952642/33186258064 observed 2937.9/2648.2)
    {2048, 2150} // 2150 Mframes/sec (widened to -20% margin: CI runs
                 // 33182952642/33186258064 observed 3028.5/2696.7)
#else
    {32, 640},   // 640 Mframes/sec (debug, rebaselined 2026-12-10: min
                 // observed 719.2 on CI, -10% margin, rounded down to 2
                 // significant figures)
    {128, 940},  // 940 Mframes/sec (debug, rebaselined 2026-09-01: min
                 // observed 1176.2 under contention, -20% margin)
    {512, 1080}, // 1080 Mframes/sec (debug, rebaselined 2026-09-04: min
                 // observed 1352.2, -20% margin)
    {2048, 1120} // 1120 Mframes/sec (debug, rebaselined 2026-09-04: min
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

    RunAndEvaluateTest(
      "FillWithSilence", baseline, [&buffer]() { buffer.FillWithSilence(); });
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

    RunAndEvaluateTest("CopyFrom", baseline, [&dstBuffer, &srcBuffer]() {
      dstBuffer.CopyFrom(srcBuffer);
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

    RunAndEvaluateTest("AddFrom", baseline, [&dstBuffer, &srcBuffer]() {
      dstBuffer.AddFrom(srcBuffer);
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
    unsigned nFrames = GOTestPerfOpaqueSize(baseline.m_BufferSize);

    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest("AddFrom+coeff", baseline, [&dstView, &srcView]() {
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

    RunAndEvaluateTest("CopyChannelFrom", baseline, [&dstBuffer, &srcBuffer]() {
      dstBuffer.CopyChannelFrom(srcBuffer, 0, 1);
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

    RunAndEvaluateTest("AddChannelFrom", baseline, [&dstBuffer, &srcBuffer]() {
      dstBuffer.AddChannelFrom(srcBuffer, 0, 1);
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
    unsigned nFrames = GOTestPerfOpaqueSize(baseline.m_BufferSize);

    GOSoundBufferMutable srcView(srcBuffer.GetData(), NUM_CHANNELS, nFrames);
    GOSoundBufferMutable dstView(dstBuffer.GetData(), NUM_CHANNELS, nFrames);

    RunAndEvaluateTest(
      "AddChannelFrom+coeff", baseline, [&dstView, &srcView]() {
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

    GOSoundBuffer::Item srcMonoMemory[baseline.m_BufferSize];
    GOSoundBufferMutableMono srcMono(srcMonoMemory, baseline.m_BufferSize);

    GOSoundBuffer::Item dstMonoMemory[baseline.m_BufferSize];
    GOSoundBufferMutableMono dstMono(dstMonoMemory, baseline.m_BufferSize);

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstMono);

    constexpr float coeff = 0.5f;

    RunAndEvaluateTest(
      "MonoCopyThenAdd+coeff", baseline, [&dstMono, &srcMono, &srcBuffer]() {
        srcMono.CopyChannelFrom(srcBuffer, 0);
        dstMono.AddFrom(srcMono, coeff);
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

    GOSoundBuffer::Item dstMonoMemory[baseline.m_BufferSize];
    GOSoundBufferMutableMono dstMono(dstMonoMemory, baseline.m_BufferSize);

    fill_with_sine_wave(srcBuffer);
    fill_with_sine_wave(dstMono);

    RunAndEvaluateTest(
      "AddChannelFromMono", baseline, [&dstMono, &srcBuffer]() {
        dstMono.AddChannelFrom(srcBuffer, 0);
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
