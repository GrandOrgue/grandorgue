/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOMODIFICATIONPROXY_H
#define GOMODIFICATIONPROXY_H

#include <mutex>
#include <vector>

#include "GOModificationListener.h"

/**
 * Forwards the modification notifications to the main listener and to any
 * number of additional listeners.
 */
class GOModificationProxy : public GOModificationListener {
private:
  GOModificationListener *p_listener = nullptr;

  /** Protects mp_ExtraListeners: the notifications may come from any thread */
  std::mutex m_ExtraListenersMutex;
  std::vector<GOModificationListener *> mp_ExtraListeners;

public:
  /** Sets the main listener, which is notified without any locking */
  void SetModificationListener(GOModificationListener *pListener) {
    p_listener = pListener;
  }

  /**
   * Adds an additional listener, e.g. of a dialog that is open only for a
   * while. It is notified under a lock, so it must neither block nor add or
   * remove listeners from its OnIsModifiedChanged()
   * @param pListener the listener to add. It must call
   *   RemoveModificationListener() before it is destroyed
   */
  void AddModificationListener(GOModificationListener *pListener);

  /**
   * Removes an additional listener added by AddModificationListener()
   * @param pListener the listener to remove
   */
  void RemoveModificationListener(GOModificationListener *pListener);

  virtual void OnIsModifiedChanged(bool modified) override;
};

#endif /* GOMODIFICATIONPROXY_H */
