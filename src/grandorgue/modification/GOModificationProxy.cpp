/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOModificationProxy.h"

#include <algorithm>

void GOModificationProxy::AddModificationListener(
  GOModificationListener *pListener) {
  std::lock_guard<std::mutex> lock(m_ExtraListenersMutex);

  mp_ExtraListeners.push_back(pListener);
}

void GOModificationProxy::RemoveModificationListener(
  GOModificationListener *pListener) {
  std::lock_guard<std::mutex> lock(m_ExtraListenersMutex);

  mp_ExtraListeners.erase(
    std::remove(mp_ExtraListeners.begin(), mp_ExtraListeners.end(), pListener),
    mp_ExtraListeners.end());
}

void GOModificationProxy::OnIsModifiedChanged(bool modified) {
  if (p_listener)
    p_listener->OnIsModifiedChanged(modified);

  std::lock_guard<std::mutex> lock(m_ExtraListenersMutex);

  for (GOModificationListener *pExtraListener : mp_ExtraListeners)
    pExtraListener->OnIsModifiedChanged(modified);
}
