/*
 * GrandOrgue - a free pipe organ simulator
 *
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2024 GrandOrgue contributors (see AUTHORS)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#ifndef GRANDORGUEID_H
#define GRANDORGUEID_H

#include <wx/defs.h>

#include "go_limits.h"

enum {
  ID_GOFIRSTMENU = wxID_HIGHEST,

  ID_FILE_EXIT,
  ID_FILE_OPEN,
  ID_FILE_INSTALL,
  ID_FILE_LOAD,
  ID_LOAD_FAV_FIRST,
  ID_LOAD_FAV_LAST = ID_LOAD_FAV_FIRST + 9,
  ID_LOAD_LRU_FIRST,
  ID_LOAD_LRU_LAST = ID_LOAD_LRU_FIRST + 9,

  ID_FILE_RELOAD,
  ID_FILE_REVERT,
  ID_FILE_IMPORT_COMBINATIONS,
  ID_FILE_EXPORT_COMBINATIONS,
  ID_FILE_IMPORT_SETTINGS,
  ID_FILE_EXPORT,
  ID_FILE_CACHE,
  ID_FILE_CACHE_DELETE,
  ID_FILE_PROPERTIES,
  ID_FILE_SAVE,
  ID_FILE_CLOSE,

  ID_ORGAN_EDIT,
  ID_MIDI_LIST,
  ID_STOPS,

  ID_MIDI_LOAD,
  ID_MIDI_MONITOR,
  ID_AUDIO_MEMSET,
  ID_AUDIO_PANIC,
  ID_AUDIO_STATE,
  ID_SETTINGS,

  ID_PRESET_0,
  ID_PRESET_LAST = ID_PRESET_0 + MAX_PRESET,

  ID_TEMPERAMENT_0,
  ID_TEMPERAMENT_LAST = ID_TEMPERAMENT_0 + 1000,

  ID_VOLUME,
  ID_POLYPHONY,
  ID_MEMORY,
  ID_TRANSPOSE,
  ID_RELEASELENGTH,
  ID_RELEASELENGTH_SELECT,

  ID_METER_AUDIO_SPIN,
  ID_METER_AUDIO_LEFT,
  ID_METER_AUDIO_RIGHT,
  ID_METER_POLY_SPIN,
  ID_METER_POLY_GAUGE,
  ID_METER_FRAME_SPIN,
  ID_METER_TRANSPOSE_SPIN,
  ID_PANEL_MENU,
  ID_PANEL_FIRST,
  ID_PANEL_LAST = ID_PANEL_FIRST + 200,

  ID_CHECK_FOR_UPDATES,
  ID_DOWNLOAD_NEW_RELEASE,
  ID_SHOW_RELEASE_CHANGELOG,

  // View menu: main window customization
  ID_VIEW_FIRST,
  ID_VIEW_STATUSBAR = ID_VIEW_FIRST,
  ID_VIEW_TB_AUDIO_RECORDER,
  ID_VIEW_TB_MIDI_RECORDER,
  ID_VIEW_TB_MIDI_PLAYER,
  ID_VIEW_TB_FAVORITES,
  ID_VIEW_TB_FAVORITES_CUSTOMIZE,
  ID_VIEW_EMBED_PANEL,
  ID_VIEW_LAST = ID_VIEW_EMBED_PANEL,

  // refreshes the status bar of the main window
  ID_STATUS_TIMER,

  // optional recorder/player tools of the main window toolbar
  ID_TB_BUTTON_FIRST,
  ID_TB_AUDIO_REC = ID_TB_BUTTON_FIRST,
  ID_TB_AUDIO_STOP,
  ID_TB_AUDIO_REC_RENAME,
  ID_TB_MIDI_REC,
  ID_TB_MIDI_STOP,
  ID_TB_MIDI_REC_RENAME,
  ID_TB_PLAYER_PLAY,
  ID_TB_PLAYER_STOP,
  ID_TB_PLAYER_PAUSE,
  ID_TB_BUTTON_LAST = ID_TB_PLAYER_PAUSE,

  // favorite organ buttons of the main window toolbar
  ID_TB_FAV_FIRST,
  ID_TB_FAV_LAST = ID_TB_FAV_FIRST + 19
};

#endif
