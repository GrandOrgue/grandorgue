/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTMTSESPSOURCE_H
#define GOTESTMTSESPSOURCE_H

#include <functional>

#include "temperaments/GOTemperamentMtsEsp.h"

/**
 * A fake MTS-ESP master for the tests: it answers by the functions that a test
 * sets. By default there is no master and the tuning is the equal temperament
 */
class GOTestMtsEspSource : public GOTemperamentMtsEsp::Source {
public:
  /** What the fake master answers for a note: its retuning in semitones */
  std::function<double(unsigned noteNumber)> f_GetRetuning
    = [](unsigned) { return 0.0; };
  /** Whether the fake master is connected */
  std::function<bool()> f_HasMaster = [] { return false; };
  /** The name of the fake master's scale */
  std::function<wxString()> f_GetScaleName = [] { return wxString(); };

  /** Returns what f_GetRetuning answers */
  double GetRetuning(unsigned noteNumber) override {
    return f_GetRetuning(noteNumber);
  }
  /** Returns what f_HasMaster answers */
  bool HasMaster() override { return f_HasMaster(); }
  /** Returns what f_GetScaleName answers */
  wxString GetScaleName() override { return f_GetScaleName(); }
};

#endif /* GOTESTMTSESPSOURCE_H */
