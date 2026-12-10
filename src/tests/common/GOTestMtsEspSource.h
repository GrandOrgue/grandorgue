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
  /** What the fake master answers; a test replaces them as it needs */
  std::function<double(unsigned noteNumber)> f_GetRetuning
    = [](unsigned) { return 0.0; };
  std::function<bool()> f_HasMaster = [] { return false; };
  std::function<wxString()> f_GetScaleName = [] { return wxString(); };

  double GetRetuning(unsigned noteNumber) override {
    return f_GetRetuning(noteNumber);
  }
  bool HasMaster() override { return f_HasMaster(); }
  wxString GetScaleName() override { return f_GetScaleName(); }
};

#endif /* GOTESTMTSESPSOURCE_H */
