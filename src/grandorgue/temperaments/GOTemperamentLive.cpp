/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTemperamentLive.h"

#include <cassert>

#include "sound/dsp-kernels/GOSoundConversions.h"

GOTemperamentLive::Snapshot::Snapshot(
  const GOTemperamentLive &temperamentDescription)
  : GOTemperament(
    temperamentDescription.GetName(),
    temperamentDescription.GetTitle(),
    temperamentDescription.GetGroup(),
    temperamentDescription.GetGroupTitle(),
    temperamentDescription.IsTemperamentOriginalBased()),
    r_TemperamentDescription(temperamentDescription) {}

bool GOTemperamentLive::Snapshot::UpdateSnapshot(
  std::vector<float> &ioNewLiveOffsets) {
  // the live notes cover at least one octave
  assert(ioNewLiveOffsets.size() >= GOSoundConversions::N_NOTES_PER_OCTAVE);

  const bool isChanged = ioNewLiveOffsets != m_LiveOffsets;

  if (isChanged)
    m_LiveOffsets.swap(ioNewLiveOffsets);
  return isChanged;
}

float GOTemperamentLive::Snapshot::GetOffset(unsigned noteNumber) const {
  const unsigned nLiveNotes = m_LiveOffsets.size();

  // the live notes cover at least one octave
  assert(nLiveNotes >= GOSoundConversions::N_NOTES_PER_OCTAVE);

  const unsigned firstFoldedNote
    = nLiveNotes - GOSoundConversions::N_NOTES_PER_OCTAVE;

  // a note above the live ones is folded by octaves into the last live octave
  const unsigned foldedNoteI = firstFoldedNote
    + (noteNumber - firstFoldedNote) % GOSoundConversions::N_NOTES_PER_OCTAVE;

  return m_LiveOffsets[noteNumber < nLiveNotes ? noteNumber : foldedNoteI];
}
