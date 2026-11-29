/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOOrganSettingsDialog.h"

#include <algorithm>

#include <wx/bookctrl.h>
#include <wx/button.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>

#include "model/pipe-config/GOPipeConfigNode.h"

#include "GOEvent.h"
#include "GOOrganController.h"
#include "GOOrganSettingsEnclosuresTab.h"
#include "GOOrganSettingsPipesTab.h"
#include "GOVoicingDialog.h"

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
EVT_BUTTON(wxID_CLOSE, GOOrganSettingsDialog::OnButtonClose)
EVT_BOOKCTRL_PAGE_CHANGING(wxID_ANY, GOOrganSettingsDialog::OnTabSelecting)
EVT_BOOKCTRL_PAGE_CHANGED(wxID_ANY, GOOrganSettingsDialog::OnTabSelected)
END_EVENT_TABLE()

template <typename T>
T GOOrganSettingsDialog::CallTabFunc(T (GOOrganSettingsTab::*pFunc)()) {
  auto pTab = dynamic_cast<GOOrganSettingsTab *>(GetBook()->GetCurrentPage());

  return pTab ? (pTab->*pFunc)() : T();
}

GOOrganSettingsDialog::GOOrganSettingsDialog(
  GOOrganController &organController, GODocumentBase *doc, wxWindow *parent)
  : GOOrganSettingsDialogBase(
    parent,
    wxT("Organ settings"),
    _("Organ settings"),
    organController.GetConfig().m_DialogSizes,
    wxEmptyString,
    0,
    wxHELP | wxCLOSE),
    GODocumentView(doc, this),
    p_Controller(&organController) {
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
    m_Save = new wxButton(this, ID_BUTTON_SAVE, _("Save"));
    pButtonSizer->Insert(
      9, m_Save, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    pButtonSizer->InsertSpacer(10, 10);
  }

  // Don't move above because adding tabs raises events that require buttons
  m_PipesTab = new GOOrganSettingsPipesTab(organController, this);
  AddTab(m_PipesTab);

  m_EnclosuresTab = new GOOrganSettingsEnclosuresTab(organController, this);
  AddTab(m_EnclosuresTab);

  LayoutDialog();
  organController.AddModificationListener(this);
}

GOOrganSettingsDialog::~GOOrganSettingsDialog() {
  if (p_Controller)
    p_Controller->RemoveModificationListener(this);

  // The voicing windows are children of this dialog, so wx would destroy them
  // after mp_VoicingWindows has been destroyed. Destroying or closing a window
  // erases its entry from the map (OnVoicingDestroyed/f_OnHidden), so the entry
  // is taken out before acting on the window instead of iterating over a copy
  while (!mp_VoicingWindows.empty()) {
    GOVoicingDialog *pWindow = mp_VoicingWindows.begin()->second;

    mp_VoicingWindows.erase(mp_VoicingWindows.begin());
    delete pWindow;
  }
}

void GOOrganSettingsDialog::RemoveView() {
  // The organ controller is destroyed right after the views are removed, but
  // this dialog is destroyed later
  if (p_Controller) {
    p_Controller->RemoveModificationListener(this);
    p_Controller = nullptr;
  }
  CloseVoicingWindows();
  GODocumentView::RemoveView();
}

void GOOrganSettingsDialog::ShowVoicingDialog(
  const std::vector<GOPipeConfigNode *> &mpNodes) {
  if (p_Controller) {
    const std::set<GOPipeConfigNode *> mpSelectedNodes(
      mpNodes.begin(), mpNodes.end());
    std::set<GOPipeConfigNode *> mpVoicedNodes;

    // A node below another selected node is voiced together with it
    for (GOPipeConfigNode *pNode : mpSelectedNodes) {
      bool isCovered = false;

      for (GOPipeConfigNode *pAncestor = pNode->GetParent();
           pAncestor && !isCovered;
           pAncestor = pAncestor->GetParent())
        isCovered = mpSelectedNodes.count(pAncestor) > 0;
      if (!isCovered)
        mpVoicedNodes.insert(pNode);
    }

    const auto foundIt = mp_VoicingWindows.find(mpVoicedNodes);

    if (foundIt != mp_VoicingWindows.end()) {
      GOVoicingDialog *const pWindow = foundIt->second;

      // Show() would reset the window to the size that it had when opened
      pWindow->Iconize(false);
      pWindow->Raise();
    } else {
      GOVoicingDialog *const pWindow = new GOVoicingDialog(
        this,
        p_Controller->GetConfig().m_DialogSizes,
        mpVoicedNodes,
        [this](GOVoicingDialog &window) { ForgetVoicingWindow(&window); },
        [this](
          GOVoicingDialog &source, const std::vector<unsigned> &midiNotes) {
          OnVoicingPipesChanged(source, midiNotes);
        });

      mp_VoicingWindows[mpVoicedNodes] = pWindow;
      pWindow->Bind(
        wxEVT_DESTROY, &GOOrganSettingsDialog::OnVoicingDestroyed, this);
      pWindow->ShowAdvanced();
    }
  }
}

void GOOrganSettingsDialog::CloseVoicingWindows() {
  // Closing a window erases its entry from the map (f_OnHidden), so the entry
  // is taken out before closing the window
  while (!mp_VoicingWindows.empty()) {
    GOVoicingDialog *pWindow = mp_VoicingWindows.begin()->second;

    mp_VoicingWindows.erase(mp_VoicingWindows.begin());
    pWindow->Close();
  }
}

void GOOrganSettingsDialog::OnVoicingPipesChanged(
  const GOVoicingDialog &source, const std::vector<unsigned> &midiNotes) {
  for (const auto &entry : mp_VoicingWindows)
    if (entry.second != &source)
      entry.second->RefreshMidiNotes(midiNotes);
}

void GOOrganSettingsDialog::RefreshVoicingWindows() {
  for (const auto &entry : mp_VoicingWindows)
    entry.second->RefreshAll();
}

void GOOrganSettingsDialog::OnButtonDefault(wxCommandEvent &e) {
  CallTabFunc(&GOOrganSettingsTab::ResetToDefault);
  RefreshVoicingWindows();
}

void GOOrganSettingsDialog::OnButtonDiscard(wxCommandEvent &e) {
  CallTabFunc(&GOOrganSettingsTab::DiscardChanges);
  RefreshVoicingWindows();
}

void GOOrganSettingsDialog::OnButtonApply(wxCommandEvent &e) {
  CallTabFunc(&GOOrganSettingsTab::ApplyChanges);
  RefreshVoicingWindows();
}

void GOOrganSettingsDialog::ForgetVoicingWindow(const wxObject *pWindow) {
  for (auto it = mp_VoicingWindows.begin(); it != mp_VoicingWindows.end();)
    if (static_cast<const wxObject *>(it->second) == pWindow)
      it = mp_VoicingWindows.erase(it);
    else
      ++it;
}

void GOOrganSettingsDialog::OnVoicingDestroyed(wxWindowDestroyEvent &event) {
  ForgetVoicingWindow(event.GetEventObject());
  event.Skip();
}

void GOOrganSettingsDialog::OnIsModifiedChanged(bool modified) {
  // It may be called from a non-GUI thread
  CallAfter([this]() { ButtonStatesChanged(); });
}

bool GOOrganSettingsDialog::SaveSettings() {
  bool isSaved = false;

  // Otherwise the file would not match what the controls show
  if (!CallTabFunc(&GOOrganSettingsTab::CheckForUnapplied)) {
    isSaved = p_Controller && p_Controller->Save();
    if (!isSaved)
      GOMessageBox(
        _("Failed to save the organ settings"),
        _("Error"),
        wxOK | wxICON_ERROR,
        this);
  }
  return isSaved;
}

void GOOrganSettingsDialog::OnCloseWindow(wxCloseEvent &event) {
  // Closing would discard the unapplied changes of the tab silently
  bool isClosing
    = !event.CanVeto() || !CallTabFunc(&GOOrganSettingsTab::CheckForUnapplied);

  if (
    isClosing && event.CanVeto() && p_Controller
    && p_Controller->IsOrganModified()) {
    const int choice = wxMessageBox(
      _("The organ settings have been modified\n"
        "Do you want to save them?"),
      _("Save organ settings"),
      wxYES_NO | wxCANCEL | wxCENTRE,
      this);

    if (choice == wxYES)
      isClosing = SaveSettings();
    else if (choice == wxCANCEL)
      isClosing = false;
  }
  if (isClosing) {
    CloseVoicingWindows();
    GODialogCloser::OnCloseWindow(event);
  } else
    event.Veto();
}

void GOOrganSettingsDialog::ButtonStatesChanged() {
  auto pTab = dynamic_cast<GOOrganSettingsTab *>(GetBook()->GetCurrentPage());

  if (pTab) {
    bool isDistributeEnabled = pTab->IsDistributeAudioEnabled();

    m_AudioGroupAssistant->Enable(isDistributeEnabled);
    m_Default->Enable(pTab->IsDefaultEnabled());
    m_Discard->Enable(pTab->IsRevertEnabled());
    m_Apply->Enable(pTab->IsApplyEnabled());
    m_Save->Enable(p_Controller && p_Controller->IsOrganModified());
  }
}

void GOOrganSettingsDialog::OnTabSelecting(wxBookCtrlEvent &e) {
  if (CallTabFunc(&GOOrganSettingsTab::CheckForUnapplied))
    e.Veto();
}
