/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOAppWindow.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/choicdlg.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/fileconf.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/image.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/platinfo.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/splash.h>
#include <wx/stattext.h>
#include <wx/statusbr.h>
#include <wx/textctrl.h>
#include <wx/toolbar.h>

#include "archive/GOArchiveManager.h"
#include "combinations/GOSetter.h"
#include "config/GOConfig.h"
#include "config/GORegisteredOrgan.h"
#include "control/GOButtonControl.h"
#include "files/GOStdFileName.h"
#include "gui/GOGuiApp.h"
#include "gui/GOGuiOrgan.h"
#include "gui/dialogs/GOMidiChannelMappingDialog.h"
#include "gui/dialogs/GONewReleaseDialog.h"
#include "gui/dialogs/GOProgressDialog.h"
#include "gui/dialogs/GOPropertiesDialog.h"
#include "gui/dialogs/GOSelectOrganDialog.h"
#include "gui/dialogs/GOSplash.h"
#include "gui/dialogs/settings/GOSettingsDialog.h"
#include "gui/dialogs/settings/GOSettingsReason.h"
#include "gui/frames/GOToolbarIcons.h"
#include "gui/panels/GOGUIPanel.h"
#include "gui/panels/GOGUIPanelView.h"
#include "gui/wxcontrols/GOAudioGauge.h"
#include "gui/wxcontrols/go_gui_utils.h"
#include "loader/cache/GOCacheCleaner.h"
#include "midi/GOMidiPlayer.h"
#include "midi/GOMidiSystem.h"
#include "midi/events/GOMidiEvent.h"
#include "sound/GOSoundSystem.h"
#include "temperaments/GOTemperament.h"
#include "threading/GOMutexLocker.h"

#include "GOEvent.h"
#include "GOOrganController.h"
#include "Images.h"
#include "go_defs.h"
#include "go_ids.h"
#include "go_limits.h"
#include "go_path.h"

struct ShortcutEntry {
  int mod, key, id;
};
// Single source of truth for all keyboard shortcuts.
// To add a shortcut: append one line here. The menu label's \tXxx annotation
// handles display; this table handles dispatch (for both GOAppWindow focus and
// forwarded events from detached panel frames).
static const ShortcutEntry s_shortcuts[] = {
  {wxACCEL_NORMAL, WXK_ESCAPE, ID_AUDIO_PANIC},
  {wxACCEL_NORMAL, WXK_F1, wxID_HELP},
  {wxACCEL_CTRL, 'L', ID_FILE_LOAD},
  {wxACCEL_CTRL, 'O', ID_FILE_OPEN},
  {wxACCEL_CTRL, 'S', ID_FILE_SAVE},
  {wxACCEL_CTRL, 'I', ID_FILE_INSTALL},
  {wxACCEL_CTRL, 'P', ID_MIDI_LOAD},
};

BEGIN_EVENT_TABLE(GOAppWindow, wxFrame)
EVT_MSGBOX(GOAppWindow::OnMsgBox)
EVT_RENAMEFILE(GOAppWindow::OnRenameFile)
EVT_CLOSE(GOAppWindow::OnCloseWindow)
EVT_CHAR_HOOK(GOAppWindow::OnKeyCommand)
EVT_COMMAND(0, wxEVT_METERS, GOAppWindow::OnMeters)
EVT_COMMAND(0, wxEVT_LOADFILE, GOAppWindow::OnLoadFile)
EVT_MENU_OPEN(GOAppWindow::OnMenuOpen)
EVT_MENU(ID_FILE_OPEN, GOAppWindow::OnOpen)
EVT_MENU(ID_FILE_LOAD, GOAppWindow::OnLoad)
EVT_MENU(ID_FILE_INSTALL, GOAppWindow::OnInstall)
EVT_MENU_RANGE(ID_LOAD_FAV_FIRST, ID_LOAD_FAV_LAST, GOAppWindow::OnLoadFavorite)
EVT_MENU_RANGE(ID_LOAD_LRU_FIRST, ID_LOAD_LRU_LAST, GOAppWindow::OnLoadRecent)
EVT_MENU(ID_FILE_SAVE, GOAppWindow::OnSave)
EVT_MENU(ID_FILE_CLOSE, GOAppWindow::OnMenuClose)
EVT_MENU(ID_FILE_EXIT, GOAppWindow::OnExit)
EVT_MENU(ID_FILE_RELOAD, GOAppWindow::OnReload)
EVT_MENU(ID_FILE_REVERT, GOAppWindow::OnRevert)
EVT_MENU(ID_FILE_PROPERTIES, GOAppWindow::OnProperties)
EVT_MENU(ID_FILE_IMPORT_COMBINATIONS, GOAppWindow::OnImportCombinations)
EVT_MENU(ID_FILE_EXPORT_COMBINATIONS, GOAppWindow::OnExportCombinations)
EVT_MENU(ID_FILE_IMPORT_SETTINGS, GOAppWindow::OnImportSettings)
EVT_MENU(ID_FILE_EXPORT, GOAppWindow::OnExport)
EVT_MENU(ID_FILE_CACHE, GOAppWindow::OnCache)
EVT_MENU(ID_FILE_CACHE_DELETE, GOAppWindow::OnCacheDelete)
EVT_MENU(ID_ORGAN_EDIT, GOAppWindow::OnOrganSettings)
EVT_MENU(ID_MIDI_LIST, GOAppWindow::OnMidiList)
EVT_MENU(ID_STOPS, GOAppWindow::OnStops)
EVT_MENU(ID_MIDI_MONITOR, GOAppWindow::OnMidiMonitor)
EVT_MENU(ID_AUDIO_PANIC, GOAppWindow::OnAudioPanic)
EVT_MENU(ID_AUDIO_MEMSET, GOAppWindow::OnAudioMemset)
EVT_MENU(ID_AUDIO_STATE, GOAppWindow::OnAudioState)
EVT_MENU(ID_SETTINGS, GOAppWindow::OnSettings)
EVT_MENU(ID_MIDI_LOAD, GOAppWindow::OnMidiLoad)
EVT_MENU(wxID_HELP, GOAppWindow::OnHelp)
EVT_MENU(wxID_ABOUT, GOAppWindow::OnHelpAbout)
EVT_COMMAND(0, wxEVT_WINTITLE, GOAppWindow::OnSetTitle)
EVT_MENU(ID_VOLUME, GOAppWindow::OnSettingsVolume)
EVT_MENU(ID_POLYPHONY, GOAppWindow::OnSettingsPolyphony)
EVT_MENU(ID_MEMORY, GOAppWindow::OnSettingsMemoryEnter)
EVT_MENU(ID_TRANSPOSE, GOAppWindow::OnSettingsTranspose)
EVT_MENU(ID_RELEASELENGTH, GOAppWindow::OnSettingsReleaseLength)
EVT_MENU_RANGE(ID_PANEL_FIRST, ID_PANEL_LAST, GOAppWindow::OnPanel)
EVT_MENU_RANGE(ID_PRESET_0, ID_PRESET_LAST, GOAppWindow::OnPreset)
EVT_MENU_RANGE(
  ID_TEMPERAMENT_0, ID_TEMPERAMENT_LAST, GOAppWindow::OnTemperament)
EVT_SIZE(GOAppWindow::OnSize)
EVT_TEXT(ID_METER_TRANSPOSE_SPIN, GOAppWindow::OnSettingsTranspose)
EVT_TEXT_ENTER(ID_METER_TRANSPOSE_SPIN, GOAppWindow::OnSettingsTranspose)
EVT_COMMAND(
  ID_METER_TRANSPOSE_SPIN, wxEVT_SETVALUE, GOAppWindow::OnChangeTranspose)
EVT_CHOICE(ID_RELEASELENGTH_SELECT, GOAppWindow::OnSettingsReleaseLength)
EVT_TEXT(ID_METER_POLY_SPIN, GOAppWindow::OnSettingsPolyphony)
EVT_TEXT_ENTER(ID_METER_POLY_SPIN, GOAppWindow::OnSettingsPolyphony)
EVT_TEXT(ID_METER_FRAME_SPIN, GOAppWindow::OnSettingsMemory)
EVT_TEXT_ENTER(ID_METER_FRAME_SPIN, GOAppWindow::OnSettingsMemoryEnter)
EVT_COMMAND(ID_METER_FRAME_SPIN, wxEVT_SETVALUE, GOAppWindow::OnChangeSetter)
EVT_SLIDER(ID_METER_FRAME_SPIN, GOAppWindow::OnChangeSetter)
EVT_TEXT(ID_METER_AUDIO_SPIN, GOAppWindow::OnSettingsVolume)
EVT_TEXT_ENTER(ID_METER_AUDIO_SPIN, GOAppWindow::OnSettingsVolume)
EVT_COMMAND(ID_METER_AUDIO_SPIN, wxEVT_SETVALUE, GOAppWindow::OnChangeVolume)
EVT_MENU(ID_CHECK_FOR_UPDATES, GOAppWindow::OnUpdateCheckingRequested)
EVT_MENU(ID_SHOW_RELEASE_CHANGELOG, GOAppWindow::OnNewReleaseInfoRequested)
EVT_MENU(ID_DOWNLOAD_NEW_RELEASE, GOAppWindow::OnNewReleaseDownload)
EVT_UPDATE_CHECKING_COMPLETION(GOAppWindow::OnUpdateCheckingCompletion)
EVT_UPDATE_UI_RANGE(
  ID_FILE_RELOAD, ID_AUDIO_MEMSET, GOAppWindow::OnUpdateLoaded)
EVT_UPDATE_UI_RANGE(ID_PRESET_0, ID_PRESET_LAST, GOAppWindow::OnUpdateLoaded)
EVT_MENU_RANGE(ID_VIEW_FIRST, ID_VIEW_LAST, GOAppWindow::OnViewOption)
EVT_UPDATE_UI_RANGE(
  ID_VIEW_FIRST, ID_VIEW_LAST, GOAppWindow::OnUpdateViewOption)
EVT_MENU_RANGE(
  ID_TB_BUTTON_FIRST, ID_TB_BUTTON_LAST, GOAppWindow::OnToolbarButton)
EVT_UPDATE_UI_RANGE(
  ID_TB_BUTTON_FIRST, ID_TB_BUTTON_LAST, GOAppWindow::OnUpdateToolbarButton)
EVT_COMMAND_RANGE(
  ID_TB_FAV_FIRST, ID_TB_FAV_LAST, wxEVT_BUTTON, GOAppWindow::OnToolbarFavorite)
EVT_UPDATE_UI_RANGE(
  ID_TB_FAV_FIRST, ID_TB_FAV_LAST, GOAppWindow::OnUpdateToolbarFavorite)
EVT_TIMER(ID_STATUS_TIMER, GOAppWindow::OnStatusTimer)
END_EVENT_TABLE()

GOAppWindow::GOAppWindow(
  GOGuiApp &app,
  wxFrame *pParentFrame,
  wxWindowID id,
  const wxString &title,
  const wxPoint &pos,
  const wxSize &size,
  const long type,
  GOConfig &config,
  GOSoundSystem &sound,
  GOMidiSystem &midi)
  : wxFrame(pParentFrame, id, title, pos, size, type),
    GOHelpRequestor(this),
    r_app(app),
    r_config(config),
    r_SoundSystem(sound),
    r_MidiSystem(midi),
    m_file_menu(NULL),
    m_panel_menu(NULL),
    m_favorites_menu(NULL),
    m_recent_menu(NULL),
    p_ViewMenu(NULL),
    p_OrganController(nullptr),
    m_ToolBar(NULL),
    p_MainSizer(NULL),
    m_NBaseTools(0),
    p_ExtraToolBar(NULL),
    m_HadEmbeddedView(false),
    m_EmbeddedNormalRect(),
    m_StatusTimer(this, ID_STATUS_TIMER),
    m_SamplerUsage(NULL),
    m_VolumeControl(NULL),
    m_VolumeGauge(),
    m_Transpose(NULL),
    m_ReleaseLength(NULL),
    m_Polyphony(NULL),
    m_SetterPosition(NULL),
    m_Volume(NULL),
    m_listener(),
    m_Title(title),
    m_Label(),
    m_MidiMonitor(false),
    m_isMeterReady(false),
    m_IsGuiOnly(false),
    m_InSettings(false),
    m_AfterSettingsEventType(wxEVT_NULL),
    m_AfterSettingsEventId(0),
    p_AfterSettingsEventOrgan(NULL) {
  r_SoundSystem.SetCloseListener(this);
  SetIcon(get_go_icon());

  wxArrayString choices;

  m_file_menu = new wxMenu;

  m_favorites_menu = new wxMenu;

  m_recent_menu = new wxMenu;

  wxMenu *preset_menu = new wxMenu;
  for (unsigned i = ID_PRESET_0; i <= ID_PRESET_LAST; i++)
    preset_menu->Append(
      i,
      wxString::Format(_("Preset %d"), i - ID_PRESET_0),
      wxEmptyString,
      wxITEM_CHECK);

  m_file_menu->Append(
    ID_FILE_LOAD, _("&Load\tCtrl+L"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->Append(wxID_ANY, _("&Favorites"), m_favorites_menu);
  m_file_menu->Append(
    ID_FILE_OPEN, _("&Open\tCtrl+O"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->Append(wxID_ANY, _("Open &Recent"), m_recent_menu);
  m_file_menu->Append(
    ID_FILE_INSTALL,
    _("&Install organ package\tCtrl+I"),
    wxEmptyString,
    wxITEM_NORMAL);
  m_file_menu->AppendSeparator();
  m_file_menu->Append(
    ID_FILE_PROPERTIES, _("Organ &Properties"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->AppendSeparator();
  m_file_menu->AppendSubMenu(preset_menu, _("Pr&eset"));
  m_file_menu->AppendSeparator();
  m_file_menu->Append(
    ID_FILE_SAVE, _("&Save\tCtrl+S"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->Append(
    ID_FILE_CACHE, _("&Update Cache..."), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->Append(
    ID_FILE_CACHE_DELETE, _("Delete &Cache..."), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->AppendSeparator();
  m_file_menu->Append(
    ID_FILE_RELOAD, _("Re&load"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->Append(
    ID_FILE_REVERT, _("Reset to &Defaults"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->AppendSeparator();
  m_file_menu->Append(
    ID_FILE_IMPORT_COMBINATIONS,
    _("Import &Combinations"),
    wxEmptyString,
    wxITEM_NORMAL);
  m_file_menu->Append(
    ID_FILE_EXPORT_COMBINATIONS,
    _("Export &Combinations"),
    wxEmptyString,
    wxITEM_NORMAL);
  m_file_menu->Append(
    ID_FILE_IMPORT_SETTINGS,
    _("&Import Settings"),
    wxEmptyString,
    wxITEM_NORMAL);
  m_file_menu->Append(
    ID_FILE_EXPORT, _("&Export Settings"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->AppendSeparator();
  m_file_menu->Append(
    ID_SETTINGS, wxT("&Settings..."), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->AppendSeparator();
  m_file_menu->Append(ID_FILE_CLOSE, _("&Close"), wxEmptyString, wxITEM_NORMAL);
  m_file_menu->Append(ID_FILE_EXIT, _("E&xit"), wxEmptyString, wxITEM_NORMAL);

  m_temperament_menu = new wxMenu;

  m_audio_menu = new wxMenu;
  m_audio_menu->AppendSubMenu(m_temperament_menu, _("&Temperament"));
  m_audio_menu->Append(
    ID_ORGAN_EDIT, _("&Organ settings"), wxEmptyString, wxITEM_CHECK);
  m_audio_menu->Append(
    ID_MIDI_LIST, _("M&idi Objects"), wxEmptyString, wxITEM_CHECK);
  m_audio_menu->Append(ID_STOPS, _("Stops"), wxEmptyString, wxITEM_CHECK);
  m_audio_menu->AppendSeparator();
  m_audio_menu->Append(
    ID_AUDIO_STATE, _("&Sound Output State"), wxEmptyString, wxITEM_NORMAL);
  m_audio_menu->AppendSeparator();
  m_audio_menu->Append(
    ID_AUDIO_PANIC, _("&Panic\tEscape"), wxEmptyString, wxITEM_NORMAL);
  m_audio_menu->Append(
    ID_AUDIO_MEMSET, _("&Memory Set\tShift"), wxEmptyString, wxITEM_CHECK);
  m_audio_menu->AppendSeparator();
  m_audio_menu->Append(
    ID_MIDI_LOAD, _("Load &MIDI\tCtrl+P"), wxEmptyString, wxITEM_NORMAL);
  m_audio_menu->Append(
    ID_MIDI_MONITOR, _("&Log MIDI events"), wxEmptyString, wxITEM_CHECK);

  wxMenu *help_menu = new wxMenu;
  help_menu->Append(wxID_HELP, _("&Help\tF1"), wxEmptyString, wxITEM_NORMAL);
  help_menu->Append(wxID_ABOUT, _("&About"), wxEmptyString, wxITEM_NORMAL);
  help_menu->Append(
    ID_CHECK_FOR_UPDATES,
    _("&Check for updates"),
    wxEmptyString,
    wxITEM_NORMAL);
  m_panel_menu = new wxMenu();

  p_ViewMenu = new wxMenu();
  p_ViewMenu->AppendCheckItem(
    ID_VIEW_EMBED_PANEL, _("Organ panel in the &main window"));
  p_ViewMenu->AppendSeparator();
  p_ViewMenu->AppendCheckItem(
    ID_VIEW_TB_AUDIO_RECORDER, _("Toolbar: &audio recorder buttons"));
  p_ViewMenu->AppendCheckItem(
    ID_VIEW_TB_MIDI_RECORDER, _("Toolbar: MIDI &recorder buttons"));
  p_ViewMenu->AppendCheckItem(
    ID_VIEW_TB_MIDI_PLAYER, _("Toolbar: MIDI &player buttons"));
  p_ViewMenu->AppendCheckItem(
    ID_VIEW_TB_FAVORITES, _("Toolbar: &favorite organs"));
  p_ViewMenu->Append(
    ID_VIEW_TB_FAVORITES_CUSTOMIZE,
    _("&Customize the favorite organs toolbar..."));
  p_ViewMenu->AppendSeparator();
  p_ViewMenu->AppendCheckItem(
    ID_VIEW_STATUSBAR, _("&Status bar (MIDI player progress)"));

  wxMenuBar *menu_bar = new wxMenuBar;
  menu_bar->Append(m_file_menu, _("&File"));
  menu_bar->Append(m_audio_menu, _("&Audio/MIDI"));
  menu_bar->Append(p_ViewMenu, _("&View"));
  menu_bar->Append(m_panel_menu, _("&Panel"));
  menu_bar->Append(help_menu, _("&Help"));
  SetMenuBar(menu_bar);

  m_ToolBar = CreateToolBar(wxNO_BORDER | wxTB_HORIZONTAL | wxTB_FLAT);
  m_ToolBar->SetToolBitmapSize(wxSize(16, 16));
  m_ToolBar->AddTool(
    ID_AUDIO_MEMSET,
    _("&Memory Set\tShift"),
    GetImage_set(),
    _("Memory Set"),
    wxITEM_CHECK);
  m_ToolBar->AddTool(
    ID_MEMORY,
    _("&Memory Level"),
    GetImage_memory(),
    _("Memory Level"),
    wxITEM_NORMAL);
  m_SetterPosition = new wxSpinCtrl(
    m_ToolBar,
    ID_METER_FRAME_SPIN,
    wxEmptyString,
    wxDefaultPosition,
    wxSize(50, wxDefaultCoord),
    wxSP_ARROW_KEYS,
    0,
    999);
  m_ToolBar->AddControl(m_SetterPosition);
  m_SetterPosition->SetValue(0);

  m_ToolBar->AddTool(
    ID_VOLUME, _("&Volume"), GetImage_volume(), _("Volume"), wxITEM_NORMAL);
  m_Volume = new wxSpinCtrl(
    m_ToolBar,
    ID_METER_AUDIO_SPIN,
    wxEmptyString,
    wxDefaultPosition,
    wxSize(50, wxDefaultCoord),
    wxSP_ARROW_KEYS,
    GOOrganController::MIN_GAIN_DB,
    GOOrganController::MAX_GAIN_DB);
  m_ToolBar->AddControl(m_Volume);
  m_VolumeControl = new wxControl(m_ToolBar, wxID_ANY);
  m_VolumeControlTool = m_ToolBar->AddControl(m_VolumeControl);
  AdjustVolumeControlWithSettings();
  m_Volume->SetValue(r_config.Volume());

  m_ToolBar->AddTool(
    ID_RELEASELENGTH,
    _("&Release tail length"),
    GetImage_reverb(),
    _("Release tail length"),
    wxITEM_NORMAL);
  choices.clear();
  choices.push_back(_("Max"));
  for (unsigned i = 1; i <= 60; i++)
    choices.push_back(wxString::Format(_("%d ms"), i * 50));
  m_ReleaseLength = new wxChoice(
    m_ToolBar,
    ID_RELEASELENGTH_SELECT,
    wxDefaultPosition,
    wxDefaultSize,
    choices);
  m_ToolBar->AddControl(m_ReleaseLength);
  UpdateReleaseLength(0);

  m_ToolBar->AddTool(
    ID_TRANSPOSE,
    _("&Transpose"),
    GetImage_transpose(),
    _("Transpose"),
    wxITEM_NORMAL);
  m_Transpose = new wxSpinCtrl(
    m_ToolBar,
    ID_METER_TRANSPOSE_SPIN,
    wxEmptyString,
    wxDefaultPosition,
    wxSize(46, wxDefaultCoord),
    wxSP_ARROW_KEYS,
    -11,
    11);
  m_ToolBar->AddControl(m_Transpose);
  m_Transpose->SetValue(r_config.Transpose());

  m_ToolBar->AddTool(
    ID_POLYPHONY,
    _("&Polyphony"),
    GetImage_polyphony(),
    _("Polyphony"),
    wxITEM_NORMAL);
  m_Polyphony = new wxSpinCtrl(
    m_ToolBar,
    ID_METER_POLY_SPIN,
    wxEmptyString,
    wxDefaultPosition,
    wxSize(62, wxDefaultCoord),
    wxSP_ARROW_KEYS,
    1,
    MAX_POLYPHONY);
  m_ToolBar->AddControl(m_Polyphony);

  m_SamplerUsage = new GOAudioGauge(m_ToolBar, wxID_ANY, wxDefaultPosition);
  m_ToolBar->AddControl(m_SamplerUsage);
  m_Polyphony->SetValue(r_config.PolyphonyLimit());

  m_ToolBar->AddTool(
    ID_AUDIO_PANIC,
    _("&Panic\tEscape"),
    GetImage_panic(),
    _("Panic"),
    wxITEM_NORMAL);

  m_NBaseTools = m_ToolBar->GetToolsCount();
  p_MainSizer = new wxBoxSizer(wxVERTICAL);
  SetSizer(p_MainSizer);
  SetAutoLayout(true);
  UpdateOptionalTools();
  ApplyStatusBar();

  UpdateSize();

  SetPosSize(r_config.GetMainWindowRect());
  m_StatusTimer.Start(250);

  m_listener.Register(&r_MidiSystem);
  m_isMeterReady = true;
}

GOAppWindow::~GOAppWindow() {
  m_StatusTimer.Stop();
  m_isMeterReady = false;
  m_listener.SetCallback(NULL);
  r_SoundSystem.SetCloseListener(nullptr);
}

bool GOAppWindow::AdjustVolumeControlWithSettings() {
  const unsigned count = r_config.GetTotalAudioChannels();
  bool rc = false;

  if (count != m_VolumeGauge.size()) {
    const wxPortId portId = wxPlatformInfo::Get().GetPortId();
    const bool isOsX = portId == wxPORT_COCOA || portId == wxPORT_OSX;
    int volCtlId = m_VolumeControlTool->GetId();
    int volCtlPos = m_ToolBar->GetToolPos(volCtlId);

    // OsX doesn't relayout the toolbar correctly after changing the size of
    // a control so we need to remove it and to reinsert it later
    // But RemoveTool hangs on windows, so we do it only on OsX
    if (isOsX)
      m_ToolBar->RemoveTool(volCtlId);

    m_VolumeGauge.clear();
    m_VolumeControl->DestroyChildren();
    wxBoxSizer *sizer = new wxBoxSizer(wxHORIZONTAL);
    wxBoxSizer *vsizer = NULL;

    for (unsigned i = 0; i < count; i++) {
      if ((i % 2) == 0) {
        vsizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(vsizer);
      }
      GOAudioGauge *gauge
        = new GOAudioGauge(m_VolumeControl, wxID_ANY, wxDefaultPosition);
      m_VolumeGauge.push_back(gauge);
      vsizer->Add(gauge, 0, wxFIXED_MINSIZE);
    }

    m_VolumeControl->SetSizer(sizer);
    sizer->Fit(m_VolumeControl);

    // reinsert the control and relayout the toolbar on OsX
    if (isOsX)
      m_ToolBar->InsertTool(volCtlPos, m_VolumeControlTool);
    m_ToolBar->Realize();
    rc = true;
  }
  return rc;
}

void GOAppWindow::UpdateSize() {
  // fit the toolbar-only window; never shrink an embedded organ panel
  UpdateLayout(!FindEmbeddedView());
}

GOGUIPanelView *GOAppWindow::FindEmbeddedView() const {
  GOGUIPanelView *pFound = nullptr;

  for (wxWindow *pWin : GetChildren()) {
    GOGUIPanelView *pView = dynamic_cast<GOGUIPanelView *>(pWin);

    if (!pFound && pView && pView->IsEmbedded() && !pWin->IsBeingDeleted())
      pFound = pView;
  }
  return pFound;
}

void GOAppWindow::UpdateLayout(bool isToFit) {
  wxToolBar *tb = GetToolBar();

  tb->Realize();
  if (p_ExtraToolBar)
    p_ExtraToolBar->Realize();

  GOGUIPanelView *pView = FindEmbeddedView();
  bool isNewView = false;

  if (!pView && m_HadEmbeddedView) {
    // the organ panel has just been removed: remember the window size for
    // the next time and leave the maximized state
    SaveEmbeddedWindowState();
    if (IsMaximized())
      Maximize(false);
  }
  // maximizing makes sense only with the organ panel
  SetWindowStyleFlag(
    pView ? GetWindowStyleFlag() | wxMAXIMIZE_BOX
          : GetWindowStyleFlag() & ~wxMAXIMIZE_BOX);

  if (pView && !p_MainSizer->GetItem(pView)) {
    p_MainSizer->Add(pView, 1, wxEXPAND);
    isNewView = true;
  }

  const int extraHeight
    = p_ExtraToolBar ? p_ExtraToolBar->GetBestSize().GetHeight() : 0;
  int bestClientWidth = tb->GetBestSize().GetWidth() + 10;

  if (p_ExtraToolBar)
    bestClientWidth = std::max(
      bestClientWidth, p_ExtraToolBar->GetBestSize().GetWidth() + 10);
  // never wider than the screen
  bestClientWidth = std::min(
    bestClientWidth, wxDisplay(this).GetClientArea().GetWidth() * 95 / 100);

  // remove the old limits before computing the new ones
  SetMinSize(wxDefaultSize);
  SetMaxSize(wxDefaultSize);

  if (!pView) {
    // only the toolbars: the window may be resized horizontally only
    const wxSize client = GetClientSize();

    if (isToFit || m_HadEmbeddedView)
      SetClientSize(bestClientWidth, extraHeight);
    else if (
      client.GetHeight() != extraHeight
      || client.GetWidth() < bestClientWidth) {
      // keep all the tools visible
      SetClientSize(std::max(client.GetWidth(), bestClientWidth), extraHeight);
    }

    const wxSize frameSize(GetSize());
    const int bestFrameWidth
      = frameSize.GetWidth() - GetClientSize().GetWidth() + bestClientWidth;

    SetMinSize(wxSize(bestFrameWidth / 4, frameSize.GetHeight()));
    SetMaxSize(wxSize(bestFrameWidth * 4, frameSize.GetHeight()));
  } else {
    const GOLogicalRect &savedRect = r_config.GetEmbeddedWindowRect();
    const bool isToRestore = !isToFit && (isNewView || !m_HadEmbeddedView)
      && savedRect.width && savedRect.height;

    if (isToRestore) {
      // the size of the window when the organ panel was last shown
      ApplyRect(
        wxRect(savedRect.x, savedRect.y, savedRect.width, savedRect.height));
      if (r_config.IsEmbeddedWindowMaximized())
        Maximize(true);
    } else if (isToFit || isNewView || !m_HadEmbeddedView) {
      const wxSize natural = pView->GetNaturalSize();
      const wxRect area = wxDisplay(this).GetClientArea();
      // leave some room for the window decorations, the menu and the toolbar
      const int maxWidth = area.GetWidth() * 95 / 100;
      const int maxHeight = area.GetHeight() * 90 / 100
        - tb->GetBestSize().GetHeight() - extraHeight - 60;
      const int width
        = std::min(std::max(bestClientWidth, natural.GetWidth()), maxWidth);
      const int height
        = extraHeight + std::min(natural.GetHeight(), std::max(maxHeight, 100));

      SetClientSize(width, height);
    } else if (GetClientSize().GetWidth() < bestClientWidth)
      // keep all the tools visible
      SetClientSize(bestClientWidth, GetClientSize().GetHeight());
    SetMinClientSize(wxSize(bestClientWidth / 4, extraHeight + 100));
  }
  m_HadEmbeddedView = pView;
  Layout();
}

void GOAppWindow::UpdateOptionalTools() {
  wxToolBar *tb = GetToolBar();

  // remove the optional tools added earlier at the end of the main toolbar
  while (tb->GetToolsCount() > m_NBaseTools)
    tb->DeleteToolByPos(tb->GetToolsCount() - 1);
  AddRecorderPlayerTools(tb);
  tb->Realize();

  if (p_ExtraToolBar) {
    p_ExtraToolBar->Destroy(); // also detaches it from p_MainSizer
    p_ExtraToolBar = nullptr;
  }
  m_FavoriteOrganHashes.clear();
  if (r_config.IsToolbarFavoritesShown()) {
    p_ExtraToolBar = CreateFavoritesToolBar();
    p_MainSizer->Insert(0, p_ExtraToolBar, 0, wxEXPAND);
  }
}

void GOAppWindow::AddRecorderPlayerTools(wxToolBar *tb) {
  auto addGroupLabel = [tb](const wxString &label) {
    tb->AddSeparator();
    tb->AddControl(new wxStaticText(tb, wxID_ANY, label + wxT(" ")));
  };
  using GOToolbarIcons::Get;
  using K = GOToolbarIcons::Kind;

  if (r_config.IsToolbarAudioRecorderShown()) {
    addGroupLabel(_("Audio:"));
    tb->AddCheckTool(
      ID_TB_AUDIO_REC,
      _("Record"),
      Get(K::RECORD),
      wxBitmapBundle(),
      _("Audio recorder: start recording"));
    tb->AddTool(
      ID_TB_AUDIO_STOP,
      _("Stop"),
      Get(K::STOP),
      _("Audio recorder: stop recording"));
    tb->AddCheckTool(
      ID_TB_AUDIO_REC_RENAME,
      _("Record and rename"),
      Get(K::RECORD_RENAME),
      wxBitmapBundle(),
      _("Audio recorder: record and ask for the file name at the end"));
  }
  if (r_config.IsToolbarMidiRecorderShown()) {
    addGroupLabel(_("MIDI rec.:"));
    tb->AddCheckTool(
      ID_TB_MIDI_REC,
      _("Record"),
      Get(K::RECORD),
      wxBitmapBundle(),
      _("MIDI recorder: start recording"));
    tb->AddTool(
      ID_TB_MIDI_STOP,
      _("Stop"),
      Get(K::STOP),
      _("MIDI recorder: stop recording"));
    tb->AddCheckTool(
      ID_TB_MIDI_REC_RENAME,
      _("Record and rename"),
      Get(K::RECORD_RENAME),
      wxBitmapBundle(),
      _("MIDI recorder: record and ask for the file name at the end"));
  }
  if (r_config.IsToolbarMidiPlayerShown()) {
    addGroupLabel(_("MIDI player:"));
    tb->AddTool(
      ID_MIDI_LOAD, _("Load MIDI"), Get(K::OPEN), _("Load a MIDI file"));
    tb->AddCheckTool(
      ID_TB_PLAYER_PLAY,
      _("Play"),
      Get(K::PLAY),
      wxBitmapBundle(),
      _("MIDI player: play from the beginning"));
    tb->AddTool(
      ID_TB_PLAYER_STOP, _("Stop"), Get(K::STOP), _("MIDI player: stop"));
    tb->AddCheckTool(
      ID_TB_PLAYER_PAUSE,
      _("Pause"),
      Get(K::PAUSE),
      wxBitmapBundle(),
      _("MIDI player: pause / continue"));
  }
}

bool GOAppWindow::IsOrganHiddenOnToolbar(const wxString &organHash) const {
  const wxString hiddenHashes
    = wxT(" ") + r_config.ToolbarHiddenOrgans() + wxT(" ");

  return hiddenHashes.Contains(wxT(" ") + organHash + wxT(" "));
}

wxToolBar *GOAppWindow::CreateFavoritesToolBar() {
  wxToolBar *tb = new wxToolBar(
    this,
    wxID_ANY,
    wxDefaultPosition,
    wxDefaultSize,
    wxTB_HORIZONTAL | wxTB_FLAT | wxTB_NODIVIDER);
  const unsigned nMaxButtons = ID_TB_FAV_LAST - ID_TB_FAV_FIRST + 1;

  tb->AddControl(new wxStaticText(tb, wxID_ANY, _("Organs:") + wxT(" ")));
  for (const GOOrgan *pOrgan : r_config.GetOrganList()) {
    const wxString hash = pOrgan->GetOrganHash();

    if (
      m_FavoriteOrganHashes.size() < nMaxButtons
      && !IsOrganHiddenOnToolbar(hash)) {
      wxString label = pOrgan->GetChurchName();

      if (label.IsEmpty())
        label = pOrgan->GetUITitle();
      if (label.length() > 24)
        label = label.Left(23) + wxString(wxUniChar(0x2026));

      wxButton *pButton = new wxButton(
        tb,
        ID_TB_FAV_FIRST + m_FavoriteOrganHashes.size(),
        label,
        wxDefaultPosition,
        wxDefaultSize,
        wxBU_EXACTFIT);

      pButton->SetToolTip(pOrgan->GetUITitle());
      tb->AddControl(pButton);
      m_FavoriteOrganHashes.push_back(hash);
    }
  }
  tb->Realize();
  return tb;
}

void GOAppWindow::CustomizeFavoritesToolBar() {
  const ptr_vector<GOOrgan> &organs = r_config.GetOrganList();
  wxArrayString titles;
  wxArrayInt selections;

  for (unsigned nOrgans = organs.size(), organI = 0; organI < nOrgans;
       organI++) {
    const GOOrgan &organ = *organs[organI];

    titles.Add(organ.GetUITitle());
    if (!IsOrganHiddenOnToolbar(organ.GetOrganHash()))
      selections.Add(organI);
  }

  wxMultiChoiceDialog dlg(
    this,
    _("Select the organs shown on the toolbar:"),
    _("Favorite organs toolbar"),
    titles);

  dlg.SetSelections(selections);
  if (dlg.ShowModal() == wxID_OK) {
    const wxArrayInt shown = dlg.GetSelections();
    wxString hiddenHashes;

    for (unsigned nOrgans = organs.size(), organI = 0; organI < nOrgans;
         organI++)
      if (shown.Index(organI) == wxNOT_FOUND) {
        if (!hiddenHashes.IsEmpty())
          hiddenHashes += wxT(" ");
        hiddenHashes += organs[organI]->GetOrganHash();
      }
    r_config.ToolbarHiddenOrgans(hiddenHashes);
    UpdateOptionalTools();
    UpdateLayout(true);
  }
}

void GOAppWindow::ApplyStatusBar() {
  wxStatusBar *pStatusBar = GetStatusBar();

  if (r_config.IsStatusBarShown() && !pStatusBar) {
    const int widths[] = {-3, -1};

    CreateStatusBar(N_STATUS_FIELDS);
    SetStatusWidths(N_STATUS_FIELDS, widths);
    for (wxString &statusText : m_StatusTexts)
      statusText = wxEmptyString;
    UpdateStatusBar();
  } else if (!r_config.IsStatusBarShown() && pStatusBar) {
    SetStatusBar(nullptr);
    pStatusBar->Destroy();
  }
}

static wxString format_time(GOTime ms) {
  const long secs = (ms / 1000).ToLong();

  return wxString::Format(
    wxT("%ld:%02ld:%02ld"), secs / 3600, (secs / 60) % 60, secs % 60);
}

void GOAppWindow::UpdateStatusBar() {
  if (GetStatusBar())
    ShowMidiPlayerState();
}

void GOAppWindow::ShowMidiPlayerState() {
  GOMidiPlayer *pPlayer
    = p_OrganController ? p_OrganController->GetMidiPlayer() : nullptr;
  wxString texts[N_STATUS_FIELDS];

  if (pPlayer && !pPlayer->GetFileName().IsEmpty()) {
    const wxString name = wxFileName(pPlayer->GetFileName()).GetFullName();
    const GOTime length = pPlayer->GetLengthMs();
    const GOTime pos = pPlayer->GetPositionMs();
    wxString state;

    if (pPlayer->IsPaused())
      state = _("Paused");
    else if (pPlayer->IsPlaying())
      state = _("Playing");
    else
      state = _("Loaded");
    texts[0] = wxString::Format(wxT("%s: %s"), state, name);
    texts[1]
      = wxString::Format(wxT("%s / %s"), format_time(pos), format_time(length));
    if (length > 0)
      texts[1] += wxString::Format(
        wxT("  (%d%%)"), (int)(pos.ToDouble() * 100.0 / length.ToDouble()));
  } else
    texts[0] = p_OrganController ? _("No MIDI file loaded") : wxString();

  for (unsigned fieldI = 0; fieldI < N_STATUS_FIELDS; fieldI++)
    if (texts[fieldI] != m_StatusTexts[fieldI]) {
      m_StatusTexts[fieldI] = texts[fieldI];
      SetStatusText(texts[fieldI], fieldI);
    }
}

void GOAppWindow::OnViewOption(wxCommandEvent &event) {
  const int id = event.GetId();
  const int oldExtraHeight
    = p_ExtraToolBar ? p_ExtraToolBar->GetBestSize().GetHeight() : 0;

  switch (id) {
  case ID_VIEW_EMBED_PANEL:
    r_config.IsMainPanelEmbedded(!r_config.IsMainPanelEmbedded());
    if (mp_organ && p_OrganController) {
      mp_organ->ReopenMainPanel();
      UpdatePanelMenu();
    }
    UpdateLayout(true);
    break;
  case ID_VIEW_STATUSBAR:
    r_config.IsStatusBarShown(!r_config.IsStatusBarShown());
    ApplyStatusBar();
    UpdateLayout(false);
    break;
  case ID_VIEW_TB_FAVORITES_CUSTOMIZE:
    CustomizeFavoritesToolBar();
    break;
  default: {
    GOSettingBool *pSetting = nullptr;

    switch (id) {
    case ID_VIEW_TB_AUDIO_RECORDER:
      pSetting = &r_config.IsToolbarAudioRecorderShown;
      break;
    case ID_VIEW_TB_MIDI_RECORDER:
      pSetting = &r_config.IsToolbarMidiRecorderShown;
      break;
    case ID_VIEW_TB_MIDI_PLAYER:
      pSetting = &r_config.IsToolbarMidiPlayerShown;
      break;
    case ID_VIEW_TB_FAVORITES:
      pSetting = &r_config.IsToolbarFavoritesShown;
      break;
    }
    if (pSetting) {
      (*pSetting)(!(*pSetting)());
      UpdateOptionalTools();
      if (FindEmbeddedView()) {
        // keep the size of the organ panel: grow or shrink the window
        const int newExtraHeight
          = p_ExtraToolBar ? p_ExtraToolBar->GetBestSize().GetHeight() : 0;
        const wxSize client = GetClientSize();

        UpdateLayout(false);
        SetClientSize(
          std::max(client.GetWidth(), GetClientSize().GetWidth()),
          client.GetHeight() + newExtraHeight - oldExtraHeight);
        Layout();
      } else
        UpdateLayout(true);
    }
  }
  }
  r_config.Flush();
}

void GOAppWindow::OnUpdateViewOption(wxUpdateUIEvent &event) {
  switch (event.GetId()) {
  case ID_VIEW_EMBED_PANEL:
    event.Check(r_config.IsMainPanelEmbedded());
    break;
  case ID_VIEW_TB_AUDIO_RECORDER:
    event.Check(r_config.IsToolbarAudioRecorderShown());
    break;
  case ID_VIEW_TB_MIDI_RECORDER:
    event.Check(r_config.IsToolbarMidiRecorderShown());
    break;
  case ID_VIEW_TB_MIDI_PLAYER:
    event.Check(r_config.IsToolbarMidiPlayerShown());
    break;
  case ID_VIEW_TB_FAVORITES:
    event.Check(r_config.IsToolbarFavoritesShown());
    break;
  case ID_VIEW_TB_FAVORITES_CUSTOMIZE:
    event.Enable(r_config.IsToolbarFavoritesShown());
    break;
  case ID_VIEW_STATUSBAR:
    event.Check(r_config.IsStatusBarShown());
    break;
  }
}

GOButtonControl *GOAppWindow::GetToolbarButtonControl(int toolId) const {
  const wxChar *name = nullptr;

  switch (toolId) {
  case ID_TB_AUDIO_REC:
    name = wxT("AudioRecorderRecord");
    break;
  case ID_TB_AUDIO_STOP:
    name = wxT("AudioRecorderStop");
    break;
  case ID_TB_AUDIO_REC_RENAME:
    name = wxT("AudioRecorderRecordRename");
    break;
  case ID_TB_MIDI_REC:
    name = wxT("MidiRecorderRecord");
    break;
  case ID_TB_MIDI_STOP:
    name = wxT("MidiRecorderStop");
    break;
  case ID_TB_MIDI_REC_RENAME:
    name = wxT("MidiRecorderRecordRename");
    break;
  case ID_TB_PLAYER_PLAY:
    name = wxT("MidiPlayerPlay");
    break;
  case ID_TB_PLAYER_STOP:
    name = wxT("MidiPlayerStop");
    break;
  case ID_TB_PLAYER_PAUSE:
    name = wxT("MidiPlayerPause");
    break;
  }
  return name && p_OrganController ? p_OrganController->GetButtonControl(name)
                                   : nullptr;
}

void GOAppWindow::OnToolbarButton(wxCommandEvent &event) {
  // the same as clicking the button on the Recorder / Player panel
  if (GOButtonControl *pControl = GetToolbarButtonControl(event.GetId()))
    pControl->Push();
}

void GOAppWindow::OnUpdateToolbarButton(wxUpdateUIEvent &event) {
  GOButtonControl *pControl = GetToolbarButtonControl(event.GetId());

  event.Enable(pControl);
  if (event.IsCheckable())
    event.Check(pControl && pControl->IsDisplayed());
}

void GOAppWindow::OnToolbarFavorite(wxCommandEvent &event) {
  const unsigned buttonI = event.GetId() - ID_TB_FAV_FIRST;

  if (buttonI < m_FavoriteOrganHashes.size()) {
    const wxString hash = m_FavoriteOrganHashes[buttonI];

    // Loading an organ may rebuild the toolbar together with this button,
    // so do it after the button event has been processed
    CallAfter([this, hash]() {
      for (const GOOrgan *pOrgan : r_config.GetOrganList())
        if (pOrgan->GetOrganHash() == hash) {
          Open(*pOrgan);
          break;
        }
    });
  }
}

void GOAppWindow::OnUpdateToolbarFavorite(wxUpdateUIEvent &event) {
  const unsigned buttonI = event.GetId() - ID_TB_FAV_FIRST;
  const bool isExisting = buttonI < m_FavoriteOrganHashes.size();

  // the button of the organ already loaded is disabled
  event.Enable(
    isExisting
    && !(
      p_OrganController
      && m_FavoriteOrganHashes[buttonI]
        == p_OrganController->GetOrganInfo().GetOrganHash()));
}

GOLogicalRect GOAppWindow::GetPosSize() const {
  GOLogicalRect lRect;
  const wxRect gRect(GetRect());

  lRect.x = gRect.x;
  lRect.y = gRect.y;
  lRect.width = gRect.width;
  lRect.height = gRect.height;
  return lRect;
}

void GOAppWindow::SetPosSize(const GOLogicalRect &lRect) {
  // place a just created embedded organ panel first, so that the size limits
  // below are already the ones with the panel
  UpdateLayout(false);

  const bool isEmbedded = FindEmbeddedView();

  // With an embedded organ panel, the size stored when the panel was last
  // shown is used (UpdateLayout has applied it), not the organ's one
  if (
    lRect.width && lRect.height // settings are valid
    && !(isEmbedded && r_config.GetEmbeddedWindowRect().height)) {
    wxRect rect(lRect.x, lRect.y, lRect.width, lRect.height);

    if (isEmbedded && rect.height < GetSize().GetHeight() / 2) {
      // the saved size is a toolbar-only one (from the time the panel was not
      // embedded): keep the size fitted to the panel, use only the position
      rect.width = std::max(rect.width, GetSize().GetWidth());
      rect.height = GetSize().GetHeight();
    }
    ApplyRect(rect);
  }
}

void GOAppWindow::ApplyRect(wxRect rect) {
  const wxSize minSize(GetMinSize());
  const wxSize maxSize(GetMaxSize());

  // a limit of wxDefaultCoord means no limit
  if (minSize.GetWidth() > 0 && rect.width < minSize.GetWidth())
    rect.width = minSize.GetWidth();
  if (maxSize.GetWidth() > 0 && rect.width > maxSize.GetWidth())
    rect.width = maxSize.GetWidth();
  if (minSize.GetHeight() > 0 && rect.height < minSize.GetHeight())
    rect.height = minSize.GetHeight();
  if (maxSize.GetHeight() > 0 && rect.height > maxSize.GetHeight())
    rect.height = maxSize.GetHeight();
  SetSize(rect);
}

void GOAppWindow::SaveEmbeddedWindowState() {
  const bool isMaximized = IsMaximized();

  r_config.SetEmbeddedWindowRect(
    isMaximized ? m_EmbeddedNormalRect : GetPosSize());
  r_config.SetEmbeddedWindowMaximized(isMaximized);
  r_config.Flush();
}

void GOAppWindow::UpdateReleaseLength(unsigned releaseLength) {
  int releaseLengthIndex = releaseLength / 50;

  if (p_OrganController && p_OrganController->GetReleaseTail() != releaseLength)
    p_OrganController->SetReleaseTail(releaseLength);
  if (m_ReleaseLength->GetSelection() != releaseLengthIndex)
    m_ReleaseLength->SetSelection(releaseLengthIndex);
}

void GOAppWindow::UpdateVolumeControlWithSettings() {
  m_isMeterReady = false;
  if (AdjustVolumeControlWithSettings())
    UpdateSize();
  m_isMeterReady = true;
}

void GOAppWindow::Init(const wxString &filename, bool isGuiOnly) {
  if (r_config.CheckForUpdatesAtStartup()) {
    // Start update checker thread that will fire events to this frame
    m_UpdateCheckerThread = GOUpdateChecker::StartThread(
      GOUpdateChecker::CheckReason::STARTUP, this);
  }

  m_IsGuiOnly = isGuiOnly;
  Show(true);

  SettingsReasons settingsReasons;

  r_SoundSystem.SetLogSoundErrorMessages(false);

  bool soundProblems = !EnsureSoundMidiOpen();

  if (soundProblems)
    settingsReasons.push_back(GOSettingsReason(
      r_SoundSystem.getLastErrorMessage(), GOSettingsDialog::PAGE_AUDIO));
  r_SoundSystem.SetLogSoundErrorMessages(true);

  bool midiProblems
    = !r_MidiSystem.HasActiveDevice() && r_config.IsToCheckMidiOnStart();

  if (!soundProblems && midiProblems)
    settingsReasons.push_back(GOSettingsReason(
      _("No active MIDI input devices"), GOSettingsDialog::PAGE_MIDI_DEVICES));

  if (soundProblems || midiProblems) {
    wxCommandEvent event(wxEVT_COMMAND_MENU_SELECTED, ID_SETTINGS);

    SettingsReasons *const pReasons = new SettingsReasons(settingsReasons);

    event.SetClientData(pReasons);
    GetEventHandler()->AddPendingEvent(event);
  }

  GOArchiveManager manager(r_config, r_config.OrganCachePath());

  manager.RegisterPackageDirectory(r_config.GetPackageDirectory());
  manager.RegisterPackageDirectory(r_config.OrganPackagePath());

  // Remove demo organs that have been registered from temporary (appimage)
  // directories and they are not more valid
  r_config.AddOrgansFromArchives();
  r_config.RemoveInvalidTmpOrgans();

  if (!filename.IsEmpty())
    SendLoadFile(filename);
  else
    switch (r_config.LoadLastFile()) {
    case GOInitialLoadType::LOAD_LAST_USED:
      LoadLastOrgan();
      break;

    case GOInitialLoadType::LOAD_FIRST:
      LoadFirstOrgan();
      break;

    case GOInitialLoadType::LOAD_NONE:
      break;
    }

  m_listener.SetCallback(this);
  GOCacheCleaner clean(r_config);
  clean.Cleanup();
}

void GOAppWindow::OnBeforeSoundClose() { EnsureOrganStopped(); }

bool GOAppWindow::EnsureSoundMidiOpen() {
  const bool wasOpen = r_SoundSystem.IsOpen();
  const bool isOpen = r_SoundSystem.AssureSoundIsOpen();

  if (!wasOpen && isOpen)
    r_MidiSystem.Open();
  return isOpen;
}

void GOAppWindow::EnsureSoundMidiClosed() {
  r_SoundSystem.AssureSoundIsClosed();
}

void GOAppWindow::EnsureOrganStartedIfReady() {
  if (
    p_OrganController && r_SoundSystem.IsOpen()
    && !p_OrganController->IsOrganStarted())
    p_OrganController->StartOrgan(r_SoundSystem, r_MidiSystem);
}

void GOAppWindow::EnsureOrganStopped() {
  if (p_OrganController && p_OrganController->IsOrganStarted())
    p_OrganController->StopOrgan(r_SoundSystem);
}

bool GOAppWindow::CloseOrgan(bool isForce) {
  bool isClosed = true;

  if (mp_organ) {
    if (p_OrganController && p_OrganController->IsOrganModified()) {
      int choice = isForce ? wxYES
                           : wxMessageBox(
                             _("The organ settings have been modified\n"
                               "Do you want to save them?"),
                             _("Save organ settings"),
                             wxYES_NO | wxCANCEL | wxCENTRE,
                             this);

      switch (choice) {
      case wxYES:
        isClosed = p_OrganController->Save();
        break;
      case wxCANCEL:
        isClosed = false;
        break;
      }
    }

    if (isClosed) {
      GOMutexLocker m_locker(m_mutex, true);

      if (m_locker.IsLocked()) {
        EnsureOrganStopped();
        p_OrganController->SetModificationListener(nullptr);
        p_OrganController = nullptr;
        mp_organ.reset();
        UpdatePanelMenu();
        UpdateLayout(false);
      } else
        isClosed = false;
    }
  }
  return isClosed;
}

void GOAppWindow::LoadOrgan(const GOOrgan &organ, const wxString &cmb) {
  if (mp_organ) {
    GOProgressDialog dlg;

    /*
     * GOGuiOrgan::LoadOrgan() destroys the current controller before it builds
     * the new one, so the raw pointer must be cleared before that destruction.
     * Clearing it before StopOrgan() as well keeps the retiring controller
     * invisible for the whole teardown. StopOrgan() logs and waits, and
     * historically log handling could re-enter the event loop (issue #2606),
     * so handlers such as OnMeters() or OnUpdateLoaded() must not see the
     * controller that is being retired.
     */
    GOOrganController *const pOldController = p_OrganController;

    p_OrganController = nullptr;
    if (pOldController && pOldController->IsOrganStarted())
      pOldController->StopOrgan(r_SoundSystem);

    p_OrganController = mp_organ->LoadOrgan(organ, cmb, m_IsGuiOnly, dlg);
    OnIsModifiedChanged(false);

    if (p_OrganController)
      p_OrganController->SetModificationListener(this);
    EnsureOrganStartedIfReady();
    UpdateLayout(false);
    if (r_config.IsToolbarFavoritesShown())
      // the list of the organs may have changed
      CallAfter([this]() {
        UpdateOptionalTools();
        UpdateLayout(false);
      });
  }
}

void GOAppWindow::Open(const GOOrgan &organ) {
  if (CloseOrgan(false)) {
    GOMutexLocker m_locker(m_mutex, true);

    if (m_locker.IsLocked()) {
      mp_organ = std::make_unique<GOGuiOrgan>(this, r_config, r_MidiSystem);
      LoadOrgan(organ);
    }
  }
}

void GOAppWindow::OnPanel(wxCommandEvent &event) {
  unsigned no = event.GetId() - ID_PANEL_FIRST;

  if (mp_organ && no < mp_organ->GetPanelCount())
    mp_organ->ShowPanel(no);
  UpdateLayout(false);
}

void GOAppWindow::OnIsModifiedChanged(bool modified) {
  if (p_OrganController)
    UpdateReleaseLength(p_OrganController->GetReleaseTail());
  UpdatePanelMenu();
}

void GOAppWindow::UpdatePanelMenu() {
  unsigned panelcount = mp_organ ? mp_organ->GetPanelCount() : 0;
  panelcount = std::min(panelcount, (unsigned)(ID_PANEL_LAST - ID_PANEL_FIRST));

  while (m_panel_menu->GetMenuItemCount() > 0)
    m_panel_menu->Destroy(
      m_panel_menu->FindItemByPosition(m_panel_menu->GetMenuItemCount() - 1));

  for (unsigned i = 0; i < panelcount; i++) {
    GOGUIPanel *panel = mp_organ->GetPanel(i);
    wxMenu *menu = NULL;
    if (panel->GetGroupName() == wxEmptyString)
      menu = m_panel_menu;
    else {
      for (unsigned j = 0; j < m_panel_menu->GetMenuItemCount(); j++) {
        wxMenuItem *it = m_panel_menu->FindItemByPosition(j);
        if (it->GetItemLabel() == panel->GetGroupName() && it->GetSubMenu())
          menu = it->GetSubMenu();
      }
      if (!menu) {
        menu = new wxMenu();
        m_panel_menu->AppendSubMenu(menu, panel->GetGroupName());
      }
    }
    wxMenuItem *item = menu->AppendCheckItem(ID_PANEL_FIRST + i, wxT("_"));
    item->SetItemLabel(panel->GetName());
    item->Check(
      mp_organ->WindowExists(GOGuiOrgan::PANEL, panel) ? true : false);
  }
}

void GOAppWindow::UpdateFavoritesMenu() {
  while (m_favorites_menu->GetMenuItemCount() > 0)
    m_favorites_menu->Destroy(m_favorites_menu->FindItemByPosition(
      m_favorites_menu->GetMenuItemCount() - 1));

  const ptr_vector<GOOrgan> &organs = r_config.GetOrganList();
  for (unsigned i = 0;
       i < organs.size() && i <= ID_LOAD_FAV_LAST - ID_LOAD_FAV_FIRST;
       i++) {
    m_favorites_menu->AppendCheckItem(
      ID_LOAD_FAV_FIRST + i,
      wxString::Format(
        _("&%d: %s"), (i + 1) % 10, organs[i]->GetUITitle().c_str()));
  }
}

void GOAppWindow::UpdateRecentMenu() {
  while (m_recent_menu->GetMenuItemCount() > 0)
    m_recent_menu->Destroy(
      m_recent_menu->FindItemByPosition(m_recent_menu->GetMenuItemCount() - 1));

  std::vector<const GOOrgan *> organs = r_config.GetLRUOrganList();
  for (unsigned i = 0;
       i < organs.size() && i <= ID_LOAD_LRU_LAST - ID_LOAD_LRU_FIRST;
       i++) {
    m_recent_menu->AppendCheckItem(
      ID_LOAD_LRU_FIRST + i,
      wxString::Format(
        _("&%d: %s"), (i + 1) % 10, organs[i]->GetUITitle().c_str()));
  }
}

void GOAppWindow::UpdateTemperamentMenu() {
  wxString temperament = wxEmptyString;
  if (p_OrganController)
    temperament = p_OrganController->GetTemperament();

  while (m_temperament_menu->GetMenuItemCount() > 0)
    m_temperament_menu->Destroy(m_temperament_menu->FindItemByPosition(
      m_temperament_menu->GetMenuItemCount() - 1));

  for (unsigned i = 0; i < r_config.GetTemperaments().GetTemperamentCount()
       && i < ID_TEMPERAMENT_LAST - ID_TEMPERAMENT_0;
       i++) {
    const GOTemperament &t = r_config.GetTemperaments().GetTemperament(i);
    wxMenu *menu;
    wxString group = t.GetGroupTitle();
    if (group == wxEmptyString)
      menu = m_temperament_menu;
    else {
      menu = NULL;
      for (unsigned j = 0; j < m_temperament_menu->GetMenuItemCount(); j++) {
        wxMenuItem *it = m_temperament_menu->FindItemByPosition(j);
        if (it->GetItemLabel() == group && it->GetSubMenu())
          menu = it->GetSubMenu();
      }
      if (!menu) {
        menu = new wxMenu();
        m_temperament_menu->AppendSubMenu(menu, group);
      }
    }
    wxMenuItem *e = menu->Append(
      ID_TEMPERAMENT_0 + i, t.GetTitle(), wxEmptyString, wxITEM_CHECK);
    e->Enable(p_OrganController);
    e->Check(t.GetName() == temperament);
  }
}

void GOAppWindow::OnSize(wxSizeEvent &event) {
  // the extra toolbar and the embedded organ panel are in p_MainSizer
  Layout();
  if (m_HadEmbeddedView && !IsMaximized() && !IsIconized())
    // the size to restore after maximizing
    m_EmbeddedNormalRect = GetPosSize();
}

void GOAppWindow::OnMeters(wxCommandEvent &event) {
  if (m_isMeterReady) {
    const std::vector<float> vals = p_OrganController
      ? p_OrganController->GetMeterInfo()
      : std::vector<float>(1, 0.0f);

    if (vals.size() == m_VolumeGauge.size() + 1) {
      m_SamplerUsage->SetValue(33 * vals[0]);
      for (unsigned i = 1; i < vals.size(); i++)
        m_VolumeGauge[i - 1]->SetValue(lrint(32.50000000000001 * vals[i]));
      if (event.GetInt()) {
        for (unsigned i = 0; i < m_VolumeGauge.size(); i++)
          m_VolumeGauge[i]->ResetClip();
        m_SamplerUsage->ResetClip();
      }
    }
  }
}

void GOAppWindow::OnUpdateLoaded(wxUpdateUIEvent &event) {
  if (ID_PRESET_0 <= event.GetId() && event.GetId() <= ID_PRESET_LAST) {
    event.Check(r_config.Preset() == (unsigned)(event.GetId() - ID_PRESET_0));
    return;
  }

  if (event.GetId() == ID_AUDIO_MEMSET)
    event.Check(
      p_OrganController && p_OrganController->GetSetter()
      && p_OrganController->GetSetter()->GetState().isSetActive);
  else if (event.GetId() == ID_ORGAN_EDIT)
    event.Check(
      mp_organ && mp_organ->WindowExists(GOGuiOrgan::ORGAN_DIALOG, NULL));
  else if (event.GetId() == ID_MIDI_LIST)
    event.Check(
      mp_organ && mp_organ->WindowExists(GOGuiOrgan::MIDI_LIST, NULL));
  else if (event.GetId() == ID_STOPS)
    event.Check(mp_organ && mp_organ->WindowExists(GOGuiOrgan::STOPS, NULL));
  else if (event.GetId() == ID_MIDI_LIST)
    event.Check(m_MidiMonitor);

  if (event.GetId() == ID_FILE_CACHE_DELETE)
    event.Enable(p_OrganController && p_OrganController->CachePresent());
  else if (event.GetId() == ID_FILE_CACHE)
    event.Enable(p_OrganController && p_OrganController->IsCacheable());
  else if (event.GetId() == ID_MIDI_MONITOR)
    event.Enable(true);
  else
    event.Enable(
      p_OrganController
      && (event.GetId() == ID_FILE_REVERT ? p_OrganController->IsCustomized() : true));
}

void GOAppWindow::OnPreset(wxCommandEvent &event) {
  unsigned id = event.GetId() - ID_PRESET_0;
  if (id == r_config.Preset())
    return;
  r_config.Preset(id);
  if (mp_organ)
    ProcessCommand(ID_FILE_RELOAD);
}

void GOAppWindow::OnTemperament(wxCommandEvent &event) {
  unsigned id = event.GetId() - ID_TEMPERAMENT_0;

  if (
    p_OrganController && id < r_config.GetTemperaments().GetTemperamentCount())
    p_OrganController->SetTemperament(
      r_config.GetTemperaments().GetTemperament(id).GetName());
}

void GOAppWindow::OnLoadFile(wxCommandEvent &event) {
  GOOrgan *pOrgan = (GOOrgan *)event.GetClientData();

  if (!m_InSettings) {
    Open(*pOrgan);
    delete pOrgan;
  } else
    SetEventAfterSettings(event.GetEventType(), event.GetId(), pOrgan);
}

void GOAppWindow::OnLoadFavorite(wxCommandEvent &event) {
  unsigned id = event.GetId() - ID_LOAD_FAV_FIRST;
  const GOOrgan &organ = *r_config.GetOrganList()[id];
  Open(organ);
}

void GOAppWindow::OnLoadRecent(wxCommandEvent &event) {
  unsigned id = event.GetId() - ID_LOAD_LRU_FIRST;
  const GOOrgan &organ = *r_config.GetLRUOrganList()[id];
  Open(organ);
}

void GOAppWindow::OnLoad(wxCommandEvent &event) {
  GOSelectOrganDialog dlg(this, r_config);

  if (dlg.ShowModal() == wxID_OK)
    Open(*dlg.GetSelection());
}

void GOAppWindow::OnOpen(wxCommandEvent &event) {
  wxFileDialog dlg(
    this,
    _("Open organ"),
    r_config.OrganPath(),
    wxEmptyString,
    GOStdFileName::getOdfDlgWildcard(),
    wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() == wxID_OK) {
    Open(GOOrgan(dlg.GetPath()));
  }
}

void GOAppWindow::OnInstall(wxCommandEvent &event) {
  wxFileDialog dlg(
    this,
    _("Install organ package"),
    r_config.OrganPath(),
    wxEmptyString,
    GOStdFileName::getPackageDlgWildcard(),
    wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() == wxID_OK)
    if (InstallOrganPackage(dlg.GetPath())) {
      GOMessageBox(
        _("The organ package has been registered"),
        _("Install organ package"),
        wxOK,
        this);
      r_config.Flush();
    }
}

void GOAppWindow::OnImportCombinations(wxCommandEvent &event) {
  if (p_OrganController) {
    wxFileDialog dlg(
      this,
      _("Import Combinations"),
      p_OrganController->GetCombinationsDir(),
      wxEmptyString,
      _("Combinations files (*.yaml)|*.yaml|Settings files (*.cmb)|*.cmb"),
      wxFD_OPEN | wxFD_FILE_MUST_EXIST);

    if (dlg.ShowModal() == wxID_OK)
      p_OrganController->LoadCombination(dlg.GetPath());
  }
}

void GOAppWindow::OnExportCombinations(wxCommandEvent &event) {
  if (p_OrganController) {
    const wxString organCmbDir = p_OrganController->GetCombinationsDir();

    wxFileName::Mkdir(organCmbDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

    wxFileDialog dlg(
      this,
      _("Export Combinations"),
      organCmbDir,
      wxEmptyString,
      _("Combination files (*.yaml)|*.yaml"),
      wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (dlg.ShowModal() == wxID_OK) {
      wxString exportedFilePath = dlg.GetPath();

      if (!exportedFilePath.EndsWith(wxT(".yaml"), NULL))
        exportedFilePath += wxT(".yaml");
      const wxString errMsg
        = p_OrganController->ExportCombination(exportedFilePath);

      if (!errMsg.IsEmpty())
        GOMessageBox(
          wxString::Format(
            _("Failed to export combinations to '%s': %s"),
            exportedFilePath,
            errMsg),
          _("Error"),
          wxOK | wxICON_ERROR,
          this);
    }
  }
}

void GOAppWindow::OnImportSettings(wxCommandEvent &event) {
  if (p_OrganController) {
    wxFileDialog dlg(
      this,
      _("Import Settings"),
      r_config.ExportImportPath(),
      wxEmptyString,
      _("Settings files (*.cmb)|*.cmb"),
      wxFD_OPEN | wxFD_FILE_MUST_EXIST);

    if (dlg.ShowModal() == wxID_OK) {
      GOOrgan organ = p_OrganController->GetOrganInfo();
      GOMutexLocker m_locker(m_mutex, true);

      if (m_locker.IsLocked()) {
        LoadOrgan(organ, dlg.GetPath());
      }
    }
  }
}

void GOAppWindow::OnExport(wxCommandEvent &event) {
  if (p_OrganController) {
    wxFileDialog dlg(
      this,
      _("Export Settings"),
      r_config.ExportImportPath(),
      wxEmptyString,
      _("Settings files (*.cmb)|*.cmb"),
      wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (dlg.ShowModal() == wxID_OK) {
      wxString exportedFilePath = dlg.GetPath();
      if (!exportedFilePath.EndsWith(wxT(".cmb"), NULL))
        exportedFilePath += wxT(".cmb");
      if (!p_OrganController->Save(exportedFilePath))
        GOMessageBox(
          wxString::Format(
            _("Failed to export settings to '%s'"), exportedFilePath.c_str()),
          _("Error"),
          wxOK | wxICON_ERROR,
          this);
    }
  }
}

void GOAppWindow::OnSave(wxCommandEvent &event) {
  if (p_OrganController && !p_OrganController->Save())
    GOMessageBox(
      _("Failed to save the organ setting"),
      _("Error"),
      wxOK | wxICON_ERROR,
      this);
}

wxString formatSize(wxLongLong &size) {
  double n = (double)size.ToLong();
  const wxString sizes[] = {
    wxTRANSLATE("KB"), wxTRANSLATE("MB"), wxTRANSLATE("GB"), wxTRANSLATE("TB")};
  int i;

  for (i = 0; i < 3; i++) {
    n /= 1024.0;
    if (n < 1024.0)
      break;
  }
  return wxString::Format(wxT("%.2f %s"), n, wxGetTranslation(sizes[i]));
}

void GOAppWindow::OnCache(wxCommandEvent &event) {
  bool res = true;
  GOMutexLocker m_locker(m_mutex, true);

  if (!m_locker.IsLocked())
    return;

  GOProgressDialog dlg;

  if (p_OrganController)
    res = p_OrganController->UpdateCache(r_config.CompressCache(), dlg);
  if (!res) {
    wxLogError(_("Creating the cache failed"));
    GOMessageBox(
      _("Creating the cache failed"), _("Error"), wxOK | wxICON_ERROR, this);
  }
}

void GOAppWindow::OnCacheDelete(wxCommandEvent &event) {
  if (p_OrganController)
    p_OrganController->DeleteCache();
}

void GOAppWindow::OnReload(wxCommandEvent &event) {
  if (p_OrganController) {
    GOOrgan organ = p_OrganController->GetOrganInfo();

    if (CloseOrgan(false))
      Open(organ);
  }
}

void GOAppWindow::OnMenuClose(wxCommandEvent &event) {
  if (mp_organ)
    CloseOrgan(false);
}

bool GOAppWindow::CloseProgram(bool isForce) {
  if (m_UpdateCheckerThread) {
    // Stop update checking so that we can safely destruct the thread
    m_UpdateCheckerThread->Stop();
  }

  bool isClosed = CloseOrgan(isForce);

  if (isClosed)
    Destroy();
  return isClosed;
}

void GOAppWindow::OnExit(wxCommandEvent &event) { CloseProgram(); }

void GOAppWindow::OnCloseWindow(wxCloseEvent &event) {
  CloseProgram(!event.CanVeto());
}

void GOAppWindow::OnRevert(wxCommandEvent &event) {
  if (
    wxMessageBox(
      _("Any customizations you have saved to this\norgan definition file "
        "will be lost!\n\nReset to defaults and reload?"),
      _("GrandOrgue"),
      wxYES_NO | wxICON_EXCLAMATION,
      this)
    == wxYES) {
    if (p_OrganController) {
      p_OrganController->DeleteSettings();
      LoadOrgan(p_OrganController->GetOrganInfo());
    }
  }
}

void GOAppWindow::OnProperties(wxCommandEvent &event) {
  if (p_OrganController) {
    GOPropertiesDialog dlg(p_OrganController, this);
    dlg.ShowModal();
  }
}

void GOAppWindow::OnAudioPanic(wxCommandEvent &WXUNUSED(event)) {
  // EnsureOrganStopped() is called via OnBeforeSoundClose callback
  EnsureSoundMidiClosed();
  EnsureSoundMidiOpen();
  EnsureOrganStartedIfReady();
}

void GOAppWindow::OnMidiMonitor(wxCommandEvent &WXUNUSED(event)) {
  m_MidiMonitor = !m_MidiMonitor;
}

void GOAppWindow::OnMidiLoad(wxCommandEvent &WXUNUSED(event)) {
  wxFileDialog dlg(
    this,
    _("Load MIDI file"),
    r_config.MidiPlayerPath(),
    wxEmptyString,
    _("MID files (*.mid)|*.mid"),
    wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() == wxID_OK) {
    if (p_OrganController)
      // asks the user which MIDI channel mapping to use, only called by
      // GOOrganController/GOMidiPlayer when the loaded file actually needs
      // one chosen; this is the only place allowed to own the GUI dialog
      p_OrganController->LoadMIDIFile(
        dlg.GetPath(),
        [this](
          bool isMidiInputNumberMappingUsable,
          GOConfig::MidiFileChannelMapping defaultMapping)
          -> std::optional<GOConfig::MidiFileChannelMapping> {
          GOMidiChannelMappingDialog chooserDlg(
            this, r_config, isMidiInputNumberMappingUsable, defaultMapping);

          return chooserDlg.ShowModal() == wxID_OK
            ? std::optional(chooserDlg.GetSelectedMapping())
            : std::nullopt;
        });
  }
}

void GOAppWindow::OnAudioMemset(wxCommandEvent &WXUNUSED(event)) {
  if (p_OrganController)
    p_OrganController->GetSetter()->ToggleSetter();
}

void GOAppWindow::SetEventAfterSettings(
  wxEventType eventType, int eventId, GOOrgan *pOrganFile) {
  if (p_AfterSettingsEventOrgan)
    delete p_AfterSettingsEventOrgan;
  m_AfterSettingsEventType = eventType;
  m_AfterSettingsEventId = eventId;
  p_AfterSettingsEventOrgan = pOrganFile;
}

void GOAppWindow::OnSettings(wxCommandEvent &event) {
  m_InSettings = true;

  bool isToContinue = true; // will GO continue running? Otherwise it will exit
  SettingsReasons *const pReasons = (SettingsReasons *)event.GetClientData();
  GOSettingsDialog dialog(
    this, r_config, r_SoundSystem, r_MidiSystem, pReasons);

  if (dialog.ShowModal() == wxID_OK) {
    GOArchiveManager manager(r_config, r_config.OrganCachePath());
    manager.RegisterPackageDirectory(r_config.OrganPackagePath());

    UpdateVolumeControlWithSettings();
    r_config.SetMainWindowRect(GetPosSize());

    // because the sound settings might be changed, close sound.
    // EnsureOrganStopped() is called via OnBeforeSoundClose callback.
    // It will reopened later
    EnsureSoundMidiClosed();

    r_config.Flush();
    if (
      dialog.NeedRestart()
      && wxMessageBox(
           "Some settings changes effect after GrandOrgue "
           "restarts.\n\nWould you like to restart now?",
           "GrandOrgue",
           wxYES_NO | wxICON_QUESTION,
           this)
        == wxYES) {
      r_app.SetToRestartAfterExit();
      SetEventAfterSettings(wxEVT_COMMAND_MENU_SELECTED, ID_FILE_EXIT);
      isToContinue = false;
    } else if (
      dialog.NeedReload() && p_OrganController
      && wxMessageBox(
           _("Some changed settings effect unless the sample "
             "set is reloaded.\n\nWould you like to reload "
             "the sample set now?"),
           _("GrandOrgue"),
           wxYES_NO | wxICON_QUESTION,
           this)
        == wxYES) {
      SetEventAfterSettings(wxEVT_COMMAND_MENU_SELECTED, ID_FILE_RELOAD);
    }
  }
  if (pReasons)
    delete pReasons;

  // The sound might be closed in the settings dialog (for obtaining the list of
  // devices) or later if the settings were changed
  if (isToContinue) {
    EnsureSoundMidiOpen();
    EnsureOrganStartedIfReady();
  }

  if (m_AfterSettingsEventType != wxEVT_NULL) {
    wxCommandEvent event(m_AfterSettingsEventType, m_AfterSettingsEventId);

    if (p_AfterSettingsEventOrgan)
      event.SetClientData(p_AfterSettingsEventOrgan);
    GetEventHandler()->AddPendingEvent(event);
    p_AfterSettingsEventOrgan = NULL;
    m_AfterSettingsEventType = wxEVT_NULL;
  }
  m_InSettings = false;
}

void GOAppWindow::OnAudioState(wxCommandEvent &WXUNUSED(event)) {
  GOMessageBox(r_SoundSystem.getState(), _("Sound output"), wxOK, this);
}

void GOAppWindow::OnOrganSettings(wxCommandEvent &event) {
  if (mp_organ)
    mp_organ->ShowOrganSettingsDialog();
}

void GOAppWindow::OnMidiList(wxCommandEvent &event) {
  if (mp_organ)
    mp_organ->ShowMidiList();
}

void GOAppWindow::OnStops(wxCommandEvent &event) {
  if (mp_organ)
    mp_organ->ShowStops();
}

void GOAppWindow::OnHelp(wxCommandEvent &event) {
  GOHelpRequestor::DisplayHelp(_("User Interface"), false);
}

void GOAppWindow::OnSettingsVolume(wxCommandEvent &event) {
  if (p_OrganController)
    p_OrganController->SetGain(m_Volume->GetValue());
}

void GOAppWindow::OnSettingsPolyphony(wxCommandEvent &event) {
  long n = m_Polyphony->GetValue();

  r_config.PolyphonyLimit(n);
  if (p_OrganController)
    p_OrganController->SetHardPolyphony(n);
  m_SamplerUsage->ResetClip();
}

void GOAppWindow::OnSettingsMemoryEnter(wxCommandEvent &event) {
  long n = m_SetterPosition->GetValue();

  if (p_OrganController)
    p_OrganController->GetSetter()->SetPosition(n);
}

void GOAppWindow::OnSettingsMemory(wxCommandEvent &event) {
  long n = m_SetterPosition->GetValue();

  if (p_OrganController)
    p_OrganController->GetSetter()->UpdatePosition(n);
}

void GOAppWindow::OnSettingsTranspose(wxCommandEvent &event) {
  if (p_OrganController) {
    long n = m_Transpose->GetValue();

    r_config.Transpose(n);
    p_OrganController->GetSetter()->SetTranspose(n);
  }
}

void GOAppWindow::OnSettingsReleaseLength(wxCommandEvent &event) {
  UpdateReleaseLength(m_ReleaseLength->GetSelection() * 50);
}

void GOAppWindow::OnHelpAbout(wxCommandEvent &event) { DoSplash(false); }

void GOAppWindow::DoSplash(bool timeout) { GOSplash::DoSplash(timeout, this); }

void GOAppWindow::OnMenuOpen(wxMenuEvent &event) {
  DoMenuUpdates(event.GetMenu());
  if (event.GetMenu() == m_panel_menu)
    UpdatePanelMenu();
  if (event.GetMenu() == m_file_menu)
    UpdateFavoritesMenu();
  if (event.GetMenu() == m_file_menu)
    UpdateRecentMenu();
  if (event.GetMenu() == m_audio_menu)
    UpdateTemperamentMenu();
  event.Skip();
}

void GOAppWindow::OnChangeTranspose(wxCommandEvent &event) {
  m_Transpose->SetValue(event.GetInt());
}

void GOAppWindow::OnChangeSetter(wxCommandEvent &event) {
  m_SetterPosition->SetValue(event.GetInt());
}

void GOAppWindow::OnChangeVolume(wxCommandEvent &event) {
  const int gain = event.GetInt();

  if (m_Volume->GetValue() != gain) // no echo while the user is typing
    m_Volume->SetValue(gain);

  /* the clip indicators clear on any real gain change, from any source;
     an icon click without a change keeps them - see the help text */
  for (auto *pGauge : m_VolumeGauge)
    pGauge->ResetClip();
}

void GOAppWindow::OnKeyCommand(wxKeyEvent &event) {
  int flags = wxACCEL_NORMAL;

  if (event.ControlDown())
    flags |= wxACCEL_CTRL;
  if (event.AltDown())
    flags |= wxACCEL_ALT;
  if (event.ShiftDown())
    flags |= wxACCEL_SHIFT;

  const int k = event.GetKeyCode();
  bool isProcessed = false;

  for (const auto &s : s_shortcuts) {
    if (s.mod == flags && s.key == k) {
      ProcessCommand(s.id);
      isProcessed = true;
      break;
    }
  }
  if (!isProcessed)
    event.Skip();
}

void GOAppWindow::OnMidiEvent(const GOMidiEvent &event) {
  if (m_MidiMonitor) {
    wxLogWarning(_("MIDI event: ") + event.ToString(r_MidiSystem.GetMidiMap()));
  }

  if (event.IsAllowedToReload()) {
    ptr_vector<GOOrgan> &organs = r_config.GetOrganList();
    for (auto pOrgan : organs) {
      GORegisteredOrgan *pO = dynamic_cast<GORegisteredOrgan *>(pOrgan);

      if (pO && pO->Match(event) && pO->IsUsable(r_config)) {
        SendLoadOrgan(*pO);
        break;
      }
    }
  }
}

void GOAppWindow::OnSetTitle(wxCommandEvent &event) {
  m_Label = event.GetString();
  if (m_Label == wxEmptyString)
    SetTitle(m_Title);
  else
    SetTitle(m_Title + _(" - ") + m_Label);
}

void GOAppWindow::OnMsgBox(wxMsgBoxEvent &event) {
  wxMessageBox(event.getText(), event.getTitle(), event.getStyle(), this);
}

void GOAppWindow::OnRenameFile(wxRenameFileEvent &event) {
  wxFileName filepath = event.getFilename();

  wxFileDialog dlg(
    this,
    _("Save as"),
    event.getDirectory(),
    event.getFilename(),
    event.getFilter(),
    wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dlg.ShowModal() == wxID_OK) {
    if (filepath.GetFullPath() != dlg.GetPath())
      go_rename_file(filepath.GetFullPath(), dlg.GetPath());
  } else
    wxRemoveFile(filepath.GetFullPath());

  go_sync_directory(filepath.GetPath());
}

void GOAppWindow::OnUpdateCheckingRequested(wxCommandEvent &event) {
  if (m_UpdateCheckerThread) {
    // Update checking is already in progress, ignore request
    return;
  }
  wxBeginBusyCursor();
  m_UpdateCheckerThread = GOUpdateChecker::StartThread(
    GOUpdateChecker::CheckReason::USER_REQUEST, this);
}

void GOAppWindow::OnUpdateCheckingCompletion(
  GOUpdateChecker::CompletionEvent &event) {
  // Remove update checker thread
  m_UpdateCheckerThread->Wait();
  m_UpdateCheckerThread = nullptr;

  // Handle result
  const GOUpdateChecker::Result &result = event.GetResult();
  if (result.checkReason == GOUpdateChecker::CheckReason::USER_REQUEST) {
    wxEndBusyCursor();
    if (result.successful) {
      if (result.updateAvailable) {
        GONewReleaseDialog dialog(
          this, r_config, event.GetResult().latestRelease);
        if (dialog.ShowModal() == wxID_OK) {
          r_config.Flush();
        }
      } else {
        wxMessageBox(
          _("You are using the latest GrandOrgue version"),
          _("Update checker"));
      }
    } else {
      wxMessageBox(
        _("Failed to check for updates: %s").Format(result.errorMessage));
    }
  } else if (
    result.checkReason == GOUpdateChecker::CheckReason::STARTUP
    && result.successful && result.updateAvailable) {
    m_StartupUpdateCheckerResult = result;
    wxMenu *updateAvailableMenu = new wxMenu();
    wxString versionChangeStr
      = wxString::Format("%s -> %s", APP_VERSION, result.latestRelease.version);
    updateAvailableMenu->Append(ID_SHOW_RELEASE_CHANGELOG, versionChangeStr);
    updateAvailableMenu->Append(
      ID_SHOW_RELEASE_CHANGELOG, _("&Show changelog"));
    updateAvailableMenu->Append(ID_DOWNLOAD_NEW_RELEASE, _("&Download"));
    wxMenuBar *menuBar = GetMenuBar();
    menuBar->Append(updateAvailableMenu, _("&Update available!"));
  }
}

void GOAppWindow::OnNewReleaseInfoRequested(wxCommandEvent &event) {
  GONewReleaseDialog dialog(
    this, r_config, m_StartupUpdateCheckerResult.latestRelease);
  if (dialog.ShowModal() == wxID_OK) {
    r_config.Flush();
  }
}

void GOAppWindow::OnNewReleaseDownload(wxCommandEvent &event) {
  GOUpdateChecker::OpenDownloadPageInBrowser();
}

bool GOAppWindow::InstallOrganPackage(wxString name) {
  GOArchiveManager manager(r_config, r_config.OrganCachePath());
  wxString result = manager.InstallPackage(name);
  if (result != wxEmptyString) {
    GOMessageBox(result, _("Error"), wxOK | wxICON_ERROR, this);
    return false;
  } else
    return true;
}

void GOAppWindow::LoadLastOrgan() {
  std::vector<const GOOrgan *> list = r_config.GetLRUOrganList();
  if (list.size() > 0)
    SendLoadOrgan(*list[0]);
}

void GOAppWindow::LoadFirstOrgan() {
  ptr_vector<GOOrgan> &list = r_config.GetOrganList();
  if (list.size() > 0)
    SendLoadOrgan(*list[0]);
}

void GOAppWindow::SendLoadFile(wxString filename) {
  wxFileName name = filename;
  if (name.GetExt() == wxT("orgue")) {
    if (InstallOrganPackage(filename))
      LoadLastOrgan();
  } else
    SendLoadOrgan(GOOrgan(filename));
}

void GOAppWindow::SendLoadOrgan(const GOOrgan &organ) {
  wxCommandEvent evt(wxEVT_LOADFILE, 0);
  evt.SetClientData(new GOOrgan(organ));
  GetEventHandler()->AddPendingEvent(evt);
}
