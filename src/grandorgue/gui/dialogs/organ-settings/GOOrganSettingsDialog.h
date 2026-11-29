/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOORGANSETTINSDIALOG_H
#define GOORGANSETTINSDIALOG_H

#include <map>
#include <set>
#include <vector>

#include <wx/event.h>

#include "gui/document-base/GODocumentView.h"
#include "modification/GOModificationListener.h"

#include "GOOrganSettingsDialogBase.h"
#include "GOOrganSettingsTab.h"

class wxBookCtrlEvent;
class wxButton;

class GOOrganController;
class GOOrganSettingsEnclosuresTab;
class GOOrganSettingsPipesTab;
class GOPipeConfigNode;
class GOVoicingDialog;

class GOOrganSettingsDialog : public GOOrganSettingsDialogBase,
                              public GODocumentView,
                              private GOModificationListener {
private:
  /** The organ controller. It is null after RemoveView() */
  GOOrganController *p_Controller;

  wxButton *m_AudioGroupAssistant;
  wxButton *m_Default;
  wxButton *m_Discard;
  wxButton *m_Apply;
  wxButton *m_Save;

  GOOrganSettingsPipesTab *m_PipesTab;
  GOOrganSettingsEnclosuresTab *m_EnclosuresTab;

  /**
   * The voicing windows that are shown now by the set of the voiced nodes. It
   * is the identity of a voicing window, so the same selection never opens
   * two windows. The windows are not owned here: the wx window hierarchy owns
   * them, and they destroy themselves when closed.
   */
  std::map<std::set<GOPipeConfigNode *>, GOVoicingDialog *> mp_VoicingWindows;

public:
  GOOrganSettingsDialog(
    GOOrganController &organController, GODocumentBase *doc, wxWindow *parent);

  ~GOOrganSettingsDialog();

  void RemoveView() override;

  void ShowVoicingDialog(
    const std::vector<GOPipeConfigNode *> &mpNodes) override;

private:
  void ButtonStatesChanged() override;

  /** Updates the Save button. It may be called from any thread */
  void OnIsModifiedChanged(bool modified) override;

  /**
   * Asks whether to save the modified organ settings, then closes the
   * voicing windows and the dialog
   */
  void OnCloseWindow(wxCloseEvent &event) override;

  /**
   * Saves the organ settings. The unapplied changes of the tab are not in the
   * organ model, so nothing is saved until they are applied or discarded
   * Shows a message on failure
   * @return whether it has been saved
   */
  bool SaveSettings();

  /** Closes all voicing windows */
  void CloseVoicingWindows();

  /**
   * Updates the other voicing windows after the pipes have been changed in one
   * of them
   * @param source the window where the pipes have been changed
   * @param midiNotes the changed notes
   */
  void OnVoicingPipesChanged(
    const GOVoicingDialog &source, const std::vector<unsigned> &midiNotes);

  /**
   * Updates all voicing windows after the pipe settings have been changed in
   * the Pipes tab
   */
  void RefreshVoicingWindows();

  /**
   * Removes a voicing window from mp_VoicingWindows
   * @param pWindow the window that has been closed or destroyed
   */
  void ForgetVoicingWindow(const wxObject *pWindow);

  void OnVoicingDestroyed(wxWindowDestroyEvent &event);

  void OnTabSelecting(wxBookCtrlEvent &e);
  void OnTabSelected(wxBookCtrlEvent &e) { ButtonStatesChanged(); }

  template <typename T> T CallTabFunc(T (GOOrganSettingsTab::*pFunc)());

  void OnButtonDistributeAudio(wxCommandEvent &e) {
    CallTabFunc(&GOOrganSettingsTab::DistributeAudio);
  }

  void OnButtonDefault(wxCommandEvent &e);
  void OnButtonDiscard(wxCommandEvent &e);
  void OnButtonApply(wxCommandEvent &e);

  void OnButtonSave(wxCommandEvent &e) { SaveSettings(); }

  /**
   * The standard Close button does not send wxEVT_CLOSE_WINDOW, so the
   * confirmation of OnCloseWindow() would be skipped
   */
  void OnButtonClose(wxCommandEvent &e) { Close(); }

  DECLARE_EVENT_TABLE()
};

#endif /* GOORGANSETTINSDIALOG_H */
