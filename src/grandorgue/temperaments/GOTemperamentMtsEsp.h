/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTMTSESP_H
#define GOTEMPERAMENTMTSESP_H

#include <memory>

#include "GOTemperamentLive.h"

/**
 * A temperament that follows an MTS-ESP tuning master: a separate program or
 * plugin (ODDSound MTS-ESP), e.g. a tuning plugin in a DAW, that publishes the
 * tuning of all MIDI notes to every MTS-ESP client in the system, GrandOrgue
 * being one of them.
 *
 * The offset of a pipe is the master's retuning of the pipe's MIDI note number
 * from the equal temperament. Without a master it is 0 for every note, so the
 * organ plays in the equal temperament at A = 440 Hz. The offsets change
 * whenever the master changes its tuning, so the temperament is live. Its
 * status tells whether a master is running and the name of its scale.
 *
 * The temperament reads the master through a Source: the MTS-ESP library by
 * default, a fake one in the tests.
 */
class GOTemperamentMtsEsp : public GOTemperamentLive {
  // tests the shortening of scale names
  friend class GOTestTemperament;

public:
  /**
   * The highest MIDI note number an MTS-ESP master gives a tuning for: the
   * MTS-ESP client takes a 7-bit MIDI note number. A higher note number gets
   * the offset of a lower one, see GOTemperamentLive::Snapshot::GetOffset()
   */
  static constexpr unsigned MAX_NOTE_NUMBER = 127;

  /**
   * The longest word of the master's scale name shown in the status: the
   * temperament label wraps at spaces only, so a longer word would overflow it
   */
  static constexpr unsigned MAX_WORD_LENGTH = 18;

  /**
   * The largest offset in cents, up or down, taken from a master: four octaves,
   * enough for the outer notes of a microtonal keyboard mapping. A much larger
   * one would give a playback rate that the resampler does not support
   */
  static constexpr float MAX_OFFSET_CENTS = 4800.0f;

  /**
   * Where the temperament reads the master from. The methods are not const
   * because the source of the MTS-ESP library registers its client when it
   * first reads
   */
  class Source {
  public:
    virtual ~Source() {}

    /**
     * Gives the master's retuning of a note from the equal temperament
     * @param noteNumber the MIDI note number, 0-MAX_NOTE_NUMBER
     * @return the retuning in semitones
     */
    virtual double GetRetuning(unsigned noteNumber) = 0;

    /**
     * Tells whether a master is running, i.e. registered in the MTS-ESP
     * library
     * @return true if a master is running
     */
    virtual bool IsMasterRunning() = 0;

    /**
     * Gives the name of the master's scale
     * @return the name, empty if the master has none
     */
    virtual wxString GetScaleName() = 0;
  };

private:
  /** The source the temperament reads the master from */
  std::unique_ptr<Source> o_source;

  /**
   * Shortens every word of the name longer than MAX_WORD_LENGTH to that
   * length, ending it with "..."
   * @param name the scale name of the master
   * @return the name with the long words shortened
   */
  static wxString shortenLongWords(const wxString &name);

public:
  /**
   * Creates the temperament reading the MTS-ESP master of this process
   */
  GOTemperamentMtsEsp();

  /**
   * Creates the temperament reading the given source (for tests)
   * @param oSource the source to read the master from
   */
  explicit GOTemperamentMtsEsp(std::unique_ptr<Source> oSource);

  /**
   * Reads the master's current retuning of every note it gives a tuning for. A
   * retuning that is not a finite number gives the offset 0, and an offset is
   * limited to MAX_OFFSET_CENTS up and down
   * @param outOffsets receives the offsets in cents from the equal
   *   temperament, one per note 0-MAX_NOTE_NUMBER
   */
  void FetchLiveOffsets(std::vector<float> &outOffsets) const override;

  /**
   * The organ sounds at the pitch the master gives, so the windchest pitch
   * corrections, which include the organ-wide ones, do not apply
   * @return false, as the master sets the pitch of the whole organ
   */
  bool ShouldApplyWindchestPitchCorrections() const override { return false; }

  /**
   * The status shows the name of the master's scale, "connected" if a running
   * master has none, or "no master". The words of the name longer than
   * MAX_WORD_LENGTH are shortened
   * @return the status text
   */
  wxString GetStatus() const override;
};

#endif /* GOTEMPERAMENTMTSESP_H */
