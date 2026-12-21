/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOMODIFICATIONPROXY_H
#define GOMODIFICATIONPROXY_H

#include <vector>

#include "GOModificationListener.h"

/** Forwards the modification notifications to any number of listeners */
class GOModificationProxy : public GOModificationListener {
private:
  /** The listeners to notify, in the order of adding */
  std::vector<GOModificationListener *> mp_listeners;

public:
  /**
   * Adds a listener. A listener must not add or remove listeners from its
   * OnIsModifiedChanged()
   * @param pListener the listener to add, not null. It must be removed with
   *   RemoveModificationListener() before it is destroyed
   */
  void AddModificationListener(GOModificationListener *pListener);

  /**
   * Removes a listener added by AddModificationListener()
   * @param pListener the listener to remove
   */
  void RemoveModificationListener(GOModificationListener *pListener);

  virtual void OnIsModifiedChanged(bool modified) override;
};

#endif /* GOMODIFICATIONPROXY_H */
