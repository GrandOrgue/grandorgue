/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTFOLLOWERLISTENER_H
#define GOTEMPERAMENTFOLLOWERLISTENER_H

class GOTemperament;

/**
 * Receives the changes of a live temperament that a GOTemperamentFollower has
 * found
 */
class GOTemperamentFollowerListener {
public:
  virtual ~GOTemperamentFollowerListener() {}

  /**
   * Called with the followed temperament when its offsets have changed
   */
  virtual void OnTemperamentOffsetsChanged(const GOTemperament &temperament)
    = 0;

  /**
   * Called with the followed temperament when its status has changed
   */
  virtual void OnTemperamentStatusChanged(const GOTemperament &temperament) = 0;
};

#endif /* GOTEMPERAMENTFOLLOWERLISTENER_H */
