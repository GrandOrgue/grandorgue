/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDTREMULANTAMPPROCESSOR_H
#define GOSOUNDTREMULANTAMPPROCESSOR_H

#include <cstdint>
#include <memory>

#include "sound/processing/GOSoundProcessorStatelessState.h"
#include "sound/processing/GOSoundProcessorTyped.h"

class GOTestSoundTremulantAmpMapper;
class GOTestSoundTremulantAmpProcessor;

/**
 * Effect processor for a windchest's processing chain: multiplies the audio
 * by the per-frame gains of a chunk of a tremulant's amplitude loop - the
 * amplitude half of a synthesized tremulant (issue #709), the counterpart of
 * GOSoundVibratoProcessor. The maths is GOSoundAmpModulation::applyGains().
 *
 * Holds only the pointer to the chunk of the current audio period, set with
 * SetAmpChunk() before the chain runs; it has no DSP memory, so its state is
 * the empty GOSoundProcessorStatelessState. A null chunk (the tremulant is
 * idle or has no amplitude modulation) bypasses at zero cost.
 */
class GOSoundTremulantAmpProcessor
  : public GOSoundProcessorTyped<GOSoundProcessorStatelessState> {
  friend class GOTestSoundTremulantAmpMapper;    // reads the amp chunk
  friend class GOTestSoundTremulantAmpProcessor; // direct access for tests

private:
  /** The frames per audio period of the last EnsureSetup() */
  unsigned m_NFramesPerPeriod = 0;

  /**
   * The gains of the current audio period, one per frame, in units of
   * GOSoundAmpModulation::UNIT_AMP; nullptr means bypass. Not owned: it
   * points into a loop or a buffer of the one who sets it.
   */
  const uint16_t *p_AmpChunk = nullptr;

public:
  /**
   * Stores the period length and resets the chunk to bypass; its owner sets
   * it again with SetAmpChunk() in every audio period.
   */
  void EnsureSetup(
    unsigned nChannels, unsigned nFrames, unsigned sampleRate) override;

  /**
   * Sets the gains for the next Process() calls. Called in every audio
   * period before the chain runs. Not synchronised: it must not be called
   * concurrently with Process(). The gains must stay valid until the next
   * call.
   *
   * @param pAmpChunk m_NFramesPerPeriod gains, or nullptr to bypass
   */
  void SetAmpChunk(const uint16_t *pAmpChunk) { p_AmpChunk = pAmpChunk; }

protected:
  /** @return a new empty state; asserts that EnsureSetup() was called */
  std::unique_ptr<GOSoundProcessorStatelessState> CreateTypedState()
    const override;

  /** Multiplies the buffer by the chunk; does nothing without a chunk */
  void Process(
    GOSoundProcessorStatelessState &state,
    GOSoundBufferPlanarMutable &buffer) const override;
};

#endif /* GOSOUNDTREMULANTAMPPROCESSOR_H */
