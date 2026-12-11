/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTFOLLOWER_H
#define GOTEMPERAMENTFOLLOWER_H

#include <vector>

#include <wx/string.h>

#include "GOTimerCallback.h"

class GOTemperament;
class GOTemperamentFollowerListener;
class GOTimer;

/**
 * Re-reads a live temperament (GOTemperament::IsLive()) periodically and
 * reports to the listener when its offsets have changed, so the organ can
 * re-apply it, and when its status (GOTemperament::GetStatus()) has changed, so
 * the organ can show it.
 *
 * It runs on the GOTimer of the organ, on the main thread. SetTemperament() and
 * ClearTemperament() may be called any number of times.
 */
class GOTemperamentFollower : public GOTimerCallback {
public:
  /**
   * How often the temperament is re-read, in milliseconds
   */
  static constexpr unsigned INTERVAL_MS = 100;

private:
  GOTimer &r_timer;
  GOTemperamentFollowerListener &r_listener;
  const GOTemperament *p_temperament = nullptr;
  /**
   * The last reported offsets of the first GetNLiveNotes() notes of the
   * followed temperament
   */
  std::vector<float> m_offsets;
  /**
   * The buffer of the latest reading, kept to avoid an allocation per tick. It
   * is swapped with m_offsets when the reading differs
   */
  std::vector<float> m_ReadOffsets;
  /**
   * The last reported status of the followed temperament
   */
  wxString m_status;

  /**
   * Reads the offsets of the live notes of the followed temperament
   */
  void ReadOffsets(std::vector<float> &outOffsets) const;

public:
  /**
   * Creates a follower that runs on the timer and reports its findings to the
   * listener
   */
  GOTemperamentFollower(
    GOTimer &timer, GOTemperamentFollowerListener &listener);
  /**
   * Clears the followed temperament. The timer must be still alive if a
   * temperament is followed
   */
  ~GOTemperamentFollower();

  /**
   * Sets the selected temperament: follows it if it is live, otherwise stops
   * following. Does nothing if the temperament is already set
   */
  void SetTemperament(const GOTemperament &temperament);

  /**
   * Clears the followed temperament: stops the timer. Does nothing if nothing
   * is followed
   */
  void ClearTemperament();

  /**
   * Whether a live temperament is being followed
   */
  bool IsFollowing() const { return p_temperament; }

  /**
   * Re-reads the followed temperament and reports to the listener if any
   * offset or the status differs from the last reading. Called by the timer
   */
  void HandleTimer() override;
};

#endif /* GOTEMPERAMENTFOLLOWER_H */
