/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundOrganEngine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <format>
#include <iterator>
#include <mutex>
#include <numbers>
#include <numeric>
#include <thread>
#include <vector>

#include "model/GOEnclosure.h"
#include "model/GOTremulant.h"
#include "model/GOWindchest.h"
#include "sound/GOSoundOrganEngine.h"
#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"
#include "sound/effects/GOSoundShelfFilterProcessor.h"
#include "sound/effects/GOSoundTremulantAmpProcessor.h"
#include "sound/effects/GOSoundVibratoProcessor.h"
#include "sound/playing/GOSoundAudioSection.h"
#include "sound/processing/GOSoundProcessingChain.h"
#include "sound/providers/GOSoundProvider.h"
#include "sound/tasks/GOSoundTremulantTask.h"
#include "sound/tasks/GOSoundTremulantWaveForm.h"
#include "sound/tasks/GOSoundWindchestTask.h"

#include "GOBuffer.h"
#include "GOMemoryPool.h"
#include "GOOrganController.h"

#include "../model/GOTestTremulantFixture.h"
#include "GOTestScope.h"

const std::string GOTestSoundOrganEngine::TEST_NAME = "GOTestSoundOrganEngine";

namespace {
/**
 * A sound provider for tests that start a sampler and do not care what it
 * plays: a looped mono sine and a short fade-out release. It replaces the
 * synthesized tremulant provider the engine tests used as a sample source.
 */
class GOSoundSineProviderTestImpl : public GOSoundProvider {
public:
  GOSoundSineProviderTestImpl();

  /**
   * Builds the attack (one period of a sine, looped) and the release.
   *
   * @param pool the pool for the audio sections
   * @param amplitudePercent the sine amplitude in percent of the full scale;
   *   0 makes a silent provider that still plays, loops and releases
   */
  void Create(GOMemoryPool &pool, unsigned amplitudePercent);
};

constexpr unsigned SAMPLE_RATE = 44100;
// 100 ms
constexpr unsigned N_PERIOD_FRAMES = 4410;
// 10 ms
constexpr unsigned N_RELEASE_FRAMES = 441;
constexpr double FULL_SCALE = 0x7FF0;

GOSoundSineProviderTestImpl::GOSoundSineProviderTestImpl() { m_Gain = 1.0f; }

void GOSoundSineProviderTestImpl::Create(
  GOMemoryPool &pool, unsigned amplitudePercent) {
  ClearData();

  const double amplitude = FULL_SCALE * amplitudePercent / 100.0;
  const double radsPerFrame = 2.0 * std::numbers::pi / N_PERIOD_FRAMES;
  GOBuffer<int16_t> data(N_PERIOD_FRAMES + N_RELEASE_FRAMES);
  int16_t *pData = data.get();

  // The attack: one period, looped
  for (unsigned frameI = 0; frameI < N_PERIOD_FRAMES; ++frameI, ++pData)
    *pData = (int16_t)(amplitude * std::sin(radsPerFrame * frameI));

  // The release: the sine continues and fades out linearly
  for (unsigned frameI = 0; frameI < N_RELEASE_FRAMES; ++frameI, ++pData)
    *pData
      = (int16_t)(amplitude * std::sin(radsPerFrame * frameI) * (1.0 - (double)frameI / N_RELEASE_FRAMES));

  GOWaveLoop loop;

  loop.m_StartPosition = 0;
  loop.m_EndPosition = N_PERIOD_FRAMES - 1;

  std::vector<GOWaveLoop> loops{loop};
  AttackSelector attackInfo;

  attackInfo.m_WaveTremulantStateFor = BOOL3_DEFAULT;
  attackInfo.min_attack_velocity = 0;
  attackInfo.max_released_time = -1;
  m_AttackInfo.push_back(attackInfo);
  m_Attack.push_back(new GOSoundAudioSection(pool));
  m_Attack[0]->Setup(
    nullptr,
    nullptr,
    data.get(),
    GOWave::SF_SIGNEDSHORT_16,
    1,
    SAMPLE_RATE,
    loop.m_EndPosition,
    &loops,
    BOOL3_DEFAULT,
    false,
    0,
    0);

  ReleaseSelector releaseInfo;

  releaseInfo.m_WaveTremulantStateFor = BOOL3_DEFAULT;
  releaseInfo.max_playback_time = -1;
  m_ReleaseInfo.push_back(releaseInfo);
  m_Release.push_back(new GOSoundAudioSection(pool));
  m_Release[0]->Setup(
    nullptr,
    nullptr,
    data.get() + N_PERIOD_FRAMES,
    GOWave::SF_SIGNEDSHORT_16,
    1,
    SAMPLE_RATE,
    N_RELEASE_FRAMES,
    nullptr,
    BOOL3_DEFAULT,
    false,
    0,
    0);

  ComputeReleaseAlignmentInfo();
}
} // namespace

struct EngineConfig {
  unsigned nAudioGroups;
  unsigned nAuxThreads;
  unsigned nOutputs;
};

static const EngineConfig MULTIPLE_CONFIGS[] = {
  {1, 0, 1},
  {2, 0, 1},
  {1, 1, 1},
  {2, 1, 1},
  {1, 0, 2},
  {2, 0, 2},
  {1, 1, 2},
  {2, 1, 2},
};

static constexpr unsigned N_MULTIPLE_CONFIGS = std::size(MULTIPLE_CONFIGS);

GOSoundOrganEngine &GOTestSoundOrganEngine::BuildStartAndConnectEngine(
  unsigned nAudioGroups, unsigned nAuxThreads, unsigned nOutputs) {
  GOSoundOrganEngine &engine
    = BuildAndStartEngine(nAudioGroups, nAuxThreads, nOutputs);

  engine.SetUsed(true);
  engine.SetStreaming(true);

  GOAssert(
    engine.IsUsed() && engine.IsStreaming(),
    "Engine should be USED and STREAMING after connect");

  return engine;
}

void GOTestSoundOrganEngine::DisconnectStopAndDestroyEngine() {
  GOSoundOrganEngine &engine = controller->GetSoundEngine();

  engine.SetStreaming(false);
  engine.SetUsed(false);

  GOAssert(
    engine.IsWorking() && !engine.IsUsed() && !engine.IsStreaming(),
    "Engine should be WORKING and not USED after disconnect");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestSingleOutputLifecycle() {
  GOSoundOrganEngine &engine = BuildStartAndConnectEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);

  for (unsigned periodI = 0; periodI < 5; ++periodI) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);
    const bool didAdvance = engine.ProcessAudioCallback(0, buf);

    GOAssert(
      didAdvance,
      std::format(
        "Period {}: single output should advance the period", periodI));
  }

  DisconnectStopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestTwoOutputsLifecycleWith(
  unsigned nAudioGroups) {
  GOSoundOrganEngine &engine = BuildStartAndConnectEngine(nAudioGroups, 0, 2);

  for (unsigned periodI = 0; periodI < 5; ++periodI) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf0, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf1, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    const bool didAdvanceAfter0 = engine.ProcessAudioCallback(0, buf0);
    const bool didAdvanceAfter1 = engine.ProcessAudioCallback(1, buf1);

    GOAssert(
      !didAdvanceAfter0,
      std::format(
        "Period {}: output 0 of 2 should not advance the period", periodI));
    GOAssert(
      didAdvanceAfter1,
      std::format(
        "Period {}: output 1 of 2 should advance the period", periodI));
  }

  DisconnectStopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestTwoOutputsLifecycle() {
  TestTwoOutputsLifecycleWith(1);
}

void GOTestSoundOrganEngine::TestTwoGroupsTwoOutputsLifecycle() {
  TestTwoOutputsLifecycleWith(2);
}

void GOTestSoundOrganEngine::TestSetUsedTransitions() {
  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);

  for (unsigned cycleI = 0; cycleI < 3; ++cycleI) {
    GOAssert(
      engine.IsWorking() && !engine.IsUsed() && !engine.IsStreaming(),
      std::format(
        "Cycle {}: engine should be WORKING before SetUsed(true)", cycleI));

    engine.SetUsed(true);

    GOAssert(
      engine.IsUsed() && !engine.IsStreaming(),
      std::format(
        "Cycle {}: engine should be USED after SetUsed(true)", cycleI));

    engine.SetStreaming(true);

    GOAssert(
      engine.IsUsed() && engine.IsStreaming(),
      std::format(
        "Cycle {}: engine should be STREAMING after SetStreaming(true)",
        cycleI));

    engine.SetStreaming(false);

    GOAssert(
      engine.IsUsed() && !engine.IsStreaming(),
      std::format(
        "Cycle {}: engine should be USED after SetStreaming(false)", cycleI));

    engine.SetUsed(false);

    GOAssert(
      engine.IsWorking() && !engine.IsUsed() && !engine.IsStreaming(),
      std::format(
        "Cycle {}: engine should be WORKING after SetUsed(false)", cycleI));
  }

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestBuildStopCyclesAsyncCallbacksXrun() {
  for (unsigned cycleI = 0; cycleI < 100; ++cycleI) {
    GOSoundOrganEngine &engine = BuildStartAndConnectEngine(
      /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);

    std::atomic_bool isRunning{true};

    auto threadBody = [&]() {
      while (isRunning.load()) {
        GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
          buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

        engine.ProcessAudioCallback(0, buf);
      }
    };

    std::thread t1(threadBody);
    std::thread t2(threadBody);

    std::this_thread::sleep_for(std::chrono::milliseconds(1));

    isRunning.store(false);
    t1.join();
    t2.join();

    DisconnectStopAndDestroyEngine();
  }
}

void GOTestSoundOrganEngine::TestMultipleConfigsAsyncCallbacks() {
  static constexpr unsigned N_PERIODS = 100;

  for (unsigned cycleI = 0; cycleI < 100; ++cycleI) {
    const EngineConfig &cfg = MULTIPLE_CONFIGS[cycleI % N_MULTIPLE_CONFIGS];

    GOSoundOrganEngine &engine = BuildStartAndConnectEngine(
      cfg.nAudioGroups, cfg.nAuxThreads, cfg.nOutputs);

    std::vector<std::thread> threads;

    for (unsigned outputI = 0; outputI < cfg.nOutputs; ++outputI) {
      threads.emplace_back([&, outputI]() {
        for (unsigned periodI = 0; periodI < N_PERIODS; ++periodI) {
          GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
            buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

          engine.ProcessAudioCallback(outputI, buf);
        }
      });
    }

    for (std::thread &t : threads)
      t.join();

    DisconnectStopAndDestroyEngine();
  }
}

void GOTestSoundOrganEngine::TestDisconnectWithXrunDeadlock() {
  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 2);

  engine.SetUsed(true);
  engine.SetStreaming(true);

  // Period 0: complete normally so the engine is ready for period 1.
  {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf0, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf1, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    engine.ProcessAudioCallback(0, buf0);
    engine.ProcessAudioCallback(1, buf1);
  }

  // Period 1, output 0 (first call) — marks state.wait=true for output 0.
  // Output 1 is not yet processed, so the period has not advanced.
  {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf0, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    engine.ProcessAudioCallback(0, buf0);
  }

  // Simulate GOSoundSystem's m_NCallbacksEntered / disconnect logic.
  std::atomic_uint nActiveCallbacks{0};
  std::mutex mu;
  std::condition_variable cv;
  std::atomic_bool isStopping{false};
  std::atomic_bool isRunning{true};

  // Audio thread: calls PAC(0) in a tight loop (xrun on output 0).
  // Since state.wait=true and IsStreaming()=true, the first call immediately
  // blocks at [W1].
  std::thread audioThread([&]() {
    while (isRunning.load()) {
      if (!isStopping.load()) {
        ++nActiveCallbacks;

        GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
          buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

        engine.ProcessAudioCallback(0, buf); // blocks at [W1]

        if (--nActiveCallbacks == 0 && isStopping.load())
          cv.notify_all();
      }
    }
  });

  // Spin until the audio thread is inside PAC (blocked at [W1]).
  while (nActiveCallbacks.load() == 0)
    std::this_thread::yield();

  // Mirrors GOSoundSystem::DisconnectFromEngine:
  // stop accepting new callbacks, then unblock callbacks waiting at [W1].
  isStopping.store(true);
  engine.SetStreaming(false);

  // SetStreaming(false) broadcast [W1]: PAC(0) exits early (fills silence),
  // nActiveCallbacks drops to 0, and the wait completes within 1s.
  bool didFinish;

  {
    std::unique_lock<std::mutex> lk(mu);

    didFinish = cv.wait_for(lk, std::chrono::seconds(1), [&] {
      return nActiveCallbacks.load() == 0;
    });
  }

  // Audio thread has exited PAC; let it see isRunning=false and terminate.
  isRunning.store(false);
  audioThread.join();

  engine.SetUsed(false);
  StopAndDestroyEngine();

  GOAssert(
    didFinish,
    "DisconnectFromEngine should not deadlock: all active callbacks should "
    "finish within 1s of isStopping being set");
}

void GOTestSoundOrganEngine::TestReconnectAfterMidPeriodDisconnect() {
  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 3);

  // First streaming session: process only outputs 0 and 1, leaving the period
  // incomplete. This leaves m_NCallbacksEntered=2 and m_NCallbacksFinished=2.
  engine.SetUsed(true);
  engine.SetStreaming(true);

  {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf0, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf1, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    engine.ProcessAudioCallback(0, buf0);
    engine.ProcessAudioCallback(1, buf1);
  }

  engine.SetStreaming(false);
  engine.SetUsed(false);

  // Second streaming session: without an intervening StopEngine(), the
  // interrupted period is preserved rather than discarded - SetStreaming(true)
  // must not touch its counters or outputs 0/1's wait flags, so only the
  // missing output (2) is needed to finish it. Calling 0 or 1 again first
  // would block at [W1] until 2 arrives, exactly as it would mid-session.
  engine.SetUsed(true);
  engine.SetStreaming(true);

  {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf2, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    const bool didAdvance = engine.ProcessAudioCallback(2, buf2);

    GOAssert(
      didAdvance,
      "output 2 alone completes the period interrupted before the "
      "disconnect");
  }

  for (unsigned periodI = 0; periodI < 5; ++periodI) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf0, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf1, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf2, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    const bool didAdvanceAfter0 = engine.ProcessAudioCallback(0, buf0);
    const bool didAdvanceAfter1 = engine.ProcessAudioCallback(1, buf1);
    const bool didAdvanceAfter2 = engine.ProcessAudioCallback(2, buf2);

    GOAssert(
      !didAdvanceAfter0 && !didAdvanceAfter1 && didAdvanceAfter2,
      std::format(
        "Period {}: only output 2 should advance the period", periodI));
  }

  engine.SetStreaming(false);
  engine.SetUsed(false);
  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestStopStartResumePreservesSamplers() {
  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  GOSoundOrganEngine &engine = BuildAndStartEngine(1, 0, 1);

  // No pipe exists on windchest 1, so BuildEngine did not build a grid cell
  // for it - route it explicitly before starting a sample there.
  GOSoundOrganEngine::AudioGroupRoutingChange routingChange
    = engine.PrepareSoundRoutingFor({{1, 0}});

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(routingChange));
  engine.StartEngine();

  GOSoundSineProviderTestImpl provider;

  provider.Create(controller->GetMemoryPool(), 0);

  GOSoundSampler *pSampler
    = engine.GetSamplerPlayer().StartPipeSample(&provider, 1, 0, 80, 0, 0);

  GOAssert(pSampler, "Sample should have started");

  const unsigned usedBeforeStop = engine.GetUsedSamplerCount();

  engine.StopEngine();
  GOAssert(
    !engine.IsIdle() && !engine.IsWorking(),
    "Engine should be BUILT after StopEngine");
  GOAssert(
    engine.GetUsedSamplerCount() == usedBeforeStop,
    "Pool usage must not change across StopEngine - samplers are not "
    "returned, only dispatch stops");

  engine.StartEngine();
  GOAssert(engine.IsWorking(), "Engine should be WORKING after resume");
  GOAssert(
    engine.GetUsedSamplerCount() == usedBeforeStop,
    "Resumed sample must still be checked out of the pool");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestDestroyRebuildReclaimsAndResizesPool() {
  static constexpr unsigned FIRST_LIMIT = 4;

  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  GOSoundOrganEngine &engine = BuildAndStartEngine(1, 0, 1);

  engine.SetHardPolyphony(FIRST_LIMIT);

  // No pipe exists on windchest 1, so BuildEngine did not build a grid cell
  // for it - route it explicitly before starting samples there.
  GOSoundOrganEngine::AudioGroupRoutingChange routingChange
    = engine.PrepareSoundRoutingFor({{1, 0}});

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(routingChange));
  engine.StartEngine();

  GOSoundSineProviderTestImpl provider;

  provider.Create(controller->GetMemoryPool(), 0);
  for (unsigned i = 0; i < FIRST_LIMIT; i++)
    GOAssert(
      engine.GetSamplerPlayer().StartPipeSample(&provider, 1, 0, 80, 0, 0),
      "Sample should have started within the polyphony limit");

  StopAndDestroyEngine();
  GOAssert(
    engine.GetUsedSamplerCount() == FIRST_LIMIT,
    "DestroyEngine must not itself touch the pool - reclaiming happens on "
    "the following BuildEngine, not here");

  engine.SetHardPolyphony(FIRST_LIMIT / 2);
  BuildAndStartEngine(1, 0, 1);
  GOAssert(
    engine.GetUsedSamplerCount() == 0,
    "The following BuildEngine must reclaim every checked-out sampler");
  GOAssert(
    engine.GetHardPolyphony() == FIRST_LIMIT / 2,
    "A lowered polyphony limit must still take effect across a rebuild, "
    "now that the pool shrink happens in BuildEngine rather than "
    "DestroyEngine");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestAudioGroupRoutingChangeIsEmpty() {
  GOSoundOrganEngine::AudioGroupRoutingChange defaultChange;

  GOAssert(
    defaultChange.IsEmpty(),
    "A default-constructed AudioGroupRoutingChange should be empty");

  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  GOSoundOrganEngine &engine = BuildAndStartEngine(2, 0, 1);
  GOSoundOrganEngine::AudioGroupRoutingChange realChange
    = engine.PrepareSoundRoutingFor({{1, 1}});

  GOAssert(
    !realChange.IsEmpty(),
    "A PrepareSoundRoutingFor() call that actually builds a task should not "
    "be empty");

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(realChange));
  engine.StartEngine();

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestHasSoundRoutingFor() {
  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  GOSoundOrganEngine &engine = BuildAndStartEngine(2, 0, 1);

  GOAssert(
    !engine.HasSoundRoutingFor(1, 1),
    "A pair with no task should not be routable yet");

  GOSoundOrganEngine::AudioGroupRoutingChange change
    = engine.PrepareSoundRoutingFor({{1, 1}});

  GOAssert(
    engine.HasSoundRoutingFor(1, 1),
    "HasSoundRoutingFor() should reflect grid population as soon as "
    "PrepareSoundRoutingFor() has built its cells, even before "
    "CommitSoundRoutingFor() registers them with the scheduler");

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(change));
  engine.StartEngine();

  GOAssert(
    engine.HasSoundRoutingFor(1, 1),
    "HasSoundRoutingFor() should stay true after Commit");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestPrepareAndCommitSoundRoutingFor() {
  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  GOSoundOrganEngine &engine = BuildAndStartEngine(2, 0, 1);

  GOSoundOrganEngine::AudioGroupRoutingChange change
    = engine.PrepareSoundRoutingFor({{1, 1}});

  GOAssert(
    !change.IsEmpty(),
    "Preparing a genuinely missing pair should not be empty");

  // A second Prepare for the same pair, without an intervening Commit, must
  // not try to build the cell again - the grid cell built by the first call
  // already makes Has() true.
  GOSoundOrganEngine::AudioGroupRoutingChange secondChange
    = engine.PrepareSoundRoutingFor({{1, 1}});

  GOAssert(
    secondChange.IsEmpty(),
    "A repeated PrepareSoundRoutingFor() for an already-built pair should "
    "find nothing left to do");

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(change));
  engine.StartEngine();

  GOSoundSineProviderTestImpl provider;

  provider.Create(controller->GetMemoryPool(), 0);

  GOSoundSampler *pSampler
    = engine.GetSamplerPlayer().StartPipeSample(&provider, 1, 1, 80, 0, 0);

  GOAssert(
    pSampler,
    "Starting a sample on a pair made routable via Prepare/Commit must not "
    "hit GetWindchestGroupTask()'s assert(pTask)");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestPrepareAndCommitTremulantWaveForms() {
  controller->AddTremulant(load_tremulant(*controller, "Synth", 100, 4, 4, 20));
  controller->AddTremulant(load_tremulant(*controller, "Wave", 100, 4, 4, 20));

  GOSoundOrganEngine &engine = BuildAndStartEngine(1, 0, 1);

  GOAssert(engine.mo_TremulantTasks.size() == 2, "wrong number of tasks");

  GOSoundTremulantTask &synthTask = *engine.mo_TremulantTasks[0];
  GOSoundTremulantTask &waveTask = *engine.mo_TremulantTasks[1];

  // 100 ms at SAMPLE_RATE
  GOAssert(
    synthTask.o_WaveForm && synthTask.o_WaveForm->GetNLoopFrames() == 9600,
    "BuildEngine() must install the wave form of a Synth tremulant");
  GOAssert(
    !waveTask.o_WaveForm,
    "BuildEngine() must not give a wave form to a Wave tremulant");

  // The new form differs from the installed one
  controller->GetTremulant(0)->ApplySynthParamChanges({.periodMs = 50});

  GOSoundOrganEngine::TremulantWaveFormChange change
    = engine.PrepareTremulantWaveForms({0, 1});

  GOAssert(!change.IsEmpty(), "two items were expected");
  GOAssert(change.items.size() == 2, "two items were expected");
  GOAssert(change.items[0].tremulantIndex == 0, "wrong tremulant index");
  GOAssert(
    change.items[0].oWaveForm
      && change.items[0].oWaveForm->GetNLoopFrames() == 4800,
    "Prepare must build the new form from the current parameters");
  GOAssert(change.items[1].tremulantIndex == 1, "wrong tremulant index");
  GOAssert(!change.items[1].oWaveForm, "a Wave tremulant has no wave form");
  GOAssert(
    synthTask.o_WaveForm->GetNLoopFrames() == 9600,
    "Prepare must not touch the installed form");

  engine.StopEngine();
  engine.CommitTremulantWaveForms(change);
  engine.StartEngine();

  GOAssert(
    synthTask.o_WaveForm->GetNLoopFrames() == 4800,
    "Commit must install the new form");
  GOAssert(
    change.items[0].oWaveForm
      && change.items[0].oWaveForm->GetNLoopFrames() == 9600,
    "Commit must leave the replaced form in the change");
  GOAssert(!change.items[1].oWaveForm, "a Wave tremulant has still no form");

  // The replaced forms are freed after the resume
  change = {};

  GOSoundOrganEngine::TremulantWaveFormChange emptyChange
    = engine.PrepareTremulantWaveForms({});

  GOAssert(emptyChange.IsEmpty(), "nothing was requested");
  engine.StopEngine();
  engine.CommitTremulantWaveForms(emptyChange);
  engine.StartEngine();
  GOAssert(
    synthTask.o_WaveForm->GetNLoopFrames() == 4800,
    "an empty commit must change nothing");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestTremulantKeepsPhaseAcrossCommit() {
  // 100 ms (9600 frames at SAMPLE_RATE), the ramps 10 ms (960 frames)
  // The controller is shared with the other tests, which may have added
  // tremulants before
  const unsigned tremulantI = controller->AddTremulant(
    load_tremulant(*controller, "Synth", 100, 100, 100, 20));

  GOSoundOrganEngine &engine = BuildAndStartEngine(1, 0, 1);
  GOSoundTremulantTask &task = *engine.mo_TremulantTasks[tremulantI];
  GOTremulant &tremulant = *controller->GetTremulant(tremulantI);

  tremulant.SetButtonState(true);
  GOAssert(tremulant.IsEngaged(), "the tremulant must be engaged");

  // Run until the start ramp is over and then some more, to be inside the loop
  const unsigned nRoundsToRunBefore = 2
      * task.o_WaveForm->GetRamp(true).GetNRampFrames()
      / task.m_NFramesPerBuffer
    + 3;

  for (unsigned roundI = 0; roundI < nRoundsToRunBefore; ++roundI) {
    task.NewRound();
    task.EnsureDone();
  }
  GOAssert(
    task.o_WaveForm->GetRamp(true).IsOverAt(task.m_RampFrameI),
    "the start ramp must be over");

  const unsigned nOldLoopFrames = task.o_WaveForm->GetNLoopFrames();
  const double fractionBefore
    = (double)task.m_position.GetIndex() / nOldLoopFrames;

  GOAssert(fractionBefore > 0.0, "the cursor must have moved");

  // Another period, so the loop length changes
  tremulant.ApplySynthParamChanges({.periodMs = 50});

  GOSoundOrganEngine::TremulantWaveFormChange change
    = engine.PrepareTremulantWaveForms({tremulantI});

  engine.StopEngine();
  engine.CommitTremulantWaveForms(change);
  engine.StartEngine();
  change = {};

  const unsigned nNewLoopFrames = task.o_WaveForm->GetNLoopFrames();

  GOAssert(
    nNewLoopFrames == nOldLoopFrames / 2,
    std::format(
      "the loop must be shorter: {} -> {}", nOldLoopFrames, nNewLoopFrames));
  GOAssert(
    std::abs(
      (double)task.m_position.GetIndex() / nNewLoopFrames - fractionBefore)
      <= 1.0 / nNewLoopFrames,
    "the tremulant must keep the fraction of the loop it was at");

  // Still modulated over a whole period after the commit
  float minAmplitude = 1.0f;
  float maxAmplitude = 1.0f;

  for (unsigned roundI = 0,
                nRounds = nNewLoopFrames / task.m_NFramesPerBuffer + 1;
       roundI < nRounds;
       ++roundI) {
    task.NewRound();
    task.EnsureDone();

    const uint16_t *pGain = task.GetAmpChunk();

    GOAssert(pGain, "the engaged tremulant must publish the gains");
    for (unsigned nFramesLeft = task.m_NFramesPerBuffer; nFramesLeft > 0;
         --nFramesLeft) {
      const float amplitude
        = (float)*pGain++ / GOSoundAmpModulation::UNIT_AMP_F;

      minAmplitude = std::min(minAmplitude, amplitude);
      maxAmplitude = std::max(maxAmplitude, amplitude);
    }
  }
  GOAssert(
    maxAmplitude > 1.1f && minAmplitude < 0.9f,
    "the tremulant must still modulate the amplitude after the commit");
  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestSamplerAudioReachesPlanarOutput() {
  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);

  GOSoundOrganEngine::AudioGroupRoutingChange routingChange
    = engine.PrepareSoundRoutingFor({{1, 0}});

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(routingChange));
  engine.StartEngine();

  GOSoundSineProviderTestImpl provider;

  // amplitude 50% (unlike the other tests in this suite, which pass 0 for
  // a deliberately silent fixture since they only check pool bookkeeping):
  // this test needs actual non-zero waveform data to reach the output.
  provider.Create(controller->GetMemoryPool(), 50);

  GOSoundSampler *pSampler
    = engine.GetSamplerPlayer().StartPipeSample(&provider, 1, 0, 80, 0, 0);

  GOAssert(pSampler, "Sample should have started");

  engine.SetUsed(true);
  engine.SetStreaming(true);

  bool foundNonSilentFrame = false;

  for (unsigned periodI = 0; periodI < 20 && !foundNonSilentFrame; ++periodI) {
    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    engine.ProcessAudioCallback(0, buf);

    for (unsigned channelI = 0;
         channelI < N_OUTPUT_CHANNELS && !foundNonSilentFrame;
         ++channelI) {
      const float *pData = buf.GetChannelBuffer(channelI).GetData();

      for (unsigned frameI = 0; frameI < N_SAMPLES_PER_BUFFER; ++frameI)
        if (pData[frameI] != 0.0f) {
          foundNonSilentFrame = true;
          break;
        }
    }
  }

  // This only proves audio isn't silently lost end-to-end through the
  // windchest-group merge; it does not by itself distinguish correct output
  // from a channel/frame transpose, since a transposed signal is still
  // non-zero and would also pass.
  GOAssert(
    foundNonSilentFrame,
    "a started sample's audio must reach the planar output buffer through "
    "the windchest-group merge, not be silently lost");

  engine.SetStreaming(false);
  engine.SetUsed(false);
  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestChainReflectsWindchestEnclosures() {
  // Windchest indices, not just counts, matter here (unlike this suite's
  // routing-only tests, which just need *some* valid index): controller is
  // shared across every TestXxx() in this suite's single run(), so earlier
  // tests' own AddWindchest() calls may have already added windchests -
  // AddWindchest()'s own return value, not an assumed 1/2, is the only
  // reliable way to know which index each of these two actually landed at.
  std::unique_ptr<GOWindchest> oWindchestWithEnclosures
    = std::make_unique<GOWindchest>(*controller);
  GOWindchest *const pWindchestWithEnclosures = oWindchestWithEnclosures.get();
  const unsigned emptyWindchestN
    = controller->AddWindchest(std::make_unique<GOWindchest>(*controller));
  const unsigned windchestWithEnclosuresN
    = controller->AddWindchest(std::move(oWindchestWithEnclosures));

  for (unsigned enclosureI = 0; enclosureI < 2; enclosureI++) {
    std::unique_ptr<GOEnclosure> oEnclosure
      = std::make_unique<GOEnclosure>(*controller);
    GOEnclosure *const pEnclosure = oEnclosure.get();

    controller->AddEnclosure(std::move(oEnclosure));
    pWindchestWithEnclosures->AddEnclosure(pEnclosure);
  }

  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);

  GOAssert(
    engine.GetWindchestChainAt(emptyWindchestN).IsEmpty(),
    "a windchest with no enclosures must get an empty chain");

  const GOSoundProcessingChain &chainWithEnclosures
    = engine.GetWindchestChainAt(windchestWithEnclosuresN);
  unsigned nShelfProcessors = 0;

  for (unsigned n = chainWithEnclosures.GetNProcessors(), processorI = 0;
       processorI < n;
       processorI++)
    if (dynamic_cast<const GOSoundShelfFilterProcessor *>(
          &chainWithEnclosures.GetProcessor(processorI)))
      nShelfProcessors++;
  GOAssert(
    nShelfProcessors == 2,
    "a windchest with 2 enclosures must get exactly 2 "
    "GOSoundShelfFilterProcessor instances in its chain, one per enclosure "
    "(counted by type, not raw processor count, so this stays correct if "
    "a future stage adds other processor types to the same chain)");

  StopAndDestroyEngine();
}

/** A provider whose gain can be changed from a test, like the voicing
 * controls change it during playback */
class GOTestLiveChangeProvider : public GOSoundSineProviderTestImpl {
public:
  void SetGainForTest(float gain) { m_Gain = gain; }
};

std::vector<float> GOTestSoundOrganEngine::RunLiveChangeScenario(
  unsigned changePeriodI, float newGain, float newTuningCent) {
  static constexpr unsigned N_PERIODS = 200;

  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);

  // The random detune of the start of a pipe would make runs differ
  engine.SetRandomizeSpeaking(false);

  // No pipe exists on windchest 1, so BuildAndStartEngine() did not build a
  // grid cell for it - route it explicitly before starting a sample there.
  // Without it GetWindchestGroupTask() hits assert(pTask).
  GOSoundOrganEngine::AudioGroupRoutingChange routingChange
    = engine.PrepareSoundRoutingFor({{1, 0}});

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(routingChange));
  engine.StartEngine();

  GOTestLiveChangeProvider provider;

  provider.Create(controller->GetMemoryPool(), 50);

  GOSoundSampler *pSampler
    = engine.GetSamplerPlayer().StartPipeSample(&provider, 1, 0, 80, 0, 0);

  GOAssert(pSampler, "Sample should have started");

  engine.SetUsed(true);
  engine.SetStreaming(true);

  std::vector<float> periodEnergies;

  for (unsigned periodI = 0; periodI < N_PERIODS; ++periodI) {
    if (periodI == changePeriodI) {
      provider.SetGainForTest(newGain);
      provider.SetTuning(newTuningCent);
    }

    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    engine.ProcessAudioCallback(0, buf);

    const float *pData = buf.GetChannelBuffer(0).GetData();

    periodEnergies.push_back(std::accumulate(
      pData, pData + N_SAMPLES_PER_BUFFER, 0.0f, [](float energy, float item) {
        return energy + item * item;
      }));
  }

  engine.SetStreaming(false);
  engine.SetUsed(false);
  StopAndDestroyEngine();
  return periodEnergies;
}

void GOTestSoundOrganEngine::TestPlayingSamplerFollowsProviderChanges() {
  static constexpr unsigned CHANGE_PERIOD_I = 50;
  // The fader changes the volume smoothly in 1024 frames
  static constexpr unsigned RAMP_PERIODS = 1024 / N_SAMPLES_PER_BUFFER + 2;
  static constexpr unsigned FIRST_SETTLED_PERIOD_I
    = CHANGE_PERIOD_I + RAMP_PERIODS;

  controller->AddWindchest(std::make_unique<GOWindchest>(*controller));

  // A period index that is never reached: the provider is never touched
  static constexpr unsigned NEVER_I = 100000;

  // the original gain of GOSoundSineProviderTestImpl is 1.0 and the original
  // tuning is 0 cents
  const std::vector<float> untouched
    = RunLiveChangeScenario(NEVER_I, 1.0f, 0.0f);
  const std::vector<float> unchanged
    = RunLiveChangeScenario(CHANGE_PERIOD_I, 1.0f, 0.0f);
  const std::vector<float> halfGain
    = RunLiveChangeScenario(CHANGE_PERIOD_I, 0.5f, 0.0f);
  const std::vector<float> centsUp
    = RunLiveChangeScenario(CHANGE_PERIOD_I, 1.0f, 100.0f);

  GOAssert(
    untouched.size() == unchanged.size() && untouched.size() == halfGain.size()
      && untouched.size() == centsUp.size(),
    "all scenarios must produce the same number of periods");

  // setting the same values must not alter the sound at all
  for (unsigned n = untouched.size(), periodI = 0; periodI < n; ++periodI)
    GOAssert(
      untouched[periodI] == unchanged[periodI],
      std::format(
        "setting the same gain and tuning during playback must not alter the "
        "output: period {} differs ({} vs {})",
        periodI,
        untouched[periodI],
        unchanged[periodI]));

  // before the change all scenarios must be identical
  for (unsigned periodI = 0; periodI < CHANGE_PERIOD_I; ++periodI) {
    GOAssert(
      unchanged[periodI] == halfGain[periodI]
        && unchanged[periodI] == centsUp[periodI],
      "the output before the change must not depend on the later change");
  }

  // the gain: after the ramp the energy is the squared ratio of the gains
  unsigned nCheckedPeriods = 0;

  for (unsigned n = unchanged.size(), periodI = FIRST_SETTLED_PERIOD_I;
       periodI < n;
       ++periodI) {
    if (unchanged[periodI] > 1e-12f) {
      const float ratio = halfGain[periodI] / unchanged[periodI];

      GOAssert(
        std::fabs(ratio - 0.25f) < 1e-3f,
        std::format(
          "period {}: halving the gain of a playing sample must scale the "
          "energy to 0.25, got {}",
          periodI,
          ratio));
      nCheckedPeriods++;
    }
  }
  GOAssert(nCheckedPeriods > 20, "the sample must be audible after the change");

  // the gain must change gradually: in the period of the change the same
  // samples are scaled by a factor between 1.0 and 0.5, so the energy is
  // between 0.25 and 1.0 of the unchanged one
  GOAssert(
    halfGain[CHANGE_PERIOD_I] <= unchanged[CHANGE_PERIOD_I] * 1.0001f
      && halfGain[CHANGE_PERIOD_I] >= unchanged[CHANGE_PERIOD_I] * 0.2499f,
    "the energy in the period of the change must be between the old and the "
    "new level");

  // the tuning: the pitch change must alter the output after the change
  float maxRelativeDifference = 0.0f;

  for (unsigned n = unchanged.size(), periodI = FIRST_SETTLED_PERIOD_I;
       periodI < n;
       ++periodI)
    if (unchanged[periodI] > 1e-12f)
      maxRelativeDifference = std::max(
        maxRelativeDifference,
        std::fabs(centsUp[periodI] - unchanged[periodI]) / unchanged[periodI]);
  GOAssert(
    maxRelativeDifference > 1e-3f,
    "raising the tuning of a playing sample must alter its output");
}

void GOTestSoundOrganEngine::TestChainHoldsTremulantProcessors() {
  // The indices are taken from the return values: the controller is shared
  // across the tests of this suite, so earlier tests may have added items
  std::unique_ptr<GOWindchest> oWindchest
    = std::make_unique<GOWindchest>(*controller);
  GOWindchest *const pWindchest = oWindchest.get();
  const unsigned windchestN = controller->AddWindchest(std::move(oWindchest));
  const unsigned synthI = controller->AddTremulant(
    load_tremulant(*controller, "Synth", 100, 4, 4, 20));
  const unsigned waveI = controller->AddTremulant(
    load_tremulant(*controller, "Wave", 100, 4, 4, 20));
  const unsigned secondSynthI = controller->AddTremulant(
    load_tremulant(*controller, "Synth", 100, 4, 4, 20));
  std::unique_ptr<GOEnclosure> oEnclosure
    = std::make_unique<GOEnclosure>(*controller);
  GOEnclosure *const pEnclosure = oEnclosure.get();

  controller->AddEnclosure(std::move(oEnclosure));
  pWindchest->AddTremulant(synthI);
  pWindchest->AddTremulant(waveI);
  pWindchest->AddTremulant(secondSynthI);
  pWindchest->AddEnclosure(pEnclosure);

  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);
  const GOSoundProcessingChain &chain = engine.GetWindchestChainAt(windchestN);
  unsigned nVibratoProcessors = 0;
  unsigned nAmpProcessors = 0;
  unsigned nAmpAfterVibrato = 0;
  unsigned nShelfProcessors = 0;
  unsigned lastTremulantI = 0;
  unsigned firstShelfI = chain.GetNProcessors();

  for (unsigned n = chain.GetNProcessors(), processorI = 0; processorI < n;
       processorI++) {
    const GOSoundProcessor &processor = chain.GetProcessor(processorI);

    if (dynamic_cast<const GOSoundVibratoProcessor *>(&processor)) {
      nVibratoProcessors++;
      lastTremulantI = processorI;
    } else if (dynamic_cast<const GOSoundTremulantAmpProcessor *>(&processor)) {
      nAmpProcessors++;
      lastTremulantI = processorI;
      // The amplitude goes right after the vibrato of its tremulant
      if (
        processorI > 0
        && dynamic_cast<const GOSoundVibratoProcessor *>(
          &chain.GetProcessor(processorI - 1)))
        nAmpAfterVibrato++;
    } else if (dynamic_cast<const GOSoundShelfFilterProcessor *>(&processor)) {
      nShelfProcessors++;
      firstShelfI = std::min(firstShelfI, processorI);
    }
  }
  GOAssert(
    nVibratoProcessors == 2 && nAmpProcessors == 2,
    "one vibrato and one amplitude processor per non-Wave tremulant, none for "
    "a Wave one");
  GOAssert(
    nAmpAfterVibrato == 2,
    "every amplitude processor must directly follow the vibrato of its "
    "tremulant");
  GOAssert(nShelfProcessors == 1, "the shelf filter must stay");
  GOAssert(
    lastTremulantI < firstShelfI,
    "all the tremulant processors must precede the shelf filters");

  StopAndDestroyEngine();
}

void GOTestSoundOrganEngine::TestWindchestAmplitudeExcludesTremulant() {
  std::unique_ptr<GOWindchest> oWindchest
    = std::make_unique<GOWindchest>(*controller);
  GOWindchest *const pWindchest = oWindchest.get();
  const unsigned windchestN = controller->AddWindchest(std::move(oWindchest));
  // 40 ms, the fast ramps and the depth 50% so that the modulation is large
  const unsigned tremulantI = controller->AddTremulant(
    load_tremulant(*controller, "Synth", 40, 100, 100, 50));

  pWindchest->AddTremulant(tremulantI);

  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);
  GOSoundWindchestTask &windchestTask = engine.GetWindchestTaskAt(windchestN);
  GOSoundTremulantTask &tremulantTask = *engine.mo_TremulantTasks[tremulantI];

  controller->GetTremulant(tremulantI)->SetButtonState(true);

  float minGain = 1.0f;
  float maxGain = 1.0f;

  // 2 periods of the tremulant: 40 ms = 1764 frames at SAMPLE_RATE
  for (unsigned roundI = 0,
                nRounds = 2 * 1764 / tremulantTask.m_NFramesPerBuffer;
       roundI < nRounds;
       ++roundI) {
    tremulantTask.NewRound();
    windchestTask.NewRound();

    GOAssert(
      windchestTask.GetAmplitude()
        == engine.GetAmplitude() * pWindchest->GetAmplitude(),
      "the amplitude of the windchest task must not include the tremulant");

    const uint16_t *pGain = tremulantTask.GetAmpChunk();

    if (pGain)
      for (unsigned nFramesLeft = tremulantTask.m_NFramesPerBuffer;
           nFramesLeft > 0;
           --nFramesLeft) {
        const float gain = (float)*pGain++ / GOSoundAmpModulation::UNIT_AMP_F;

        minGain = std::min(minGain, gain);
        maxGain = std::max(maxGain, gain);
      }
  }
  GOAssert(
    maxGain > 1.1f && minGain < 0.9f,
    "the tremulant must modulate, otherwise the test proves nothing");
  StopAndDestroyEngine();
}

GOTestSoundOrganEngine::ReleaseTailResult GOTestSoundOrganEngine::
  RunReleaseTailScenario(
    unsigned windchestN, unsigned tremulantI, bool isEngaged) {
  static constexpr unsigned N_PERIODS = 60;

  GOSoundOrganEngine &engine = BuildAndStartEngine(
    /* nAudioGroups */ 1, /* nAuxThreads */ 0, /* nOutputs */ 1);
  GOSoundTremulantTask &tremulantTask = *engine.mo_TremulantTasks[tremulantI];

  // The random detune of the start of a pipe would make runs differ
  engine.SetRandomizeSpeaking(false);

  GOSoundOrganEngine::AudioGroupRoutingChange routingChange
    = engine.PrepareSoundRoutingFor({{windchestN, 0}});

  engine.StopEngine();
  engine.CommitSoundRoutingFor(std::move(routingChange));
  engine.StartEngine();
  controller->GetTremulant(tremulantI)->SetButtonState(isEngaged);

  GOSoundSineProviderTestImpl provider;

  provider.Create(controller->GetMemoryPool(), 50);

  GOSoundSampler *pSampler = engine.GetSamplerPlayer().StartPipeSample(
    &provider, windchestN, 0, 80, 0, 0);

  GOAssert(pSampler, "Sample should have started");
  engine.SetUsed(true);
  engine.SetStreaming(true);

  ReleaseTailResult result;

  for (unsigned periodI = 0; periodI < N_PERIODS; ++periodI) {
    if (periodI == RELEASE_PERIOD_I)
      engine.GetSamplerPlayer().StopSample(&provider, pSampler);

    GO_DECLARE_LOCAL_SOUND_BUFFER_PLANAR(
      buf, N_OUTPUT_CHANNELS, N_SAMPLES_PER_BUFFER);

    engine.ProcessAudioCallback(0, buf);

    const float *pData = buf.GetChannelBuffer(0).GetData();
    /* The scheduler has finished the round, so GetAmpChunk() would assert
     * IsDone(); the chunk of the round stays valid until the next DoRun() */
    const uint16_t *pGain = tremulantTask.p_AmpChunk;

    for (unsigned frameI = 0; frameI < N_SAMPLES_PER_BUFFER; ++frameI) {
      result.output.push_back(pData[frameI]);
      result.gains.push_back(
        pGain ? (float)pGain[frameI] / GOSoundAmpModulation::UNIT_AMP_F : 1.0f);
    }
  }
  engine.SetStreaming(false);
  engine.SetUsed(false);
  StopAndDestroyEngine();
  return result;
}

void GOTestSoundOrganEngine::TestReleaseTailIsAmplitudeModulated() {
  std::unique_ptr<GOWindchest> oWindchest
    = std::make_unique<GOWindchest>(*controller);
  GOWindchest *const pWindchest = oWindchest.get();
  const unsigned windchestN = controller->AddWindchest(std::move(oWindchest));
  // An amplitude-only tremulant: the pitch is not modulated
  const unsigned tremulantI = controller->AddTremulant(
    load_tremulant(*controller, "Synth", 40, 100, 100, 50));

  pWindchest->AddTremulant(tremulantI);

  const ReleaseTailResult plain
    = RunReleaseTailScenario(windchestN, tremulantI, false);
  const ReleaseTailResult modulated
    = RunReleaseTailScenario(windchestN, tremulantI, true);

  GOAssert(
    plain.output.size() == modulated.output.size(),
    "both runs must produce the same number of frames");

  float minGain = 1.0f;
  float maxGain = 1.0f;
  unsigned nCheckedFrames = 0;

  // From the release on, the sound is the tail only
  for (unsigned n = plain.output.size(),
                frameI = RELEASE_PERIOD_I * N_SAMPLES_PER_BUFFER;
       frameI < n;
       ++frameI) {
    const float plainValue = plain.output[frameI];

    if (std::fabs(plainValue) > 1e-4f) {
      const float gain = modulated.gains[frameI];

      GOAssert(
        std::fabs(modulated.output[frameI] - plainValue * gain)
          <= 1e-3f * std::fabs(plainValue),
        std::format(
          "frame {}: the tail must be multiplied by the gain {}: {} vs {}",
          frameI,
          gain,
          modulated.output[frameI],
          plainValue));
      minGain = std::min(minGain, gain);
      maxGain = std::max(maxGain, gain);
      nCheckedFrames++;
    }
  }
  GOAssert(nCheckedFrames > 100, "the tail must be audible");
  GOAssert(
    maxGain - minGain > 0.05f, "the gain over the tail must not be constant");
}

void GOTestSoundOrganEngine::run() {
  GO_RUN_TEST(TestPlayingSamplerFollowsProviderChanges())
  GO_RUN_TEST(TestSingleOutputLifecycle())
  GO_RUN_TEST(TestTwoOutputsLifecycle())
  GO_RUN_TEST(TestTwoGroupsTwoOutputsLifecycle())
  GO_RUN_TEST(TestSetUsedTransitions())
  GO_RUN_TEST(TestBuildStopCyclesAsyncCallbacksXrun())
  GO_RUN_TEST(TestMultipleConfigsAsyncCallbacks())
  GO_RUN_TEST(TestDisconnectWithXrunDeadlock())
  GO_RUN_TEST(TestReconnectAfterMidPeriodDisconnect())
  GO_RUN_TEST(TestStopStartResumePreservesSamplers())
  GO_RUN_TEST(TestDestroyRebuildReclaimsAndResizesPool())
  GO_RUN_TEST(TestAudioGroupRoutingChangeIsEmpty())
  GO_RUN_TEST(TestHasSoundRoutingFor())
  GO_RUN_TEST(TestPrepareAndCommitSoundRoutingFor())
  GO_RUN_TEST(TestPrepareAndCommitTremulantWaveForms())
  GO_RUN_TEST(TestTremulantKeepsPhaseAcrossCommit())
  GO_RUN_TEST(TestSamplerAudioReachesPlanarOutput())
  GO_RUN_TEST(TestChainReflectsWindchestEnclosures())
  GO_RUN_TEST(TestChainHoldsTremulantProcessors())
  GO_RUN_TEST(TestWindchestAmplitudeExcludesTremulant())
  GO_RUN_TEST(TestReleaseTailIsAmplitudeModulated())
}
