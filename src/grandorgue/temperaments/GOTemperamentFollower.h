/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENTFOLLOWER_H
#define GOTEMPERAMENTFOLLOWER_H

#include <optional>
#include <vector>

#include <wx/string.h>

#include "GOTemperamentLive.h"
#include "GOTimerCallback.h"

class GOTemperamentFollowerListener;
class GOTimer;

/**
 * Fetches the offsets of a live temperament (GOTemperamentLive) periodically
 * into its snapshot and reports to the listener when they have changed, so
 * the organ can re-apply the snapshot, and when its status
 * (GOTemperament::GetStatus()) has changed, so the organ can show it.
 *
 * It runs on the GOTimer of the organ, on the main thread. StartFollowing()
 * and StopFollowing() may be called any number of times.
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

  /**
   * The updatable snapshot of the last offsets of the followed temperament,
   * which the pipes are tuned by. Empty when nothing is followed: a selected
   * temperament that is not live is not followed
   */
  std::optional<GOTemperamentLive::Snapshot> m_snapshot;

  /**
   * The buffer that a tick fetches the live offsets into. It is a member
   * rather than a local of HandleTimer(): a local vector would allocate its
   * memory on every tick, while this one keeps it between the ticks
   */
  std::vector<float> m_TmpOffsets;

  /** The last reported status of the followed temperament */
  wxString m_status;

public:
  /**
   * Creates a follower that runs on the timer and reports its findings to the
   * listener
   * @param timer the timer of the organ, which calls HandleTimer(); it must
   *   outlive the follower
   * @param listener the receiver of the changes of the offsets and the status
   */
  GOTemperamentFollower(GOTimer &timer, GOTemperamentFollowerListener &listener)
    : r_timer(timer), r_listener(listener) {}

  /** Stops following */
  ~GOTemperamentFollower() { StopFollowing(); }

  /**
   * Whether a live temperament is being followed
   * @return true if a live temperament is followed
   */
  bool IsFollowing() const { return m_snapshot.has_value(); }

  /**
   * Starts following the selected temperament if it is live, otherwise stops
   * following. Starting to follow the same temperament again changes nothing
   * @param temperament the description of the selected temperament
   * @return what to apply to the pipes: the snapshot of the temperament if it
   *   is live, otherwise the temperament itself
   */
  const GOTemperament &StartFollowing(const GOTemperament &temperament);

  /**
   * Stops following: unregisters from the timer and drops the snapshot. Does
   * nothing if nothing is followed
   */
  void StopFollowing();

  /**
   * Fetches the offsets and the status of the followed temperament again; if
   * any offset differs, updates the snapshot and reports it to the listener,
   * and so does it with the status. Called by the timer
   */
  void HandleTimer() override;
};

#endif /* GOTEMPERAMENTFOLLOWER_H */
