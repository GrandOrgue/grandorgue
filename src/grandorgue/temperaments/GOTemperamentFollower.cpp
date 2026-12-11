/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTemperamentFollower.h"

#include <cassert>

#include "GOTemperament.h"
#include "GOTemperamentFollowerListener.h"
#include "GOTimer.h"

GOTemperamentFollower::GOTemperamentFollower(
  GOTimer &timer, GOTemperamentFollowerListener &listener)
  : r_timer(timer), r_listener(listener) {}

GOTemperamentFollower::~GOTemperamentFollower() { ClearTemperament(); }

void GOTemperamentFollower::ReadOffsets(std::vector<float> &outOffsets) const {
  assert(p_temperament);

  const unsigned nLiveNotes = p_temperament->GetNLiveNotes();

  outOffsets.resize(nLiveNotes);
  for (unsigned noteI = 0; noteI < nLiveNotes; ++noteI)
    outOffsets[noteI] = p_temperament->GetOffset(noteI);
}

void GOTemperamentFollower::SetTemperament(const GOTemperament &temperament) {
  if (&temperament != p_temperament) {
    ClearTemperament();
    if (temperament.IsLive()) {
      p_temperament = &temperament;
      ReadOffsets(m_offsets);
      m_status = temperament.GetStatus();
      r_timer.SetRelativeTimer(INTERVAL_MS, this, INTERVAL_MS);
    }
  }
}

void GOTemperamentFollower::ClearTemperament() {
  if (p_temperament) {
    r_timer.DeleteTimer(this);
    p_temperament = nullptr;
  }
}

void GOTemperamentFollower::HandleTimer() {
  if (p_temperament) {
    ReadOffsets(m_ReadOffsets);
    if (m_ReadOffsets != m_offsets) {
      m_offsets.swap(m_ReadOffsets);
      r_listener.OnTemperamentOffsetsChanged(*p_temperament);
    }

    // a master connecting with the equal temperament changes no offset, so
    // the status is compared on its own
    const wxString status = p_temperament->GetStatus();

    if (status != m_status) {
      m_status = status;
      r_listener.OnTemperamentStatusChanged(*p_temperament);
    }
  }
}
