/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundTremulantAmpMapper.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"
#include "sound/effects/GOSoundTremulantAmpProcessor.h"
#include "sound/mappers/GOSoundTremulantAmpMapper.h"
#include "sound/processing/GOSoundProcessorStatelessState.h"

#include "../tasks/GOSoundTremulantTaskTestFixture.h"
#include "GOTestScope.h"

const std::string GOTestSoundTremulantAmpMapper::TEST_NAME
  = "GOTestSoundTremulantAmpMapper";

namespace {

// A real task with a wave form feeding a real amplitude processor through the
// mapper under test
struct MapperFixture {
  GOSoundTremulantTaskTestFixture taskFixture;
  GOSoundTremulantAmpProcessor processor;
  GOSoundTremulantAmpMapper mapper;

  MapperFixture() : mapper(taskFixture.task, processor) {
    processor.EnsureSetup(1, TASK_TEST_N_FRAMES, TASK_TEST_SAMPLE_RATE);
  }
};

} // namespace

// An impossible chunk: no task ever publishes it
static const uint16_t *const CANARY_CHUNK = (const uint16_t *)1;

/**
 * @return the largest difference of the gains of two neighbouring frames that
 *   the test loop (TASK_TEST_AMP_DEPTH * sin over TASK_TEST_N_LOOP frames) can
 *   have: its steepest step, 2 pi times the depth over the loop length, plus
 *   two units of the gains for their rounding
 */
static float max_loop_step() {
  return TASK_TEST_AMP_DEPTH * 2.0f * (float)std::numbers::pi / TASK_TEST_N_LOOP
    + 2.0f / GOSoundAmpModulation::UNIT_AMP_F;
}

void GOTestSoundTremulantAmpMapper::TestPassesChunk() {
  MapperFixture fixture;

  fixture.taskFixture.SetEngaged(true);
  fixture.taskFixture.RunRound();

  const uint16_t *pTaskChunk = fixture.taskFixture.task.GetAmpChunk();

  GOAssert(pTaskChunk, "the test task must publish gains");
  fixture.processor.p_AmpChunk = CANARY_CHUNK;
  fixture.mapper.EnsureParametersUpToDate();
  GOAssert(
    fixture.processor.p_AmpChunk == pTaskChunk,
    "the processor must get the chunk of the task");
}

void GOTestSoundTremulantAmpMapper::TestPassesBypassChunk() {
  {
    // A disengaged task publishes no gains
    MapperFixture disengaged;

    disengaged.taskFixture.RunRound();
    disengaged.processor.p_AmpChunk = CANARY_CHUNK;
    disengaged.mapper.EnsureParametersUpToDate();
    GOAssert(
      !disengaged.processor.p_AmpChunk,
      "a disengaged task must bypass the processor");
  }

  // An engaged task whose wave form has only the pitch modulation
  MapperFixture pitchOnly;
  GOTremulant::Description desc;

  desc.nPeriodFrames = TASK_TEST_N_LOOP;
  desc.pitchDeviation.assign(TASK_TEST_N_LOOP, 0.0f);
  desc.nStartFrames = TASK_TEST_N_START;
  desc.nStopFrames = TASK_TEST_N_STOP;
  pitchOnly.taskFixture.InstallWaveForm(
    std::make_unique<GOSoundTremulantWaveForm>(desc, TASK_TEST_N_FRAMES));
  pitchOnly.taskFixture.SetEngaged(true);
  pitchOnly.taskFixture.RunRound();
  pitchOnly.processor.p_AmpChunk = CANARY_CHUNK;
  pitchOnly.mapper.EnsureParametersUpToDate();
  GOAssert(
    !pitchOnly.processor.p_AmpChunk,
    "a wave form without amplitude modulation must bypass the processor");
}

void GOTestSoundTremulantAmpMapper::TestFollowsRounds() {
  MapperFixture fixture;
  const unsigned nRampRounds = TASK_TEST_N_START / TASK_TEST_N_FRAMES + 2;

  fixture.taskFixture.SetEngaged(true);

  // During the start ramp the chunk is in the buffer of the task and does not
  // move, so the ramp is run through first
  for (unsigned roundI = 0; roundI < nRampRounds; ++roundI)
    fixture.taskFixture.RunRound();
  fixture.mapper.EnsureParametersUpToDate();

  const uint16_t *pFirstChunk = fixture.processor.p_AmpChunk;

  fixture.taskFixture.RunRound();
  fixture.mapper.EnsureParametersUpToDate();
  GOAssert(
    fixture.processor.p_AmpChunk == fixture.taskFixture.task.GetAmpChunk(),
    "the processor must get the chunk of the second round");
  GOAssert(
    fixture.processor.p_AmpChunk != pFirstChunk,
    "the chunk must move from round to round");
}

void GOTestSoundTremulantAmpMapper::TestEndToEnd() {
  const unsigned nFrames = TASK_TEST_N_FRAMES;
  const unsigned nRampRounds = TASK_TEST_N_START / nFrames + 2;
  // Two loops, so that the steepest part and the seam of the loop are passed
  const unsigned nRounds = 2 * TASK_TEST_N_LOOP / nFrames;
  MapperFixture fixture;
  GOSoundProcessorStatelessState state;
  std::vector<float> data(nFrames);
  GOSoundBufferPlanarMutable buffer(data.data(), 1, nFrames);
  std::vector<float> outputs;

  fixture.taskFixture.SetEngaged(true);

  // The start ramp changes the depth, so it is run through first
  for (unsigned roundI = 0; roundI < nRampRounds; ++roundI)
    fixture.taskFixture.RunRound();
  for (unsigned roundI = 0; roundI < nRounds; ++roundI) {
    fixture.taskFixture.RunRound();
    fixture.mapper.EnsureParametersUpToDate();
    data.assign(nFrames, 1.0f);
    fixture.processor.Process(state, buffer);

    const uint16_t *pGain = fixture.taskFixture.task.GetAmpChunk();

    for (float output : data)
      GOAssert(
        output == (float)*pGain++ / GOSoundAmpModulation::UNIT_AMP_F,
        "the output of a frame must be the gain of the same frame");
    outputs.insert(outputs.end(), data.begin(), data.end());
  }

  /* The gains change from frame to frame, not from round to round: no step is
   * larger than the steepest step of the loop, also between the rounds */
  const float maxStep = max_loop_step();

  for (unsigned nSteps = outputs.size() - 1, stepI = 0; stepI < nSteps; ++stepI)
    GOAssert(
      std::fabs(outputs[stepI + 1] - outputs[stepI]) <= maxStep,
      "the gains must change smoothly, also between the rounds");
}

void GOTestSoundTremulantAmpMapper::run() {
  GO_RUN_TEST(TestPassesChunk())
  GO_RUN_TEST(TestPassesBypassChunk())
  GO_RUN_TEST(TestFollowsRounds())
  GO_RUN_TEST(TestEndToEnd())
}
