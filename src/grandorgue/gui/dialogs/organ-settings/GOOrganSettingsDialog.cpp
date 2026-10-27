/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOOrganSettingsDialog.h"

#include <wx/bookctrl.h>
#include <wx/button.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>

#include "model/GOOrganModel.h"

#include "GOEvent.h"
#include "GOOrganSettingsEnclosuresTab.h"
#include "GOOrganSettingsPipesTab.h"
#include "GOOrganSettingsTremulantsTab.h"

enum {
  ID_EVENT_TREE = 300,
  ID_BUTTON_DISTRIBUTE_AUDIO,
  ID_BUTTON_DEFAULT,
  ID_BUTTON_DISCARD,
  ID_BUTTON_APPLY,
  ID_BUTTON_SAVE,
};

BEGIN_EVENT_TABLE(GOOrganSettingsDialog, GOOrganSettingsDialogBase)
EVT_BUTTON(
  ID_BUTTON_DISTRIBUTE_AUDIO, GOOrganSettingsDialog::OnButtonDistributeAudio)
EVT_BUTTON(ID_BUTTON_DEFAULT, GOOrganSettingsDialog::OnButtonDefault)
EVT_BUTTON(ID_BUTTON_DISCARD, GOOrganSettingsDialog::OnButtonDiscard)
EVT_BUTTON(ID_BUTTON_APPLY, GOOrganSettingsDialog::OnButtonApply)
EVT_BUTTON(ID_BUTTON_SAVE, GOOrganSettingsDialog::OnButtonSave)
EVT_BOOKCTRL_PAGE_CHANGING(wxID_ANY, GOOrganSettingsDialog::OnTabSelecting)
EVT_BOOKCTRL_PAGE_CHANGED(wxID_ANY, GOOrganSettingsDialog::OnTabSelected)
END_EVENT_TABLE()

GOOrganSettingsDialog::GOOrganSettingsDialog(
  GOOrganModel &organModel, GODocumentBase *doc, wxWindow *parent)
  : GOOrganSettingsDialogBase(
    parent,
    wxT("Organ settings"),
    _("Organ settings"),
    organModel.GetConfig().m_DialogSizes,
    wxEmptyString,
    0,
    wxHELP | wxCLOSE),
    GODocumentView(doc, this),
    r_OrganModel(organModel) {
  // add a custom button 'Reason into the space of the standard dialog button
  wxSizer *const pButtonSizer = GetButtonSizer();

  if (pButtonSizer) {
    pButtonSizer->InsertSpacer(2, 10);
    m_AudioGroupAssistant = new wxButton(
      this, ID_BUTTON_DISTRIBUTE_AUDIO, _("Distribute audio groups"));
    pButtonSizer->Insert(
      3,
      m_AudioGroupAssistant,
      0,
      wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT,
      2);
    m_Default = new wxButton(this, ID_BUTTON_DEFAULT, _("Default"));
    pButtonSizer->Insert(
      4, m_Default, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    pButtonSizer->InsertSpacer(6, 10);
    m_Discard = new wxButton(this, ID_BUTTON_DISCARD, _("Discard"));
    pButtonSizer->Insert(
      7, m_Discard, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    m_Apply = new wxButton(this, ID_BUTTON_APPLY, _("Apply"));
    pButtonSizer->Insert(
      8, m_Apply, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    p_SaveBtn = new wxButton(this, ID_BUTTON_SAVE, _("Save"));
    pButtonSizer->Insert(
      9, p_SaveBtn, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    pButtonSizer->InsertSpacer(10, 10);
  }

  // Don't move above because adding tabs raises events that require buttons
  m_PipesTab = new GOOrganSettingsPipesTab(organModel, this);
  AddTab(m_PipesTab);

  m_EnclosuresTab = new GOOrganSettingsEnclosuresTab(organModel, this);
  AddTab(m_EnclosuresTab);

  m_TremulantsTab = new GOOrganSettingsTremulantsTab(organModel, this);
  AddTab(m_TremulantsTab);

  LayoutDialog();
}

void GOOrganSettingsDialog::OnShow() {
  GOOrganSettingsDialogBase::OnShow();
  p_SaveBtn->Enable(r_OrganModel.IsOrganModelModified());
  r_OrganModel.AddModelModificationListener(this);
}

void GOOrganSettingsDialog::OnHide() {
  r_OrganModel.RemoveModelModificationListener(this);
  // the base OnHide() may destroy the dialog, so it must be the last
  GOOrganSettingsDialogBase::OnHide();
}

void GOOrganSettingsDialog::OnIsModifiedChanged(bool modified) {
  p_SaveBtn->Enable(modified);
}

void GOOrganSettingsDialog::ButtonStatesChanged() {
  auto pTab = dynamic_cast<GOOrganSettingsTab *>(GetBook()->GetCurrentPage());

  if (pTab) {
    bool isDistributeEnabled = pTab->IsDistributeAudioEnabled();

    m_AudioGroupAssistant->Enable(isDistributeEnabled);
    m_Default->Enable(pTab->IsDefaultEnabled());
    m_Discard->Enable(pTab->IsRevertEnabled());
    m_Apply->Enable(pTab->IsApplyEnabled());
  }
}

template <typename T>
T GOOrganSettingsDialog::CallTabFunc(T (GOOrganSettingsTab::*pFunc)()) {
  auto pTab = dynamic_cast<GOOrganSettingsTab *>(GetBook()->GetCurrentPage());

  return pTab ? (pTab->*pFunc)() : T();
}

void GOOrganSettingsDialog::OnTabSelecting(wxBookCtrlEvent &e) {
  if (CallTabFunc(&GOOrganSettingsTab::CheckForUnapplied))
    e.Veto();
}

bool GOOrganSettingsDialog::SaveOrganSettings() {
  bool isSaved = false;

  // Otherwise the file would not match what the controls show
  if (!CallTabFunc(&GOOrganSettingsTab::CheckForUnapplied)) {
    isSaved = r_OrganModel.SaveOrganSettings();
    if (!isSaved)
      GOMessageBox(
        _("Failed to save the organ settings"),
        _("Error"),
        wxOK | wxICON_ERROR,
        this);
  }
  return isSaved;
}

bool GOOrganSettingsDialog::Validate() {
  bool isValid = GOOrganSettingsDialogBase::Validate();

  if (isValid && r_OrganModel.IsOrganModelModified()) {
    const int choice = wxMessageBox(
      _("The organ settings have been modified\n"
        "Do you want to save them?"),
      _("Save organ settings"),
      wxYES_NO | wxCANCEL | wxCENTRE,
      this);

    if (choice == wxYES)
      isValid = SaveOrganSettings();
    else if (choice == wxCANCEL)
      isValid = false;
  }
  return isValid;
}
