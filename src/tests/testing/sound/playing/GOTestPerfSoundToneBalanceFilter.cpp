/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundToneBalanceFilter.h"

#include <cstdint>
#include <iostream>
#include <vector>

#include "sound/buffer/GOSoundBufferMutable.h"
#include "sound/playing/GOSoundToneBalanceFilter.h"

#include "GOTestScope.h"

const std::string GOTestPerfSoundToneBalanceFilter::TEST_NAME
  = "GOTestPerfSoundToneBalanceFilter";

static constexpr unsigned TEST_SAMPLE_RATE = 96000;
static constexpr unsigned N_CHANNELS = 2;
static constexpr int8_t TONE_BALANCE_VALUE = -50;

// Baselines were measured on 2026-12-16..18 per case in six consecutive runs
// on local (Intel i7-8700K), x86 park runs, verification runs, and GitHub
// Actions CI runs (49886164018, 49996288810, 50031963065, 50035556167,
// 50040220397, 50078166509, 50237825379, 50241265986, 50253651092,
// 50297175084, 50312636143), for Release and Debug separately. Each baseline
// is 90% (-10% margin) of the worst valid observation in its series, rounded
// down to two significant figures (buffers-refactoring.md, 6.0).
// Format: {buffer_size, min_MItems_per_second}.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_PROCESS_BUFFER[] = {
#ifdef NDEBUG
  {32, 140},   // 140 MItems/s (lowered: min observed 164.8, -10%)
  {128, 140},  // 140 MItems/s (lowered: min observed 164.4, -10%)
  {512, 140},  // 140 MItems/s (lowered: min observed 164.6, -10%)
  {2048, 140}, // 140 MItems/s (lowered: min observed 164.4, -10%)
#else
  {32, 140},   // 140 MItems/s (debug, lowered: min observed 165.6, -10%)
  {128, 140},  // 140 MItems/s (debug, lowered: min observed 165.8, -10%)
  {512, 140},  // 140 MItems/s (debug, lowered: min observed 165.7, -10%)
  {2048, 140}, // 140 MItems/s (debug, lowered: min observed 166.1, -10%)
#endif
};

void GOTestPerfSoundToneBalanceFilter::TestPerfProcessBuffer() {
  std::cout << "\nPerformance test: GOSoundToneBalanceFilter::ProcessBuffer\n";

  GOSoundToneBalanceFilter filter;

  filter.SetSamplerate(TEST_SAMPLE_RATE);
  filter.Init(TONE_BALANCE_VALUE);

  for (const GOTestPerfSoundBufferBaseline &baseline :
       BASELINE_PROCESS_BUFFER) {
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    std::vector<float> data(nFrames * N_CHANNELS, 1.0f);
    GOSoundBufferMutable buffer(data.data(), N_CHANNELS, nFrames);
    GOSoundToneBalanceFilter::State state;

    state.EnsureCoeffs(filter.GetCoeffs());
    RunAndEvaluateTest(
      "ProcessBuffer", baseline, N_CHANNELS, [&state, &buffer]() {
        state.ProcessBuffer(buffer);
      });
  }
}

bool GOTestPerfSoundToneBalanceFilter::setUp() {
  m_failedTests.clear();

  std::cout << "\n========== Performance Tests for GOSoundToneBalanceFilter "
               "==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else
  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  return true;
}

void GOTestPerfSoundToneBalanceFilter::run() {
  GO_RUN_TEST(TestPerfProcessBuffer())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}

bool GOTestPerfSoundToneBalanceFilter::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}
