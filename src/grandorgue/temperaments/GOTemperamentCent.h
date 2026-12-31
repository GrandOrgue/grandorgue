/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTCENT_H
#define GOTEMPERAMENTCENT_H

#include "sound/dsp-kernels/GOSoundConversions.h"

#include "GOTemperament.h"

class GOTemperamentCent : public GOTemperament {
protected:
  float m_Tuning[GOSoundConversions::N_NOTES_PER_OCTAVE];

public:
  GOTemperamentCent(
    wxString name,
    float i1,
    float i2,
    float i3,
    float i4,
    float i5,
    float i6,
    float i7,
    float i8,
    float i9,
    float i10,
    float i11,
    float i12);
  GOTemperamentCent(
    wxString name,
    wxString group,
    float i1,
    float i2,
    float i3,
    float i4,
    float i5,
    float i6,
    float i7,
    float i8,
    float i9,
    float i10,
    float i11,
    float i12);
  GOTemperamentCent(
    wxString name, wxString title, wxString group, wxString groupTitle);

  /**
   * Returns the offset of the note's pitch class from the table: unlike a
   * temperament in general, a cent temperament gives all the octaves of a
   * note the same offset
   * @param noteNumber the MIDI note number of the pipe
   * @return the offset in cents
   */
  float GetOffset(unsigned noteNumber) const override {
    return m_Tuning[noteNumber % GOSoundConversions::N_NOTES_PER_OCTAVE];
  }
};

#endif
