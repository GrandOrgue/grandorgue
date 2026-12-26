/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDORGANENGINE_H
#define GOTESTSOUNDORGANENGINE_H

#include <vector>

#include "GOTestSoundOrganEngineBase.h"

/*
 * Tests for GOSoundOrganEngine using direct ProcessAudioCallback calls,
 * without GOSoundCallbackConnector. SetUsed is managed manually.
 */
class GOTestSoundOrganEngine : public GOTestSoundOrganEngineBase {
private:
  static const std::string TEST_NAME;

  /* BuildAndStartEngine + SetUsed(true) + SetStreaming(true). */
  GOSoundOrganEngine &BuildStartAndConnectEngine(
    unsigned nAudioGroups, unsigned nAuxThreads, unsigned nOutputs);

  /* SetStreaming(false) + SetUsed(false) + StopAndDestroyEngine. */
  void DisconnectStopAndDestroyEngine();

  /* Build→SetUsed→SetStreaming→PAC×5→SetStreaming(false)→SetUsed(false)→Stop.
   */
  void TestSingleOutputLifecycle();

  /* 5 periods of PAC(0)+PAC(1); checks didAdvance per output. */
  void TestTwoOutputsLifecycleWith(unsigned nAudioGroups);
  void TestTwoOutputsLifecycle();
  void TestTwoGroupsTwoOutputsLifecycle();

  /* 3 cycles of WORKING↔USED; checks IsWorking&&!IsUsed at each step. */
  void TestSetUsedTransitions();

  /*
   * 100 build/stop cycles; 2 threads both call PAC(0) concurrently (xrun).
   * Threads start after SetUsed(true) and stop before SetUsed(false).
   */
  void TestBuildStopCyclesAsyncCallbacksXrun();

  /*
   * 100 cycles over 8 engine configurations; one thread per output calls
   * PAC(outputI) for N_PERIODS iterations.
   */
  void TestMultipleConfigsAsyncCallbacks();

  /*
   * Verifies that SetStreaming(false) unblocks PAC(0) blocked at [W1] during
   * a simulated disconnect: with 2 outputs, an xrun on output 0 causes PAC(0)
   * to block at [W1]; SetStreaming(false) broadcasts [W1], PAC(0) exits early,
   * and the 1-second disconnect wait completes without timeout.
   */
  void TestDisconnectWithXrunDeadlock();

  /*
   * Verifies that SetStreaming(true) resets the per-period counters
   * (m_NCallbacksEntered, m_NCallbacksFinished): with 3 outputs, the first
   * streaming session processes only outputs 0 and 1 (incomplete period),
   * leaving the counters dirty. Without the reset, the second session
   * deadlocks because the dirty counters cause output 0 alone to advance
   * the period, leaving outputs 1 and 2 with wasProcessedInCurrentPeriod=true
   * and no callback to reset them.
   */
  void TestReconnectAfterMidPeriodDisconnect();

  /*
   * StopEngine() must not touch the sampler pool: a sample started before
   * Stop is still checked out (GetUsedSamplerCount() unchanged) and can
   * still be mixed after the following StartEngine() resumes.
   */
  void TestStopStartResumePreservesSamplers();

  /*
   * DestroyEngine() itself does not touch the pool - GetUsedSamplerCount()
   * stays at whatever it was before Destroy; reclaiming (GetUsedSamplerCount()
   * back to 0) happens on the following BuildEngine(). A polyphony limit
   * lowered after Destroy still takes effect on that next BuildEngine(),
   * since the pool's shrink-on-return happens there rather than in
   * DestroyEngine().
   */
  void TestDestroyRebuildReclaimsAndResizesPool();

  /* AudioGroupRoutingChange::IsEmpty() is true default-constructed, false
   * once PrepareSoundRoutingFor() actually builds a task. */
  void TestAudioGroupRoutingChangeIsEmpty();

  /*
   * HasSoundRoutingFor() is false for a pair with no task and true once
   * PrepareSoundRoutingFor() has built its grid cells - even before
   * CommitSoundRoutingFor() registers them with the scheduler, since Has()
   * only reflects grid population.
   */
  void TestHasSoundRoutingFor();

  /*
   * PrepareSoundRoutingFor() for a pair with no existing cell builds it
   * (and its detached-release cell) without touching the scheduler or any
   * GOSoundGroupTask while the engine keeps running; CommitSoundRoutingFor()
   * under a suspend/resume then makes the pair actually usable - a sample
   * started on it afterwards does not hit GetWindchestGroupTask()'s
   * assert(pTask). A second PrepareSoundRoutingFor() for the same pair,
   * even without an intervening Commit, does not try to build again (the
   * grid cell built by the first call already makes Has() true).
   */
  void TestPrepareAndCommitSoundRoutingFor();

  /*
   * BuildEngine() gives every Synth tremulant task its wave form and no form
   * to a Wave one. PrepareTremulantWaveForms() builds the new forms from the
   * current parameters without touching the installed ones;
   * CommitTremulantWaveForms() under a suspend/resume installs them and leaves
   * the replaced forms in the change. An empty change changes nothing.
   */
  void TestPrepareAndCommitTremulantWaveForms();

  /*
   * An engaged tremulant whose start ramp is over is committed a wave form of
   * another period under a suspend/resume: it keeps the fraction of the loop
   * it was at (the same phase) and goes on modulating the amplitude.
   */
  void TestTremulantKeepsPhaseAcrossCommit();

  /*
   * Starts a real sine sample (GOSoundSineProviderTestImpl) and checks that
   * non-silent audio reaches the final planar output buffer after a few
   * periods - a content-level canary for the windchest-group merge
   * (DeinterleaveFrom()/AddDeinterleavedFrom(), Stage 3's planar rewrite):
   * a channel/frame transpose bug there would very likely silence the
   * output, which none of the round-state-only checks elsewhere in this
   * suite would catch. Single-threaded (nAuxThreads=0) on purpose: mixing
   * direct/synchronous ProcessAudioCallback() calls with a live aux
   * scheduler thread is exercised only by the dedicated async-callback
   * tests, which drive every output from its own thread - not by a single
   * calling thread looping alone, which deadlocked when tried here.
   */
  void TestSamplerAudioReachesPlanarOutput();

  /*
   * BuildEngine() fills each windchest's chain from its own enclosures:
   * a windchest with no enclosures gets an empty chain, and a windchest
   * with N enclosures gets N GOSoundShelfFilterProcessor/
   * GOSoundEnclosureShelfMapper pairs - one per enclosure, regardless of
   * configured attenuation or position (issue #717).
   */
  void TestChainReflectsWindchestEnclosures();

  /*
   * Starts a sample, runs N periods and, at the given period, changes the
   * gain and the tuning of the sample's provider while the sample is playing.
   * Builds, runs and destroys its own engine. The windchest must already be
   * added to the controller.
   * @param changePeriodI  the period before which the provider is changed
   * @param newGain  the new provider gain
   * @param newTuningCent  the new provider tuning in cents
   * @return the energy (the sum of squares) of the first output channel of
   *   every period
   */
  std::vector<float> RunLiveChangeScenario(
    unsigned changePeriodI, float newGain, float newTuningCent);

  /*
   * A change of the gain or the tuning of the provider of a playing sample is
   * heard without restriking the key: the output is identical to an unchanged
   * run before the change, a no-op change does not alter the output at all, a
   * gain change scales the energy by the squared ratio after the smoothing
   * ramp, and a tuning change alters the output.
   */
  void TestPlayingSamplerFollowsProviderChanges();

  /**
   * BuildEngine() puts one GOSoundVibratoProcessor and then one
   * GOSoundTremulantAmpProcessor (each with its mapper) per non-Wave tremulant
   * of a windchest into its chain, before the shelf filters of its
   * enclosures; a Wave tremulant gets none, so a windchest with two Synth
   * tremulants and a Wave one gets two such pairs in a row (issue #709).
   */
  void TestChainHoldsTremulantProcessors();

  /**
   * The amplitude of a windchest task is the engine amplitude times the
   * amplitude of the windchest model only: the amplitude modulation of its
   * tremulants is applied by the chain, per frame, not here (issue #709). The
   * tremulant is engaged and really modulates, so a multiplication by it in
   * the task would show.
   */
  void TestWindchestAmplitudeExcludesTremulant();

  /** The period of RunReleaseTailScenario() in which the sample is released */
  static constexpr unsigned RELEASE_PERIOD_I = 20;

  /** The output of RunReleaseTailScenario() */
  struct ReleaseTailResult {
    /** The first output channel of all the periods */
    std::vector<float> output;
    /**
     * The amplitude gain of the tremulant for every frame of output; 1.0
     * where it is not modulated
     */
    std::vector<float> gains;
  };

  /**
   * Starts a sample on the windchest, releases it after a few periods and
   * records the output of all the periods with the gains of the tremulant.
   * Builds, runs and destroys its own engine. The windchest and the tremulant
   * must already be added to the controller.
   *
   * @param windchestN the number of the windchest of the sample
   * @param tremulantI the index of the tremulant of that windchest
   * @param isEngaged whether the tremulant is switched on
   */
  ReleaseTailResult RunReleaseTailScenario(
    unsigned windchestN, unsigned tremulantI, bool isEngaged);

  /**
   * A release tail is modulated in amplitude by the tremulants of its
   * windchest, as it is modulated in pitch: after the release the output with
   * an engaged amplitude-only tremulant equals the output without it times the
   * gain of the tremulant, frame by frame, and the gain is not constant.
   */
  void TestReleaseTailIsAmplitudeModulated();

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTSOUNDORGANENGINE_H */
