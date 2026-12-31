/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTFOLLOWERLISTENER_H
#define GOTEMPERAMENTFOLLOWERLISTENER_H

#include <wx/string.h>

class GOTemperament;

/**
 * Receives the changes of a live temperament that a GOTemperamentFollower has
 * found
 */
class GOTemperamentFollowerListener {
public:
  virtual ~GOTemperamentFollowerListener() {}

  /**
   * Called with the snapshot of the followed temperament when its offsets
   * have changed
   * @param temperament the snapshot of the followed temperament, to be applied
   *   to the pipes
   */
  virtual void OnTemperamentOffsetsChanged(const GOTemperament &temperament)
    = 0;

  /**
   * Called with the followed temperament when its status has changed
   * @param temperament the followed temperament, whose title is shown with the
   *   status
   * @param newStatus the new status of the temperament
   */
  virtual void OnTemperamentStatusChanged(
    const GOTemperament &temperament, const wxString &newStatus)
    = 0;
};

#endif /* GOTEMPERAMENTFOLLOWERLISTENER_H */
