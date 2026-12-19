/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundWindchestGroupTask.h"

#include <iostream>
#include <vector>

#include "sound/GOSoundDefs.h"
#include "sound/dsp-kernels/GOSoundResample.h"
#include "sound/playing/GOSoundAudioSection.h"
#include "sound/playing/GOSoundSampler.h"
#include "sound/tasks/GOSoundWindchestGroupTask.h"
#include "sound/tasks/GOSoundWindchestTask.h"

#include "GOMemoryPool.h"

#include "../providers/GOSoundSineProviderTestImpl.h"
#include "GOSoundWindchestGroupTestFixture.h"
#include "GOTestScope.h"

const std::string GOTestPerfSoundWindchestGroupTask::TEST_NAME
  = "GOTestPerfSoundWindchestGroupTask";

static constexpr unsigned TEST_SAMPLE_RATE = 96000;
static constexpr unsigned N_OUT_CHANNELS = MAX_OUTPUT_CHANNELS;
static constexpr unsigned N_SAMPLERS = 30;
static constexpr unsigned N_VELOCITY = 80;
static constexpr unsigned N_ITEMS_PER_FRAME = N_SAMPLERS * N_OUT_CHANNELS;

// Baselines were measured on 2026-12-16..19 per case in six consecutive runs
// on local (Intel i7-8700K), x86 park runs, verification runs, and GitHub
// Actions CI runs (49886164018, 49996288810, 50031963065, 50035556167,
// 50040220397, 50078166509, 50237825379, 50241265986, 50253651092,
// 50297175084, 50312636143, 50460633341, 50483971691), for Release and Debug
// separately. Each baseline
// is 90% (-10% margin) of the worst valid observation in its series, rounded
// down to two significant figures (buffers-refactoring.md, section 6.0).
// Format: {buffer_size, min_MItems_per_second}.
static constexpr GOTestPerfSoundBufferBaseline BASELINE_RUN[] = {
#ifdef NDEBUG
  {32, 580},    // 580 MItems/s (lowered: min observed 646.6, -10%)
  {128, 950},   // 950 MItems/s (lowered: min observed 1063.3, -10%)
  {512, 1000},  // 1000 MItems/s (lowered: min observed 1150.0, -10%)
  {2048, 1000}, // 1000 MItems/s (lowered: min observed 1168.3, -10%)
#else
  {32, 220},   // 220 MItems/s (debug, lowered: min observed 250.4, -10%)
  {128, 260},  // 260 MItems/s (debug, lowered: min observed 292.1, -10%)
  {512, 280},  // 280 MItems/s (debug, lowered: min observed 314.1, -10%)
  {2048, 290}, // 290 MItems/s (debug, lowered: min observed 322.5, -10%)
#endif
};

void GOTestPerfSoundWindchestGroupTask::TestPerfRun() {
  std::cout << "\nPerformance test: GOSoundWindchestGroupTask::Run\n";

  GOMemoryPool pool;
  GOSoundSineProviderTestImpl provider;

  provider.Create(pool, 50);

  GOSoundWindchestGroupTestFixture fixture;
  GOSoundWindchestTask &windchestTask = fixture.GetWindchestTask(0);
  const GOSoundAudioSection *pSection = provider.GetAttack(N_VELOCITY, 0);
  GOSoundResample resample;
  GOSoundSampler samplerTemplate{};

  samplerTemplate.p_SoundProvider = &provider;
  samplerTemplate.stream.InitStream(
    &resample, pSection, GOSoundResample::GO_LINEAR_INTERPOLATION);
  samplerTemplate.InitResamplerIncrement(
    provider.GetTuning(),
    GOSoundResample::rateToFractionIncrement(
      provider.GetTuning() * pSection->GetSampleRate() / TEST_SAMPLE_RATE));
  samplerTemplate.fader.Setup(
    provider.GetGain() * pSection->GetNormGain(),
    provider.GetVelocityVolume(N_VELOCITY));
  samplerTemplate.InitVolumeFactor(provider.GetGain());
  samplerTemplate.velocity = N_VELOCITY;
  samplerTemplate.time = fixture.player.GetTime();

  for (const GOTestPerfSoundBufferBaseline &baseline : BASELINE_RUN) {
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    std::vector<GOSoundSampler> samplers(N_SAMPLERS);
    GOSoundWindchestGroupTask task(
      fixture.roundCounter, fixture.player, windchestTask, nFrames);

    for (unsigned samplerI = 0; samplerI < N_SAMPLERS; samplerI++) {
      samplers[samplerI] = samplerTemplate;
      samplers[samplerI].p_WindchestTask = &windchestTask;
      task.Add(&samplers[samplerI]);
    }

    RunAndEvaluateTest(
      "Run", baseline, N_ITEMS_PER_FRAME, [&task, &windchestTask]() {
        windchestTask.NewRound();
        task.NewRound();
        task.Run();
      });
  }
}

bool GOTestPerfSoundWindchestGroupTask::setUp() {
  m_failedTests.clear();

  std::cout << "\n========== Performance Tests for GOSoundWindchestGroupTask "
               "==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else
  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  return true;
}

void GOTestPerfSoundWindchestGroupTask::run() {
  GO_RUN_TEST(TestPerfRun())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}

bool GOTestPerfSoundWindchestGroupTask::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}
