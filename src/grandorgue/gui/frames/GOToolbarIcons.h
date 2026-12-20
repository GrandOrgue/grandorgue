/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTOOLBARICONS_H
#define GOTOOLBARICONS_H

#include <wx/bmpbndl.h>

/**
 * Simple vector-drawn icons for the optional recorder/player tools of the main
 * window toolbar. They are rendered at runtime, so no image resources are
 * needed, and they stay sharp on high-DPI screens.
 */
namespace GOToolbarIcons {

enum class Kind { RECORD, RECORD_RENAME, STOP, PLAY, PAUSE, OPEN };

/** @return the icon of the given kind for the 16px tool size */
wxBitmapBundle Get(Kind kind);

} // namespace GOToolbarIcons

#endif
