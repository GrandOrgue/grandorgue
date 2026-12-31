/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTLIVE_H
#define GOTEMPERAMENTLIVE_H

#include <vector>

#include <wx/string.h>

#include "GOTemperament.h"

/**
 * The description of a live temperament: its offsets come from an external
 * tuning source and may change while it is selected. It reaches the pipes
 * only through its Snapshot, which a GOTemperamentFollower keeps up to date
 */
class GOTemperamentLive : public GOTemperament {
public:
  /**
   * An updatable snapshot of the last offsets of a followed live temperament:
   * answers as its description does, but with the offsets taken at the last
   * update
   */
  class Snapshot : public GOTemperament {
    /** The description of the temperament that the snapshot is taken of */
    const GOTemperamentLive &r_TemperamentDescription;

    /** The offsets of the live notes taken at the last update, in cents */
    std::vector<float> m_LiveOffsets;

  public:
    /**
     * Creates an empty snapshot that takes the name, the title, the group and
     * the original-based flag of the description
     * @param temperamentDescription the description of the live temperament,
     *   which must outlive the snapshot
     */
    explicit Snapshot(const GOTemperamentLive &temperamentDescription);

    /** @return the description of the temperament of the snapshot */
    const GOTemperamentLive &GetTemperamentDescription() const {
      return r_TemperamentDescription;
    }

    /**
     * Takes the new offsets of the live notes if any of them differs from the
     * snapshot. The vectors are swapped, so nothing is allocated and the caller
     * may reuse the parameter as the buffer of the next fetch
     * @param ioNewLiveOffsets the offsets of the live notes just fetched, in
     *   cents; receives the old ones if the new ones are taken
     * @return true if the snapshot has changed
     */
    bool UpdateSnapshot(std::vector<float> &ioNewLiveOffsets);

    /**
     * The offset of a note at the last update; a note above the live ones has
     * the offset of the live note of its pitch class in the last live octave
     * @param noteNumber the MIDI note number of a pipe
     * @return the offset in cents from the equal temperament
     */
    float GetOffset(unsigned noteNumber) const override;

    /** @return the flag of the description */
    bool ShouldApplyWindchestPitchCorrections() const override {
      return r_TemperamentDescription.ShouldApplyWindchestPitchCorrections();
    }

    /** @return the current status of the description */
    wxString GetStatus() const override {
      return r_TemperamentDescription.GetStatus();
    }
  };

  /** Creates the description as a GOTemperament is created */
  using GOTemperament::GOTemperament;

  /**
   * Reads the current offsets of the live notes from the source. The live
   * notes are the first ones from note number 0 and cover at least one octave
   * @param outOffsets receives the offsets in cents from the equal
   *   temperament, one per live note
   */
  virtual void FetchLiveOffsets(std::vector<float> &outOffsets) const = 0;
};

#endif /* GOTEMPERAMENTLIVE_H */
