/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOModificationProxy.h"

#include <cassert>

void GOModificationProxy::AddModificationListener(
  GOModificationListener *pListener) {
  assert(pListener);
  mp_listeners.push_back(pListener);
}

void GOModificationProxy::RemoveModificationListener(
  GOModificationListener *pListener) {
  std::erase(mp_listeners, pListener);
}

void GOModificationProxy::OnIsModifiedChanged(bool modified) {
  for (GOModificationListener *pListener : mp_listeners)
    pListener->OnIsModifiedChanged(modified);
}
