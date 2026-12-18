/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOAPPWINDOW_H
#define GOAPPWINDOW_H

#include <memory>
#include <vector>

#include <wx/frame.h>
#include <wx/timer.h>

#include "gui/size/GOResizable.h"
#include "help/GOHelpRequestor.h"
#include "midi/GOMidiListener.h"
#include "midi/events/GOMidiCallback.h"
#include "modification/GOModificationListener.h"
#include "sound/interfaces/GOSoundCloseListener.h"
#include "threading/GOMutex.h"
#include "updater/GOUpdateChecker.h"

class GOAudioGauge;
class GOButtonControl;
class GOConfig;
class GOGUIPanelView;
class GOGuiApp;
class GOGuiOrgan;
class GOMidiEvent;
class GOMidiSystem;
class GOOrgan;
class GOOrganController;
class GOProgressDialog;
class GOSoundSystem;
class wxBoxSizer;
class wxChoice;
class wxMsgBoxEvent;
class wxRenameFileEvent;
class wxSpinCtrl;
class wxToolBar;
class wxToolBarToolBase;

class GOAppWindow : public wxFrame,
                    private GOHelpRequestor,
                    public GOResizable,
                    protected GOMidiCallback,
                    private GOModificationListener,
                    private GOSoundCloseListener {
private:
  GOGuiApp &r_app;
  GOConfig &r_config;
  GOSoundSystem &r_SoundSystem;
  GOMidiSystem &r_MidiSystem;

  GOMutex m_mutex;

  wxMenu *m_file_menu;
  wxMenu *m_audio_menu;
  wxMenu *m_panel_menu;
  wxMenu *m_favorites_menu;
  wxMenu *m_recent_menu;
  wxMenu *m_temperament_menu;
  wxMenu *p_ViewMenu;

  // the number of the status bar fields: the MIDI file and its progress
  static constexpr unsigned N_STATUS_FIELDS = 2;

  std::unique_ptr<GOGuiOrgan> mp_organ;
  GOOrganController *p_OrganController;
  wxToolBar *m_ToolBar;
  // the main window content below the main toolbar: the optional extra
  // toolbar and the optional embedded organ panel
  wxBoxSizer *p_MainSizer;
  // the number of the tools of the main toolbar without the optional ones
  unsigned m_NBaseTools;
  // optional second toolbar row with the favorite organ buttons
  wxToolBar *p_ExtraToolBar;
  // the hashes of the organs of the favorite organ buttons, in button order
  std::vector<wxString> m_FavoriteOrganHashes;
  // whether the last layout had an embedded organ panel
  bool m_HadEmbeddedView;
  // the size of the window with the embedded organ panel when not maximized
  GOLogicalRect m_EmbeddedNormalRect;
  // refreshes the MIDI player state in the status bar
  wxTimer m_StatusTimer;
  // the texts shown in the status bar fields
  wxString m_StatusTexts[N_STATUS_FIELDS];
  GOAudioGauge *m_SamplerUsage;
  wxControl *m_VolumeControl;
  wxToolBarToolBase *m_VolumeControlTool;
  std::vector<GOAudioGauge *> m_VolumeGauge;
  wxSpinCtrl *m_Transpose;
  wxChoice *m_ReleaseLength;
  wxSpinCtrl *m_Polyphony;
  wxSpinCtrl *m_SetterPosition;
  wxSpinCtrl *m_Volume;
  GOMidiListener m_listener;
  wxString m_Title;
  wxString m_Label;
  bool m_MidiMonitor;
  bool m_isMeterReady;
  bool m_IsGuiOnly;
  std::unique_ptr<GOThread> m_UpdateCheckerThread;
  GOUpdateChecker::Result m_StartupUpdateCheckerResult;

  // to avoid event processing when the settings dialog is open
  bool m_InSettings;
  wxEventType m_AfterSettingsEventType;
  int m_AfterSettingsEventId;
  GOOrgan *p_AfterSettingsEventOrgan;

  // Updates ReleseLength in the model, in the config, and in the control
  void UpdateReleaseLength(unsigned releaseLength);
  void UpdatePanelMenu();
  void UpdateFavoritesMenu();
  void UpdateRecentMenu();
  void UpdateTemperamentMenu();
  bool AdjustVolumeControlWithSettings();
  void UpdateSize();
  void UpdateVolumeControlWithSettings();

  /** Sets the window position and size, kept within the size limits */
  void ApplyRect(wxRect rect);
  /** Stores the window size with the embedded organ panel in the settings */
  void SaveEmbeddedWindowState();
  /** @return the organ panel view embedded in the main window, or nullptr */
  GOGUIPanelView *FindEmbeddedView() const;
  /**
   * Places the embedded organ panel (if any) into the window layout and
   * adjusts the size limits of the main window.
   * @param isToFit resize the window to the natural size of its content
   */
  void UpdateLayout(bool isToFit = false);
  /**
   * Updates the optional recorder/player tools at the end of the main toolbar
   * and (re)creates the favorite organs toolbar according to the settings
   */
  void UpdateOptionalTools();
  /** Appends the enabled recorder/player tool groups to the toolbar */
  void AddRecorderPlayerTools(wxToolBar *tb);
  /** @return whether the organ is hidden from the favorite organs toolbar */
  bool IsOrganHiddenOnToolbar(const wxString &organHash) const;
  /**
   * Creates the favorite organs toolbar with a button for each organ that is
   * not hidden. Fills m_FavoriteOrganHashes
   * @return the new toolbar, a child of this window
   */
  wxToolBar *CreateFavoritesToolBar();
  /** Lets the user select the organs shown on the favorite organs toolbar */
  void CustomizeFavoritesToolBar();
  /** Shows or hides the status bar according to the settings */
  void ApplyStatusBar();
  /** Shows the state of the MIDI player in the status bar, if it is shown */
  void UpdateStatusBar();
  /** Shows the state of the MIDI player in the existing status bar */
  void ShowMidiPlayerState();
  /** @return the organ button control behind a toolbar tool, or nullptr */
  GOButtonControl *GetToolbarButtonControl(int toolId) const;

  /** Toggles a View menu option and applies it */
  void OnViewOption(wxCommandEvent &event);
  /** Shows the state of a View menu option */
  void OnUpdateViewOption(wxUpdateUIEvent &event);
  /** Pushes the organ button control behind a toolbar tool */
  void OnToolbarButton(wxCommandEvent &event);
  /** Enables a toolbar tool and shows the state of its button control */
  void OnUpdateToolbarButton(wxUpdateUIEvent &event);
  /** Loads the organ of a favorite organ button */
  void OnToolbarFavorite(wxCommandEvent &event);
  /** Disables the favorite organ button of the loaded organ */
  void OnUpdateToolbarFavorite(wxUpdateUIEvent &event);
  /** Refreshes the status bar periodically */
  void OnStatusTimer(wxTimerEvent &event) { UpdateStatusBar(); }

  /** GOSoundCloseListener: stops the organ before the sound system closes. */
  void OnBeforeSoundClose() override;

  /**
   * Opens the sound system. If the sound system transitions from closed to
   * open, also opens the MIDI system. Returns true if the sound system is
   * open after the call, false otherwise.
   */
  bool EnsureSoundMidiOpen();

  /**
   * Closes the sound system. The organ is stopped first via the
   * OnBeforeSoundClose callback.
   */
  void EnsureSoundMidiClosed();

  /**
   * Starts the organ if a controller is present, the sound system is open,
   * and the organ has not yet been started. Safe to call multiple times.
   */
  void EnsureOrganStartedIfReady();

  /**
   * Stops the organ if a controller is present and the organ is currently
   * started. Safe to call multiple times.
   */
  void EnsureOrganStopped();

  // Processes the organ model modification event:
  // updates some controls according the organ model changes
  void OnIsModifiedChanged(bool modified) override;

  void LoadOrgan(const GOOrgan &organ, const wxString &cmb = wxEmptyString);

  void OnMeters(wxCommandEvent &event);
  void OnLoadFile(wxCommandEvent &event);
  void OnLoad(wxCommandEvent &event);
  void OnLoadFavorite(wxCommandEvent &event);
  void OnLoadRecent(wxCommandEvent &event);
  void OnInstall(wxCommandEvent &event);
  void OnOpen(wxCommandEvent &event);
  void OnSave(wxCommandEvent &event);
  void OnMenuClose(wxCommandEvent &event);
  void OnExit(wxCommandEvent &event);
  void OnImportCombinations(wxCommandEvent &event);
  void OnExportCombinations(wxCommandEvent &event);
  void OnImportSettings(wxCommandEvent &event);
  void OnExport(wxCommandEvent &event);
  void OnCache(wxCommandEvent &event);
  void OnCacheDelete(wxCommandEvent &event);
  void OnReload(wxCommandEvent &event);
  void OnRevert(wxCommandEvent &event);
  void OnProperties(wxCommandEvent &event);

  void OnOrganSettings(wxCommandEvent &event);
  void OnMidiList(wxCommandEvent &event);
  void OnStops(wxCommandEvent &event);

  void OnAudioPanic(wxCommandEvent &event);
  void OnAudioMemset(wxCommandEvent &event);
  void OnAudioState(wxCommandEvent &event);

  void SetEventAfterSettings(
    wxEventType eventType, int eventId, GOOrgan *pOrganFile = NULL);

  void OnSettings(wxCommandEvent &event);
  void OnMidiLoad(wxCommandEvent &event);
  void OnMidiMonitor(wxCommandEvent &event);

  void OnPreset(wxCommandEvent &event);
  void OnTemperament(wxCommandEvent &event);
  void OnHelp(wxCommandEvent &event);
  void OnHelpAbout(wxCommandEvent &event);

  void OnSettingsVolume(wxCommandEvent &event);
  void OnSettingsPolyphony(wxCommandEvent &event);
  void OnSettingsMemory(wxCommandEvent &event);
  void OnSettingsMemoryEnter(wxCommandEvent &event);
  void OnSettingsTranspose(wxCommandEvent &event);
  void OnSettingsReleaseLength(wxCommandEvent &event);

  void OnKeyCommand(wxKeyEvent &event);
  void OnChangeTranspose(wxCommandEvent &event);
  void OnChangeSetter(wxCommandEvent &event);
  void OnChangeVolume(wxCommandEvent &event);
  void OnPanel(wxCommandEvent &event);

  void OnSize(wxSizeEvent &event);

  void OnMenuOpen(wxMenuEvent &event);
  void OnCloseWindow(wxCloseEvent &event);

  void OnMidiEvent(const GOMidiEvent &event) override;

  void OnUpdateLoaded(wxUpdateUIEvent &event);
  void OnSetTitle(wxCommandEvent &event);
  void OnMsgBox(wxMsgBoxEvent &event);
  void OnRenameFile(wxRenameFileEvent &event);

  void OnUpdateCheckingRequested(wxCommandEvent &event);
  void OnUpdateCheckingCompletion(GOUpdateChecker::CompletionEvent &event);
  void OnNewReleaseInfoRequested(wxCommandEvent &event);
  void OnNewReleaseDownload(wxCommandEvent &event);

  bool CloseOrgan(bool isForce = false);
  bool CloseProgram(bool isForce = false);
  void Open(const GOOrgan &organ);

  bool InstallOrganPackage(wxString name);
  void LoadLastOrgan();
  void LoadFirstOrgan();
  void SendLoadOrgan(const GOOrgan &organ);

public:
  GOAppWindow(
    GOGuiApp &app,
    wxFrame *pParentFrame,
    wxWindowID id,
    const wxString &title,
    const wxPoint &pos,
    const wxSize &size,
    const long type,
    GOConfig &config,
    GOSoundSystem &sound,
    GOMidiSystem &midi);
  virtual ~GOAppWindow(void);

  void Init(const wxString &filename, bool isGuiOnly);

  void DoSplash(bool timeout = true);

  void SendLoadFile(wxString filename);

  virtual GOLogicalRect GetPosSize() const override;
  virtual void SetPosSize(const GOLogicalRect &rect) override;

  DECLARE_EVENT_TABLE()
};

#endif
