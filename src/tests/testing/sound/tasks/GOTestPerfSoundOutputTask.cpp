/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundOutputTask.h"

#include <iostream>

#include "sound/tasks/GOSoundOutputTask.h"

#include "GOSoundBufferTaskTestImpl.h"
#include "GOTestScope.h"

const std::string GOTestPerfSoundOutputTask::TEST_NAME
  = "GOTestPerfSoundOutputTask";

static constexpr unsigned N_CHANNELS = 2;

// Baselines were measured on 2026-12-16..18 per case in six consecutive runs
// on local (Intel i7-8700K), verification runs, full unpinned Debug and
// Release runs, and GitHub Actions CI runs (49886164018, 50035556167,
// 50078166509, 50237825379, 50241265986, 50253651092, 50312636143), for
// Release and Debug separately. Each baseline is 90% (-10% margin) of the
// worst valid observation in its series, rounded down to two significant
// figures (buffers-refactoring.md, 6.0).
// Format: {buffer_size, min_MItems_per_second}.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_RUN[] = {
#ifdef NDEBUG
  {32, 470},    // 470 MItems/s (lowered: min observed 525.0, -10%)
  {128, 1000},  // 1000 MItems/s (lowered: min observed 1207.7, -10%)
  {512, 1300},  // 1300 MItems/s (lowered: min observed 1462.1, -10%)
  {2048, 1300}, // 1300 MItems/s (lowered: min observed 1470.5, -10%)
#else
  {32, 170},   // 170 MItems/s (debug, lowered: min observed 198.3, -10%)
  {128, 270},  // 270 MItems/s (debug, lowered: min observed 309.7, -10%)
  {512, 310},  // 310 MItems/s (debug, lowered: min observed 354.9, -10%)
  {2048, 320}, // 320 MItems/s (debug, lowered: min observed 364.5, -10%)
#endif
};

void GOTestPerfSoundOutputTask::TestPerfRun() {
  std::cout << "\nPerformance test: GOSoundOutputTask::Run\n";

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_RUN) {
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferTaskTestImpl input(N_CHANNELS, nFrames);

    for (unsigned channelI = 0; channelI < N_CHANNELS; channelI++) {
      float *pData = input.GetChannelBuffer(channelI).GetData();

      for (unsigned frameI = 0; frameI < nFrames; frameI++)
        pData[frameI] = channelI == 0 ? 2.0f : -2.0f;
    }

    GOSoundOutputTask output(N_CHANNELS, {1.0f, 0.0f, 0.0f, 1.0f}, nFrames);

    output.SetOutputs({&input});

    RunAndEvaluateTest("Run", baseline, N_CHANNELS, [&output]() {
      output.NewRound();
      output.Run();
    });
  }
}

bool GOTestPerfSoundOutputTask::setUp() {
  m_failedTests.clear();

  std::cout
    << "\n========== Performance Tests for GOSoundOutputTask ==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else
  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  return true;
}

void GOTestPerfSoundOutputTask::run() {
  GO_RUN_TEST(TestPerfRun())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}

bool GOTestPerfSoundOutputTask::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}
