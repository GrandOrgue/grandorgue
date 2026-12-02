/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDAMPMODULATION_H
#define GOSOUNDAMPMODULATION_H

#include <cassert>
#include <cstdint>

#include "sound/buffer/GOSoundBufferPlanarMutable.h"

/**
 * The amplitude modulation kernel: multiplies a signal by per-frame gains
 * stored as uint16_t units, where UNIT_AMP is the gain 1.0 (range 0 ..
 * 65535 / UNIT_AMP = 3.99994). Stateless. It owns the unit as
 * GOSoundResample owns UPSAMPLE_FACTOR for the pitch rates: everyone who
 * writes or reads such gains (the tremulant wave form and task, the
 * GOSoundTremulantAmpProcessor) takes it from here.
 */
class GOSoundAmpModulation {
public:
  /** The gain 1.0 in the units of a gain chunk */
  static constexpr unsigned UNIT_AMP = 16384;
  /** UNIT_AMP as a float, for the conversions */
  static constexpr float UNIT_AMP_F = UNIT_AMP;

  /**
   * Multiplies every channel of the buffer by the same per-frame gains, in
   * place. The loop is inline so that the callers vectorise it.
   *
   * @param pGains ioBuffer.GetNFrames() gains in units (UNIT_AMP = 1.0); not
   *   nullptr
   * @param ioBuffer in: the signal; out: the signal multiplied by the gains
   */
  static inline void applyGains(
    const uint16_t *pGains, GOSoundBufferPlanarMutable &ioBuffer) {
    assert(pGains);

    const unsigned nFrames = ioBuffer.GetNFrames();

    for (unsigned nChannels = ioBuffer.GetNChannels(), channelI = 0;
         channelI < nChannels;
         ++channelI) {
      float *pData = ioBuffer.GetChannelBuffer(channelI).GetData();
      const uint16_t *pGain = pGains;

      for (unsigned nFramesLeft = nFrames; nFramesLeft > 0; --nFramesLeft)
        *pData++ *= (float)*pGain++ / UNIT_AMP_F;
    }
  }
};

#endif /* GOSOUNDAMPMODULATION_H */
