/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundShelfFilterProcessor.h"

#include <iostream>

#include "sound/GOSoundDefs.h"
#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/effects/GOSoundShelfFilterProcessor.h"
#include "sound/processing/GOSoundProcessor.h"
#include "sound/processing/GOSoundProcessorState.h"

#include "GOTestScope.h"

const std::string GOTestPerfSoundShelfFilterProcessor::TEST_NAME
  = "GOTestPerfSoundShelfFilterProcessor";

static constexpr unsigned TEST_SAMPLE_RATE = 96000;

// Baseline values are set at roughly 20% of the minimum observed on a local
// Debug run (2026-09-01: 5874/24358/97438/377934 MItems/s in isolation),
// a wider margin than the buffer perf tests' usual -10% because this
// bypass-path case is dominated by fixed per-call overhead rather than real
// per-frame work, so it is unusually sensitive to other tests/processes
// contending for the machine when the full suite runs (observed ~0.45-0.5x
// of the isolated numbers under that contention). The Release thresholds
// below reuse the same Debug-derived floor rather than guessing a higher one.
// Recalibrated 2026-10-31 against the CI runs of both repos from
// 2026-10-17..31, separately per build type: no value came close to its floor
// in either build type, so the 20% floor is kept instead of being raised. The
// lowest observed values are 3807.0/20353.0/60631.2/241996.6 MItems/s for
// the bypass path (Debug) and 88.2/84.0/82.8/82.6 for the actively filtering
// paths (Release, from size=32 to size=2048) - at least 1.7x the threshold
// everywhere.
// The 2026-12-12 conversion from Mframes/s multiplied every value and every
// observed figure above by the number of channels (2): an exact conversion,
// not a recalibration.
// Format: {buffer_size, min_MItems_per_second} - see
// GOTestPerfSoundBufferBase::RunAndEvaluateTest(), which reports and
// compares against this table in MItems/s.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_BOTH_NOOP[] = {
#ifdef NDEBUG
  {32, 1160},   // 1160 MItems/s (20% of isolated min observed 5874.6)
  {128, 4800},  // 4800 MItems/s (20% of isolated min observed 24359.2)
  {512, 19400}, // 19400 MItems/s (20% of isolated min observed 97438.4)
  {2048, 75400} // 75400 MItems/s (20% of isolated min observed 377933.4)
#else
  {32, 1160},   // 1160 MItems/s (debug, 20% of isolated min observed 5874.6)
  {128, 4800},  // 4800 MItems/s (debug, 20% of isolated min observed 24359.2)
  {512, 19400}, // 19400 MItems/s (debug, 20% of isolated min observed
                // 97438.4)
  {2048, 75400} // 75400 MItems/s (debug, 20% of isolated min observed
                // 377933.4)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_ONLY_LOW_CONFIGURED[]
  = {
#ifdef NDEBUG
    {32, 50},  // 50 MItems/s (~50% of isolated min observed 106.4)
    {128, 40}, // 40 MItems/s (~44% of isolated min observed 91.0)
    {512, 40}, // 40 MItems/s (~46% of isolated min observed 86.2)
    {2048, 40} // 40 MItems/s (~45% of isolated min observed 88.2)
#else
    {32, 50},   // 50 MItems/s (debug, ~50% of isolated min observed 106.4)
    {128, 40},  // 40 MItems/s (debug, ~44% of isolated min observed 91.0)
    {512, 40},  // 40 MItems/s (debug, ~46% of isolated min observed 86.2)
    {2048, 40}  // 40 MItems/s (debug, ~45% of isolated min observed 88.2)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_BOTH_CONFIGURED[] = {
#ifdef NDEBUG
  {32, 48},  // 48 MItems/s (~49% of isolated min observed 98.6)
  {128, 48}, // 48 MItems/s (~49% of isolated min observed 98.4)
  {512, 40}, // 40 MItems/s (~48% of isolated min observed 83.4)
  {2048, 40} // 40 MItems/s (~44% of isolated min observed 90.6)
#else
  {32, 48},     // 48 MItems/s (debug, ~49% of isolated min observed 98.6)
  {128, 48},    // 48 MItems/s (debug, ~49% of isolated min observed 98.4)
  {512, 40},    // 40 MItems/s (debug, ~48% of isolated min observed 83.4)
  {2048, 40}    // 40 MItems/s (debug, ~44% of isolated min observed 90.6)
#endif
};

static void fill_with_alternating_signal(GOSoundBufferPlanarMutable &buffer) {
  for (unsigned itemI = 0; itemI < buffer.GetNItems(); itemI++)
    buffer.GetData()[itemI] = (itemI % 2 == 0) ? 0.5f : -0.5f;
}

void GOTestPerfSoundShelfFilterProcessor::TestPerfProcessBothBandsNoop() {
  std::cout << "\nPerformance test: Process (both bands noop)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_BOTH_NOOP) {
    GOSoundShelfFilterProcessor processor;

    processor.EnsureSetup(
      MAX_OUTPUT_CHANNELS, baseline.m_BufferSize, TEST_SAMPLE_RATE);

    GOSoundProcessor &untypedProcessor = processor;
    std::unique_ptr<GOSoundProcessorState> oState
      = untypedProcessor.CreateState();
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buffer, MAX_OUTPUT_CHANNELS, baseline.m_BufferSize)

    fill_with_alternating_signal(buffer);

    RunAndEvaluateTest(
      "ProcessBothNoop",
      baseline,
      MAX_OUTPUT_CHANNELS,
      [&untypedProcessor, &oState, &buffer]() {
        untypedProcessor.Process(*oState, buffer);
      });
  }
}

void GOTestPerfSoundShelfFilterProcessor::
  TestPerfProcessOnlyLowBandConfigured() {
  std::cout << "\nPerformance test: Process (only low band configured)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_ONLY_LOW_CONFIGURED) {
    GOSoundShelfFilterProcessor processor;

    processor.SetLowShelf(200, 6);
    processor.EnsureSetup(
      MAX_OUTPUT_CHANNELS, baseline.m_BufferSize, TEST_SAMPLE_RATE);

    GOSoundProcessor &untypedProcessor = processor;
    std::unique_ptr<GOSoundProcessorState> oState
      = untypedProcessor.CreateState();
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buffer, MAX_OUTPUT_CHANNELS, baseline.m_BufferSize)

    fill_with_alternating_signal(buffer);

    RunAndEvaluateTest(
      "ProcessOnlyLow",
      baseline,
      MAX_OUTPUT_CHANNELS,
      [&untypedProcessor, &oState, &buffer]() {
        untypedProcessor.Process(*oState, buffer);
      });
  }
}

void GOTestPerfSoundShelfFilterProcessor::TestPerfProcessBothBandsConfigured() {
  std::cout << "\nPerformance test: Process (both bands configured)\n";

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_BOTH_CONFIGURED) {
    GOSoundShelfFilterProcessor processor;

    processor.SetLowShelf(200, 6);
    processor.SetHighShelf(5000, -6);
    processor.EnsureSetup(
      MAX_OUTPUT_CHANNELS, baseline.m_BufferSize, TEST_SAMPLE_RATE);

    GOSoundProcessor &untypedProcessor = processor;
    std::unique_ptr<GOSoundProcessorState> oState
      = untypedProcessor.CreateState();
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buffer, MAX_OUTPUT_CHANNELS, baseline.m_BufferSize)

    fill_with_alternating_signal(buffer);

    RunAndEvaluateTest(
      "ProcessBothConfigured",
      baseline,
      MAX_OUTPUT_CHANNELS,
      [&untypedProcessor, &oState, &buffer]() {
        untypedProcessor.Process(*oState, buffer);
      });
  }
}

bool GOTestPerfSoundShelfFilterProcessor::setUp() {
  m_failedTests.clear();

  std::cout << "\n========== Performance Tests for "
               "GOSoundShelfFilterProcessor ==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else
  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  return true;
}

void GOTestPerfSoundShelfFilterProcessor::run() {
  GO_RUN_TEST(TestPerfProcessBothBandsNoop())
  GO_RUN_TEST(TestPerfProcessOnlyLowBandConfigured())
  GO_RUN_TEST(TestPerfProcessBothBandsConfigured())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}

bool GOTestPerfSoundShelfFilterProcessor::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}
