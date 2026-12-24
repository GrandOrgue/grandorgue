/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTemperamentFollower.h"

#include "GOTemperamentFollowerListener.h"
#include "GOTimer.h"

const GOTemperament &GOTemperamentFollower::StartFollowing(
  const GOTemperament &temperament) {
  const GOTemperamentLive *pLive
    = dynamic_cast<const GOTemperamentLive *>(&temperament);

  if (!m_snapshot || &m_snapshot->GetTemperamentDescription() != pLive) {
    StopFollowing();
    if (pLive) {
      pLive->FetchLiveOffsets(m_TmpOffsets);
      m_snapshot.emplace(*pLive);
      m_snapshot->UpdateSnapshot(m_TmpOffsets);
      m_status = pLive->GetStatus();
      r_timer.SetRelativeTimer(INTERVAL_MS, this, INTERVAL_MS);
    }
  }
  return m_snapshot ? *m_snapshot : temperament;
}

void GOTemperamentFollower::StopFollowing() {
  if (m_snapshot) {
    r_timer.DeleteTimer(this);
    m_snapshot.reset();
  }
}

void GOTemperamentFollower::HandleTimer() {
  if (m_snapshot) {
    const GOTemperamentLive &temperamentDescription
      = m_snapshot->GetTemperamentDescription();

    temperamentDescription.FetchLiveOffsets(m_TmpOffsets);
    if (m_snapshot->UpdateSnapshot(m_TmpOffsets))
      r_listener.OnTemperamentOffsetsChanged(*m_snapshot);

    // a master that starts running in the equal temperament changes no
    // offset, so the status is compared on its own
    const wxString status = temperamentDescription.GetStatus();

    if (status != m_status) {
      m_status = status;
      r_listener.OnTemperamentStatusChanged(temperamentDescription, m_status);
    }
  }
}
