/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDTREMULANTWAVEFORM_H
#define GOSOUNDTREMULANTWAVEFORM_H

#include <cstdint>

#include "model/GOTremulant.h"
#include "sound/buffer/GOSoundTypedBufferLoopMonoManaged.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"
#include "sound/dsp-kernels/GOSoundLinearFaderCore.h"
#include "sound/effects/GOSoundVibratoPitchRateCurve.h"

/**
 * The wave form of a tremulant: everything that is built from a
 * GOTremulant::Description and replaced as a whole when the parameters
 * change. Built on the control thread (by the constructor), then installed by
 * GOSoundTremulantTask::SwapWaveForm(); the audio thread only reads it. It
 * holds no cursor and no round state, those belong to the task.
 *
 * It is a class of its own and not nested in GOSoundTremulantTask because a
 * nested class cannot be forward-declared, and GOSoundOrganEngine.h has to
 * name it (in TremulantWaveFormChange) without including the task.
 */
class GOSoundTremulantWaveForm {
private:
  // the length of the loops in frames: one period
  const unsigned m_NLoopFrames;
  // the amplitude multiplier per frame, in units:
  // GOSoundAmpModulation::UNIT_AMP is the gain 1.0; not built without AM
  GOSoundTypedBufferLoopMonoManaged<uint16_t> m_AmpUnits;
  // the pitch rates per frame, in resampler units; not built without PM
  GOSoundVibratoPitchRateCurve m_PitchRateCurve;
  // the depth ramps; they have no frames if the time is 0 (instant)
  const GOSoundLinearFaderCore::UnitRamp m_StartRamp;
  const GOSoundLinearFaderCore::UnitRamp m_StopRamp;

public:
  /**
   * Builds the wave form from the description. Allocates memory, so call it on
   * the control thread only.
   *
   * @param desc the rendered period; desc.nPeriodFrames is positive, and
   *   desc.ampDeviation and desc.pitchDeviation are each either empty (no such
   *   modulation: the loop or the curve is not built) or desc.nPeriodFrames
   *   long
   * @param nChunkFrames the longest chunk a reader takes from the loop at
   *   once: the frames per audio period; the loop and the curve get the tail
   *   for it
   */
  GOSoundTremulantWaveForm(
    const GOTremulant::Description &desc, unsigned nChunkFrames);

  /** @return the number of frames of the loops: the period */
  unsigned GetNLoopFrames() const { return m_NLoopFrames; }

  /** @return the amplitude loop in units; IsValid() is false without AM */
  const GOSoundTypedBufferLoopMonoManaged<uint16_t> &GetAmpUnits() const {
    return m_AmpUnits;
  }

  /** @return true if the wave form modulates the amplitude */
  bool HasAmplitude() const { return m_AmpUnits.IsValid(); }

  /** @return true if the wave form modulates the pitch */
  bool HasPitch() const { return m_PitchRateCurve.IsValid(); }

  /** @return the pitch rates; IsValid() is false without PM */
  const GOSoundVibratoPitchRateCurve &GetPitchRateCurve() const {
    return m_PitchRateCurve;
  }

  /**
   * @param isRising true: the ramp of engaging (0 -> 1 over the start time),
   *   false: the ramp of disengaging (1 -> 0 over the stop time)
   * @return the depth ramp; it has no frames if the time is 0 (instant)
   */
  const GOSoundLinearFaderCore::UnitRamp &GetRamp(bool isRising) const {
    return isRising ? m_StartRamp : m_StopRamp;
  }
};

#endif /* GOSOUNDTREMULANTWAVEFORM_H */
