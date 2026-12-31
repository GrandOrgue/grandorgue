/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTMTSESPSOURCE_H
#define GOTESTMTSESPSOURCE_H

#include <array>

#include "temperaments/GOTemperamentMtsEsp.h"

/**
 * A fake MTS-ESP master for the tests: it answers from the state that a test
 * sets. By default no master is running and the tuning is the equal
 * temperament
 */
class GOTestMtsEspSource : public GOTemperamentMtsEsp::Source {
public:
  /** The retunings of the notes in semitones, all 0 by default */
  std::array<double, GOTemperamentMtsEsp::MAX_NOTE_NUMBER + 1> m_retunings{};

  /**
   * Whether the fake master is running, as if it were registered in the
   * MTS-ESP library
   */
  bool m_IsMasterRunning = false;

  /** The name of the fake master's scale, empty by default */
  wxString m_ScaleName;

  /**
   * Gives the retuning that the test has set for the note
   * @param noteNumber the MIDI note number, 0-MAX_NOTE_NUMBER
   * @return the retuning of the note in semitones
   */
  double GetRetuning(unsigned noteNumber) override {
    return m_retunings[noteNumber];
  }

  /**
   * Tells whether the test has started the fake master
   * @return true if the fake master is running
   */
  bool IsMasterRunning() override { return m_IsMasterRunning; }

  /**
   * Gives the scale name that the test has set
   * @return the name of the fake master's scale, empty if it has none
   */
  wxString GetScaleName() override { return m_ScaleName; }
};

#endif /* GOTESTMTSESPSOURCE_H */
