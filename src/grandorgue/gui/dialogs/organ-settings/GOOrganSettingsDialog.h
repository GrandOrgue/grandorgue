/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOORGANSETTINSDIALOG_H
#define GOORGANSETTINSDIALOG_H

#include <wx/event.h>

#include "gui/document-base/GODocumentView.h"
#include "modification/GOModificationListener.h"

#include "GOOrganSettingsDialogBase.h"
#include "GOOrganSettingsTab.h"

class wxBookCtrlEvent;
class wxButton;

class GOOrganModel;
class GOOrganSettingsEnclosuresTab;
class GOOrganSettingsPipesTab;
class GOOrganSettingsTremulantsTab;

class GOOrganSettingsDialog : public GOOrganSettingsDialogBase,
                              public GODocumentView,
                              private GOModificationListener {
private:
  GOOrganModel &r_OrganModel;

  wxButton *m_AudioGroupAssistant;
  wxButton *m_Default;
  wxButton *m_Discard;
  wxButton *m_Apply;
  /** Enabled while the organ settings are modified */
  wxButton *p_SaveBtn;

  GOOrganSettingsPipesTab *m_PipesTab;
  GOOrganSettingsEnclosuresTab *m_EnclosuresTab;
  GOOrganSettingsTremulantsTab *m_TremulantsTab;

public:
  GOOrganSettingsDialog(
    GOOrganModel &organModel, GODocumentBase *doc, wxWindow *parent);

  /**
   * Checks that the dialog may be closed: the tabs have no unapplied changes,
   * and the modified organ settings are saved or the user agrees to keep them
   * unsaved
   * @return whether the dialog may be closed
   */
  bool Validate() override;

private:
  void ButtonStatesChanged() override;

  /** Shows the state of the Save button and starts following it */
  void OnShow() override;

  /** Stops following the state of the Save button */
  void OnHide() override;

  /** Enables the Save button while the organ settings are modified */
  void OnIsModifiedChanged(bool modified) override;

  /**
   * Saves the organ settings. The unapplied changes of the tab are not in the
   * organ model, so nothing is saved until they are applied or discarded.
   * Shows a message on failure
   * @return whether the settings have been saved
   */
  bool SaveOrganSettings();

  void OnTabSelecting(wxBookCtrlEvent &e);
  void OnTabSelected(wxBookCtrlEvent &e) { ButtonStatesChanged(); }

  template <typename T> T CallTabFunc(T (GOOrganSettingsTab::*pFunc)());

  void OnButtonDistributeAudio(wxCommandEvent &e) {
    CallTabFunc(&GOOrganSettingsTab::DistributeAudio);
  }

  void OnButtonDefault(wxCommandEvent &e) {
    CallTabFunc(&GOOrganSettingsTab::ResetToDefault);
  }

  void OnButtonDiscard(wxCommandEvent &e) {
    CallTabFunc(&GOOrganSettingsTab::DiscardChanges);
  }

  void OnButtonApply(wxCommandEvent &e) {
    CallTabFunc(&GOOrganSettingsTab::ApplyChanges);
  }

  void OnButtonSave(wxCommandEvent &e) { SaveOrganSettings(); }

  DECLARE_EVENT_TABLE()
};

#endif /* GOORGANSETTINSDIALOG_H */
