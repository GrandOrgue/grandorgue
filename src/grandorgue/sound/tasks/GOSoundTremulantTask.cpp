/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2027 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSoundTremulantTask.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

#include "model/GOTremulant.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"
#include "sound/dsp-kernels/GOSoundLinearFaderCore.h"
#include "sound/dsp-kernels/GOSoundResample.h"

#include "GOSoundTremulantWaveForm.h"

using UnitRamp = GOSoundLinearFaderCore::UnitRamp;
using ChunkDescription = GOSoundVibratoPitchRateCurve::ChunkDescription;

/**
 * The advance of a cursor over the first frameI frames of a depth ramp, in
 * whole frames.
 */
static int64_t ramp_advance_at(const UnitRamp &ramp, unsigned frameI) {
  return std::llround(ramp.GetGainSumBefore(frameI));
}

/**
 * Fills the pitch rates and the amplitude gains of a round while the depth is
 * changing: UNIT + g * (rate - UNIT) and UNIT_AMP + g * (gain - UNIT_AMP) per
 * frame, where the rate and the gain are read from the loops at the cursor
 * position of that frame. Each is filled only if the wave form has it.
 *
 * @param waveForm the wave form with the loops
 * @param roundStartPos the position of the cursor at the start of the round
 * @param ramp the depth ramp
 * @param roundStartRampFrameI the position in the ramp at the start of the
 *   round
 * @param advanceBeforeRound ramp_advance_at(ramp, roundStartRampFrameI)
 * @param nFrames the frames per audio period
 * @param outRates nFrames items to fill; not touched without pitch
 * @param outAmps nFrames items to fill; not touched without amplitude
 * @return the sum of the filled rates, 0 without pitch (the caller builds the
 *   ChunkDescription itself)
 */
static unsigned fill_ramp_chunks(
  const GOSoundTremulantWaveForm &waveForm,
  const GOSoundBufferLoopBase::LoopPosition &roundStartPos,
  const UnitRamp &ramp,
  unsigned roundStartRampFrameI,
  int64_t advanceBeforeRound,
  unsigned nFrames,
  uint16_t *outRates,
  uint16_t *outAmps) {
  constexpr int UNIT = GOSoundResample::UPSAMPLE_FACTOR;
  constexpr int UNIT_AMP = GOSoundAmpModulation::UNIT_AMP;
  /* The loop pointers follow the cursor: it moves at most one frame per
   * frame, so they stay inside the chunk that starts at roundStartPos */
  const uint16_t *pLoopRate = waveForm.HasPitch()
    ? waveForm.GetPitchRateCurve().GetChunk(roundStartPos)
    : nullptr;
  const uint16_t *pLoopAmp = waveForm.HasAmplitude()
    ? waveForm.GetAmpUnits().GetChunk(roundStartPos)
    : nullptr;
  uint16_t *pOutRate = outRates;
  uint16_t *pOutAmp = outAmps;
  // The cursor advance that the loop pointers stand at
  int64_t advance = advanceBeforeRound;
  unsigned rampFrameI = roundStartRampFrameI;
  unsigned nTotalUnits = 0;

  for (unsigned nFramesLeft = nFrames; nFramesLeft > 0;
       --nFramesLeft, ++rampFrameI) {
    const int64_t newAdvance = ramp_advance_at(ramp, rampFrameI);
    const unsigned nStepFrames = (unsigned)(newAdvance - advance);
    const float gain = ramp.GetGainAt(rampFrameI);

    assert(newAdvance >= advance && nStepFrames <= 1);
    advance = newAdvance;
    if (pLoopRate) {
      pLoopRate += nStepFrames;

      const unsigned rate
        = (unsigned)std::lround(UNIT + gain * ((int)*pLoopRate - UNIT));

      *pOutRate++ = rate;
      nTotalUnits += rate;
    }
    if (pLoopAmp) {
      pLoopAmp += nStepFrames;
      *pOutAmp++
        = (uint16_t)std::lround(UNIT_AMP + gain * ((int)*pLoopAmp - UNIT_AMP));
    }
  }
  return nTotalUnits;
}

GOSoundTremulantTask::GOSoundTremulantTask(
  GOTremulant &tremulant, unsigned nFramesPerBuffer, unsigned sampleRate)
  : GOSoundTaskBase(PRIORITY_TREMULANT, false),
    r_tremulant(tremulant),
    m_NFramesPerBuffer(nFramesPerBuffer),
    m_SampleRate(sampleRate),
    m_WasTremulantEngaged(false),
    m_RampFrameI(0),
    m_PitchChunk{nullptr, 0, 0},
    p_AmpChunk(nullptr),
    m_LastAmp(GOSoundAmpModulation::UNIT_AMP),
    m_IsAmpStepPending(false),
    /* Always for a Synth tremulant, see the member; a Wave tremulant never gets
     * a wave form (BuildWaveForm() gives nullptr), so never needs the buffers
     */
    o_RampRates(
      tremulant.GetTremulantType() != GOTremulant::WAVE
        ? std::make_unique_for_overwrite<uint16_t[]>(nFramesPerBuffer)
        : nullptr),
    o_RampAmp(
      tremulant.GetTremulantType() != GOTremulant::WAVE
        ? std::make_unique_for_overwrite<uint16_t[]>(nFramesPerBuffer)
        : nullptr) {}

GOSoundTremulantTask::~GOSoundTremulantTask() = default;

std::unique_ptr<GOSoundTremulantWaveForm> GOSoundTremulantTask::BuildWaveForm()
  const {
  std::unique_ptr<GOSoundTremulantWaveForm> oWaveForm;

  if (r_tremulant.GetTremulantType() != GOTremulant::WAVE) {
    const GOTremulant::Description desc = r_tremulant.Render(m_SampleRate);

    oWaveForm
      = std::make_unique<GOSoundTremulantWaveForm>(desc, m_NFramesPerBuffer);
  }
  return oWaveForm;
}

void GOSoundTremulantTask::SwapWaveForm(
  std::unique_ptr<GOSoundTremulantWaveForm> &ioWaveForm) {
  std::swap(o_WaveForm, ioWaveForm);
  // They pointed into the loops of the old wave form
  m_PitchChunk = {nullptr, 0, 0};
  p_AmpChunk = nullptr;

  // Without an old wave form there was no gain to continue
  if (ioWaveForm)
    m_IsAmpStepPending = true;
  if (o_WaveForm) {
    const GOSoundTremulantWaveForm &newWaveForm = *o_WaveForm;
    const unsigned nLoopFrames = newWaveForm.GetNLoopFrames();

    /* Keep the fraction of the loop. A position that was never valid (there
     * was no wave form before) starts at 0 */
    if (m_position.GetNFrames() != nLoopFrames)
      m_position = GOSoundBufferLoopBase::LoopPosition(m_position, nLoopFrames);
    /* Keep the depth: the ramp of the same direction may have another length
     * now. With no old form the task has been idle: the falling ramp is over */
    m_RampFrameI = ioWaveForm ? GOSoundLinearFaderCore::mapFrameOffsetOrJump(
                     ioWaveForm->GetRamp(m_WasTremulantEngaged),
                     m_RampFrameI,
                     newWaveForm.GetRamp(m_WasTremulantEngaged))
                              : newWaveForm.GetRamp(false).GetNRampFrames();
    /* The new falling ramp is already over (an instant stop or a shorter stop
     * time): the tremulant is stopped now, so the next engagement must start
     * from the loop start, as DoRun() does when a falling ramp ends */
    if (
      !m_WasTremulantEngaged
      && newWaveForm.GetRamp(false).IsOverAt(m_RampFrameI))
      m_position.Reset();
  } else {
    // A Wave tremulant: nothing to play
    m_position = GOSoundBufferLoopBase::LoopPosition();
    m_RampFrameI = 0;
  }
}

void GOSoundTremulantTask::EnsureDone() {
  if (!IsDone())
    Run();
}

const uint16_t *GOSoundTremulantTask::GetAmpChunk() const {
  assert(IsDone());
  return p_AmpChunk;
}

const ChunkDescription &GOSoundTremulantTask::GetPitchRateChunk() const {
  assert(IsDone());
  return m_PitchChunk;
}

void GOSoundTremulantTask::SmoothAmpStep() {
  constexpr int UNIT_AMP = GOSoundAmpModulation::UNIT_AMP;

  // Without a chunk after the gain 1 there is nothing to smooth
  if (m_IsAmpStepPending && (p_AmpChunk || m_LastAmp != UNIT_AMP)) {
    const int lastAmp = m_LastAmp;
    const int nFrames = (int)m_NFramesPerBuffer;

    assert(o_RampAmp);

    // p_AmpChunk may be o_RampAmp itself: each item is read before written
    const uint16_t *pNewAmp = p_AmpChunk;
    uint16_t *pOutAmp = o_RampAmp.get();

    for (int frameN = 1; frameN <= nFrames; ++frameN) {
      const int newAmp = pNewAmp ? *pNewAmp++ : UNIT_AMP;

      *pOutAmp++ = (uint16_t)(lastAmp + (newAmp - lastAmp) * frameN / nFrames);
    }
    p_AmpChunk = o_RampAmp.get();
  }
  m_IsAmpStepPending = false;
  m_LastAmp = p_AmpChunk ? p_AmpChunk[m_NFramesPerBuffer - 1] : UNIT_AMP;
}

bool GOSoundTremulantTask::DoRun(GOSchedulerThread *pThread) {
  // No modulation unless a branch below sets it
  m_PitchChunk = {nullptr, 0, 0};
  p_AmpChunk = nullptr;
  if (o_WaveForm) {
    const GOSoundTremulantWaveForm &waveForm = *o_WaveForm;
    const bool isEngaged = r_tremulant.IsEngaged();
    const UnitRamp &ramp = waveForm.GetRamp(isEngaged);

    /* The engagement changed: go on with the ramp of the new direction from the
     * same depth */
    if (isEngaged != m_WasTremulantEngaged) {
      m_RampFrameI = GOSoundLinearFaderCore::mapFrameOffsetOrJump(
        waveForm.GetRamp(m_WasTremulantEngaged), m_RampFrameI, ramp);
      m_WasTremulantEngaged = isEngaged;

      // An instant ramp changes the depth at once
      if (!ramp.GetNRampFrames())
        m_IsAmpStepPending = true;
      // An instant stop: the falling ramp has no frames and is over at once
      if (!isEngaged && ramp.IsOverAt(m_RampFrameI))
        m_position.Reset();
    }

    // The depth is still changing: the ramp has not reached its end
    const bool isInRamp = !ramp.IsOverAt(m_RampFrameI);

    if (isEngaged || isInRamp) {
      // How far the cursor moves in this round, in frames of the loop
      unsigned nToNextRound;
      /* False if the falling ramp reaches its end in this round: the tremulant
       * stops and the cursor goes back to the loop start */
      bool isToContinue = true;

      if (isInRamp) {
        /* The cursor moves by the sum of the ramp gain over the frames passed.
         * The frames of the round have the positions in the ramp
         * [roundStartRampFrameI, roundEndRampFrameI) */
        const unsigned roundStartRampFrameI = m_RampFrameI;
        const unsigned roundEndRampFrameI
          = roundStartRampFrameI + m_NFramesPerBuffer;
        const int64_t advanceBeforeRound
          = ramp_advance_at(ramp, roundStartRampFrameI);
        const int64_t advanceAfterRound
          = ramp_advance_at(ramp, roundEndRampFrameI);

        // The ramp gain is never negative, so the cursor never goes back
        assert(advanceBeforeRound <= advanceAfterRound);

        nToNextRound = (unsigned)(advanceAfterRound - advanceBeforeRound);

        /* The pitch rates and the amplitude gains of the same frames; they
         * read m_position before it moves */
        const unsigned nRampRateUnits = fill_ramp_chunks(
          waveForm,
          m_position,
          ramp,
          roundStartRampFrameI,
          advanceBeforeRound,
          m_NFramesPerBuffer,
          o_RampRates.get(),
          o_RampAmp.get());

        if (waveForm.HasPitch())
          m_PitchChunk
            = {o_RampRates.get(), m_NFramesPerBuffer, nRampRateUnits};
        if (waveForm.HasAmplitude())
          p_AmpChunk = o_RampAmp.get();
        // Once the ramp is over, it is not moved nor read any more
        m_RampFrameI = std::min(roundEndRampFrameI, ramp.GetNRampFrames());
        isToContinue = isEngaged || !ramp.IsOverAt(m_RampFrameI);
      } else {
        // The full engagement: the cursor moves one frame per frame
        nToNextRound = m_NFramesPerBuffer;
        if (waveForm.HasPitch())
          m_PitchChunk
            = waveForm.GetPitchRateCurve().GetChunkDescription(m_position);
        if (waveForm.HasAmplitude())
          p_AmpChunk = waveForm.GetAmpUnits().GetChunk(m_position);
      }
      if (isToContinue)
        m_position.Advance(nToNextRound);
      else
        // The next engagement starts the loop from its beginning
        m_position.Reset();
    }
    // else: idle, nothing to do
  }
  SmoothAmpStep();
  return true;
}
