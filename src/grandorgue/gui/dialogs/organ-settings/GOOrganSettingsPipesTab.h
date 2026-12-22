/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOORGANSETTINGSPIPESTAB_H
#define GOORGANSETTINGSPIPESTAB_H

#include <map>
#include <set>
#include <utility>
#include <vector>

#include <wx/event.h>
#include <wx/panel.h>

#include "GOOrganSettingsTab.h"

class wxButton;
class wxCheckBox;
class wxChoice;
class wxComboBox;
class wxSpinButton;
class wxStaticText;
class wxTextCtrl;
class wxTreeCtrl;
class wxTreeEvent;
class wxTreeItemId;

class GOConfig;
class GOOrganModel;
class GOPipeConfigNode;
class GOVoicingDialog;

class GOOrganSettingsPipesTab : public GOOrganSettingsTab {
private:
  class TreeItemData;

  GOOrganModel &r_OrganModel;
  GOConfig &r_config;
  GOPipeConfigNode &r_RootNode;

  /**
   * The voicing windows that are shown now by the set of the voiced nodes, so
   * the same selection never opens two windows. The windows are owned by the
   * dialog and destroy themselves when closed
   */
  std::map<std::set<GOPipeConfigNode *>, GOVoicingDialog *>
    mp_VoicingWindowsByNodeSet;

  wxTreeCtrl *m_Tree;
  wxStaticText *m_MemoryDisplay;
  wxStaticText *m_BitDisplay;

  /** Opens a voicing window. Enabled only while some node is selected */
  wxButton *p_VoicingButton;

  wxTextCtrl *m_Amplitude;
  wxSpinButton *m_AmplitudeSpin;
  wxTextCtrl *m_Gain;
  wxSpinButton *m_GainSpin;
  wxTextCtrl *m_ManualTuning;
  wxSpinButton *m_ManualTuningSpin;
  wxTextCtrl *m_AutoTuningCorrection;
  wxSpinButton *m_AutoTuningCorrectionSpin;
  wxTextCtrl *m_Delay;
  wxSpinButton *m_DelaySpin;
  wxTextCtrl *m_ReleaseLength;
  wxSpinButton *m_ReleaseLengthSpin;
  wxTextCtrl *m_ToneBalance;
  wxSpinButton *m_ToneBalanceSpin;
  wxComboBox *m_AudioGroup;
  wxString m_LastAudioGroup;
  wxCheckBox *m_IgnorePitch;
  bool m_LastIgnorePitch;
  wxChoice *m_BitsPerSample;
  int m_LastBitsPerSample;
  wxChoice *m_Compress;
  int m_LastCompress;
  wxChoice *m_Channels;
  int m_LastChannels;
  wxChoice *m_LoopLoad;
  int m_LastLoopLoad;
  wxChoice *m_AttackLoad;
  int m_LastAttackLoad;
  wxChoice *m_ReleaseLoad;
  int m_LastReleaseLoad;

  TreeItemData *p_LastTreeItemData;
  unsigned m_LoadChangeCnt;

  wxTreeItemId FillTree(wxTreeItemId parent, GOPipeConfigNode &config);
  bool TransferDataToWindow() override;

  void SetEmpty(wxChoice *choice);
  void RemoveEmpty(wxChoice *choice);

  void Load(bool isForce);

  /**
   * Walks item and every descendant exactly once, recording each visited
   * node's round-robin-assigned target group. Recording into outAssignments
   * instead of mutating the node immediately lets DistributeAudio() run the
   * routing pre-scan and the actual mutation off the same recorded list,
   * rather than two tree walks that would need to land on identical
   * assignments to stay consistent.
   * @param audio_group the audio group names being distributed round-robin
   * @param pos index into audio_group for the next visited node; advanced by
   *   this call
   * @param item the subtree root to walk
   * @param outAssignments (node, target group name) pairs are appended here,
   *   in walk order
   */
  void CollectAudioGroupAssignments(
    const std::vector<wxString> &audio_group,
    unsigned &pos,
    wxTreeItemId item,
    std::vector<std::pair<TreeItemData *, wxString>> &outAssignments);

  /**
   * Collects the pipe config nodes of the items selected in the tree
   * @return the selected nodes
   */
  std::set<GOPipeConfigNode *> CollectSelectedPipeConfigNodes() const;

  /**
   * Shows a voicing window for the selected nodes: raises the window that
   * voices them already or opens a new one
   * @param mpSelectedNodes the selected nodes, not empty
   */
  void EnsureVoicingWindowShown(
    const std::set<GOPipeConfigNode *> &mpSelectedNodes);

  /**
   * Forgets a voicing window that has been hidden. Called by the window before
   * it destroys itself
   * @param window the hidden window
   */
  void OnVoicingWindowHidden(const GOVoicingDialog &window) {
    std::erase_if(mp_VoicingWindowsByNodeSet, [&window](const auto &entry) {
      return entry.second == &window;
    });
  }

  /**
   * Shows in the other voicing windows the pipes changed in one of them
   * @param source the window where the pipes have been changed
   * @param midiNotes the midi notes of the changed pipes
   */
  void OnVoicingWindowPipesChanged(
    const GOVoicingDialog &source, const std::vector<unsigned> &midiNotes);

  /** Shows in all voicing windows the pipe configs changed by this tab */
  void RefreshVoicingWindows();

  void OnTreeChanging(wxTreeEvent &e);
  void OnTreeChanged(wxTreeEvent &e);
  void OnTreeUpdated(wxCommandEvent &e) { Load(false); }

  /** Opens the voicing window for the selected tree items */
  void OnVoicingClicked(wxCommandEvent &e);
  void OnAmplitudeChanged(wxCommandEvent &e);
  void OnAmplitudeSpinChanged(wxSpinEvent &e);
  void OnGainChanged(wxCommandEvent &e);
  void OnGainSpinChanged(wxSpinEvent &e);
  void OnManualTuningChanged(wxCommandEvent &e);
  void OnManualTuningSpinChanged(wxSpinEvent &e);
  void OnAutoTuningCorrectionChanged(wxCommandEvent &e);
  void OnAutoTuningCorrectionSpinChanged(wxSpinEvent &e);
  void OnDelayChanged(wxCommandEvent &e);
  void OnDelaySpinChanged(wxSpinEvent &e);
  void OnReleaseLengthChanged(wxCommandEvent &e);
  void OnReleaseLengthSpinChanged(wxSpinEvent &e);
  void OnToneBalanceChanged(wxCommandEvent &e);
  void OnToneBalanceSpinChanged(wxSpinEvent &e);
  void OnAudioGroupChanged(wxCommandEvent &e) { NotifyModified(); }
  void OnIgnorePitchChanged(wxCommandEvent &e) { NotifyModified(); }
  void OnBitsPerSampleChanged(wxCommandEvent &e);
  void OnCompressChanged(wxCommandEvent &e);
  void OnChannelsChanged(wxCommandEvent &e);
  void OnLoopLoadChanged(wxCommandEvent &e);
  void OnAttackLoadChanged(wxCommandEvent &e);
  void OnReleaseLoadChanged(wxCommandEvent &e);

protected:
  /** Closes the voicing windows together with the dialog */
  void OnDialogHidden() override;

public:
  GOOrganSettingsPipesTab(
    GOOrganModel &organModel, GOOrganSettingsDialogBase *pDlg);

  void DistributeAudio() override;
  void ResetToDefault() override;
  void DiscardChanges() override;
  void ApplyChanges() override;

  DECLARE_EVENT_TABLE()
};

#endif /* GOORGANSETTINGSPIPESTAB_H */
