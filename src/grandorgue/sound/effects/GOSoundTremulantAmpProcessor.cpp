/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSoundTremulantAmpProcessor.h"

#include <cassert>

#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"

void GOSoundTremulantAmpProcessor::EnsureSetup(
  unsigned nChannels, unsigned nFrames, unsigned sampleRate) {
  m_NFramesPerPeriod = nFrames;
  p_AmpChunk = nullptr;
}

std::unique_ptr<GOSoundProcessorStatelessState> GOSoundTremulantAmpProcessor::
  CreateTypedState() const {
  assert(
    m_NFramesPerPeriod > 0
    && "EnsureSetup() must be called before CreateState()");

  return std::make_unique<GOSoundProcessorStatelessState>();
}

void GOSoundTremulantAmpProcessor::Process(
  GOSoundProcessorStatelessState &state,
  GOSoundBufferPlanarMutable &buffer) const {
  if (p_AmpChunk) {
    // The chain guarantees the format of the last EnsureSetup()
    assert(buffer.GetNFrames() == m_NFramesPerPeriod);
    GOSoundAmpModulation::applyGains(p_AmpChunk, buffer);
  }
}
