/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOVoicingDialog.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/gdicmn.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include "model/pipe-config/GOPipeConfig.h"
#include "model/pipe-config/GOPipeConfigNode.h"
#include "sound/dsp-kernels/GOSoundConversions.h"

/** How a setting is shown */
struct SettingLimits {
  /** Slider steps per unit */
  double sliderScale;
  /** The slider range in units. The spin controls accept more */
  double sliderMin;
  double sliderMax;
  double spinMin;
  double spinMax;
  double spinStep;
  int nDigits;
};

// In the order of GOPipeVoicing::ChangedSettingSelector
static const SettingLimits SETTING_LIMITS[] = {
  // SETTING_GAIN, dB
  {10.0,
   -24.0,
   24.0,
   GOSoundConversions::MIN_GAIN_DB,
   GOSoundConversions::MAX_GAIN_DB,
   0.1,
   1},
  // SETTING_MANUAL_TUNING, cent
  {10.0,
   -100.0,
   100.0,
   -GOPipeConfig::MAX_TUNING_CENTS,
   GOPipeConfig::MAX_TUNING_CENTS,
   0.5,
   1},
  // SETTING_AUTO_TUNING_CORRECTION, cent
  {10.0,
   -100.0,
   100.0,
   -GOPipeConfig::MAX_TUNING_CENTS,
   GOPipeConfig::MAX_TUNING_CENTS,
   0.5,
   1},
  // SETTING_TONE_BALANCE
  {1.0,
   -GOPipeConfig::MAX_TONE_BALANCE,
   GOPipeConfig::MAX_TONE_BALANCE,
   -GOPipeConfig::MAX_TONE_BALANCE,
   GOPipeConfig::MAX_TONE_BALANCE,
   1.0,
   0}};

static const unsigned NOTES_PER_OCTAVE = 12;
static const int NOTE_SLIDER_HEIGHT = 110;
static const int SPIN_WIDTH = 64;

static wxString note_name(unsigned midiNoteNumber) {
  static const char *const NAMES[NOTES_PER_OCTAVE]
    = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

  return wxString::Format(
    wxT("%s%d"),
    NAMES[midiNoteNumber % NOTES_PER_OCTAVE],
    (int)(midiNoteNumber / NOTES_PER_OCTAVE) - 1);
}

static int value_to_slider(double value, const SettingLimits &limits) {
  return (int)std::clamp(
    std::round(value * limits.sliderScale),
    limits.sliderMin * limits.sliderScale,
    limits.sliderMax * limits.sliderScale);
}

static double slider_to_value(int sliderValue, const SettingLimits &limits) {
  return sliderValue / limits.sliderScale;
}

GOVoicingDialog::GOVoicingDialog(
  wxWindow *pParent,
  const std::vector<GOPipeConfigNode *> &mpNodes,
  const std::function<bool()> &fSaveSettings)
  : wxDialog(
    pParent,
    wxID_ANY,
    _("Voicing"),
    wxDefaultPosition,
    wxDefaultSize,
    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    f_SaveSettings(fSaveSettings),
    m_Setting(GOPipeVoicing::SETTING_GAIN),
    m_IsRefreshing(false),
    p_SettingChoice(nullptr),
    p_MasterSlider(nullptr),
    p_MasterSpin(nullptr),
    p_ResetButton(nullptr),
    p_SaveButton(nullptr) {
  m_Voicing.SetVoicedNodes(mpNodes);
  if (!mpNodes.empty())
    SetTitle(wxString::Format(_("Voicing - %s"), mpNodes.front()->GetName()));

  wxBoxSizer *const pMainSizer = new wxBoxSizer(wxVERTICAL);
  wxPanel *const pTop = new wxPanel(this);

  CreateTopRow(pTop);
  pMainSizer->Add(pTop, 0, wxEXPAND | wxALL, 5);

  // The note controls scroll, so the window can be small (a 1024x600 screen)
  wxScrolledWindow *const pScroll = new wxScrolledWindow(
    this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxVSCROLL);

  pScroll->SetScrollRate(10, 10);
  pScroll->SetMinSize(wxSize(200, 150));
  CreateNoteControls(pScroll);
  pScroll->FitInside();
  pMainSizer->Add(pScroll, 1, wxEXPAND | wxLEFT | wxRIGHT, 5);

  wxBoxSizer *const pButtons = new wxBoxSizer(wxHORIZONTAL);

  p_ResetButton = new wxButton(this, wxID_ANY, _("Reset"));
  p_SaveButton = new wxButton(this, wxID_ANY, _("Save"));
  pButtons->AddStretchSpacer(1);
  pButtons->Add(p_ResetButton, 0, wxALL, 5);
  pButtons->Add(p_SaveButton, 0, wxALL, 5);
  pMainSizer->Add(pButtons, 0, wxEXPAND | wxALL, 5);
  SetSizer(pMainSizer);

  const wxRect displayRect = wxGetClientDisplayRect();

  SetSize(
    std::min(1000, displayRect.width - 16),
    std::min(560, displayRect.height - 60));

  p_ResetButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { OnReset(); });
  p_SaveButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { OnSave(); });
  Bind(wxEVT_CLOSE_WINDOW, &GOVoicingDialog::OnCloseWindow, this);

  ApplySettingLimits();
  RefreshAll();
}

void GOVoicingDialog::CreateTopRow(wxPanel *pPanel) {
  wxBoxSizer *const pRow = new wxBoxSizer(wxHORIZONTAL);

  p_SettingChoice = new wxChoice(pPanel, wxID_ANY);
  p_SettingChoice->Append(_("Gain (dB)"));
  p_SettingChoice->Append(_("Manual tuning (cent)"));
  p_SettingChoice->Append(_("Auto-tuning correction (cent)"));
  p_SettingChoice->Append(_("Tone balance"));
  p_SettingChoice->SetSelection(m_Setting);
  p_SettingChoice->Bind(
    wxEVT_CHOICE, [this](wxCommandEvent &) { OnSettingChanged(); });
  pRow->Add(
    new wxStaticText(pPanel, wxID_ANY, _("Setting:")),
    0,
    wxALIGN_CENTER_VERTICAL | wxRIGHT,
    5);
  pRow->Add(p_SettingChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 20);

  pRow->Add(
    new wxStaticText(pPanel, wxID_ANY, _("MSTR (all pipes):")),
    0,
    wxALIGN_CENTER_VERTICAL | wxRIGHT,
    5);
  p_MasterSlider = new wxSlider(
    pPanel, wxID_ANY, 0, -1, 1, wxDefaultPosition, wxSize(200, -1));
  p_MasterSpin = new wxSpinCtrlDouble(
    pPanel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1));
  p_MasterSlider->Bind(wxEVT_SLIDER, [this](wxCommandEvent &) {
    OnMasterChanged(
      slider_to_value(p_MasterSlider->GetValue(), SETTING_LIMITS[m_Setting]));
  });
  p_MasterSpin->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxSpinDoubleEvent &) {
    OnMasterChanged(p_MasterSpin->GetValue());
  });
  pRow->Add(p_MasterSlider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  pRow->Add(p_MasterSpin, 0, wxALIGN_CENTER_VERTICAL);
  pPanel->SetSizer(pRow);
}

void GOVoicingDialog::CreateNoteControls(wxWindow *pParent) {
  wxBoxSizer *const pOctaves = new wxBoxSizer(wxVERTICAL);
  const std::vector<unsigned> notes = m_Voicing.GetVoicedMidiNotes();
  const unsigned nNotes = notes.size();
  unsigned noteI = 0;

  m_NoteControls.reserve(nNotes);
  while (noteI < nNotes) {
    const unsigned octave = notes[noteI] / NOTES_PER_OCTAVE;
    const unsigned octaveI = m_OctaveControls.size();
    wxStaticBoxSizer *const pBox = new wxStaticBoxSizer(
      wxVERTICAL, pParent, wxString::Format(_("Octave %d"), (int)octave - 1));
    wxWindow *const pBoxWindow = pBox->GetStaticBox();
    wxBoxSizer *const pNotesRow = new wxBoxSizer(wxHORIZONTAL);
    OctaveControls octaveControls;

    octaveControls.firstNoteControlI = m_NoteControls.size();
    for (; noteI < nNotes && notes[noteI] / NOTES_PER_OCTAVE == octave;
         noteI++) {
      const unsigned noteControlI = m_NoteControls.size();
      wxBoxSizer *const pColumn = new wxBoxSizer(wxVERTICAL);
      NoteControls noteControls;

      noteControls.midiNoteNumber = notes[noteI];
      noteControls.octaveI = octaveI;
      noteControls.shownDisplay = {false, false, 0.0};
      noteControls.isShownDisplayValid = false;
      noteControls.p_Slider = new wxSlider(
        pBoxWindow,
        wxID_ANY,
        0,
        -1,
        1,
        wxDefaultPosition,
        wxSize(-1, NOTE_SLIDER_HEIGHT),
        wxSL_VERTICAL | wxSL_INVERSE);
      noteControls.p_Spin = new wxSpinCtrlDouble(
        pBoxWindow,
        wxID_ANY,
        wxEmptyString,
        wxDefaultPosition,
        wxSize(SPIN_WIDTH, -1));
      // A fixed size keeps the layout stable when the label changes
      noteControls.p_InheritedLabel = new wxStaticText(
        pBoxWindow,
        wxID_ANY,
        wxEmptyString,
        wxDefaultPosition,
        wxSize(SPIN_WIDTH, -1),
        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);
      noteControls.p_InheritedLabel->SetToolTip(
        _("The pipe inherits this tone balance from its rank, windchest or "
          "organ. Move the slider to give the pipe its own tone balance"));
      noteControls.p_Slider->Bind(
        wxEVT_SLIDER, [this, noteControlI](wxCommandEvent &) {
          OnNoteChanged(
            noteControlI,
            slider_to_value(
              m_NoteControls[noteControlI].p_Slider->GetValue(),
              SETTING_LIMITS[m_Setting]),
            m_NoteControls[noteControlI].p_Slider);
        });
      noteControls.p_Spin->Bind(
        wxEVT_SPINCTRLDOUBLE, [this, noteControlI](wxSpinDoubleEvent &) {
          OnNoteChanged(
            noteControlI,
            m_NoteControls[noteControlI].p_Spin->GetValue(),
            m_NoteControls[noteControlI].p_Spin);
        });
      pColumn->Add(
        new wxStaticText(pBoxWindow, wxID_ANY, note_name(notes[noteI])),
        0,
        wxALIGN_CENTER_HORIZONTAL);
      pColumn->Add(noteControls.p_Slider, 1, wxALIGN_CENTER_HORIZONTAL);
      pColumn->Add(noteControls.p_Spin, 0, wxALIGN_CENTER_HORIZONTAL);
      pColumn->Add(noteControls.p_InheritedLabel, 0, wxALIGN_CENTER_HORIZONTAL);
      pNotesRow->Add(pColumn, 0, wxALL, 2);
      m_NoteControls.push_back(noteControls);
    }
    octaveControls.nNoteControls
      = m_NoteControls.size() - octaveControls.firstNoteControlI;

    // QUICK: the left and the right end of a linear ramp over the octave
    wxBoxSizer *const pQuick = new wxBoxSizer(wxHORIZONTAL);

    octaveControls.p_LeftQuick = new wxSlider(
      pBoxWindow, wxID_ANY, 0, -1, 1, wxDefaultPosition, wxSize(120, -1));
    octaveControls.p_RightQuick = new wxSlider(
      pBoxWindow, wxID_ANY, 0, -1, 1, wxDefaultPosition, wxSize(120, -1));
    octaveControls.p_LeftQuick->Bind(
      wxEVT_SLIDER,
      [this, octaveI](wxCommandEvent &) { OnQuickChanged(octaveI); });
    octaveControls.p_RightQuick->Bind(
      wxEVT_SLIDER,
      [this, octaveI](wxCommandEvent &) { OnQuickChanged(octaveI); });
    pQuick->Add(
      new wxStaticText(pBoxWindow, wxID_ANY, _("QUICK")),
      0,
      wxALIGN_CENTER_VERTICAL | wxRIGHT,
      4);
    pQuick->Add(octaveControls.p_LeftQuick, 1);
    pQuick->Add(octaveControls.p_RightQuick, 1);
    pBox->Add(pNotesRow, 1, wxEXPAND);
    pBox->Add(pQuick, 0, wxEXPAND | wxTOP, 3);
    pOctaves->Add(pBox, 0, wxEXPAND | wxALL, 3);
    m_OctaveControls.push_back(octaveControls);
  }
  pParent->SetSizer(pOctaves);
}

GOVoicingDialog::NoteDisplay GOVoicingDialog::TakeNoteDisplay(
  unsigned midiNote) const {
  const std::optional<float> ownValue
    = m_Voicing.TakeSettingValueFromMidiNote(midiNote, m_Setting);
  NoteDisplay display = {!ownValue.has_value(), false, ownValue.value_or(0.0f)};

  // A tone balance of 0 is inherited, so show the effective one
  if (m_Setting == GOPipeVoicing::SETTING_TONE_BALANCE && ownValue == 0.0f) {
    const std::optional<int> effectiveValue
      = m_Voicing.TakeEffectiveToneBalanceFromMidiNote(midiNote);

    if (!effectiveValue.has_value())
      // the pipes of the note inherit different values
      display.isMixed = true;
    else if (*effectiveValue != 0) {
      display.isInherited = true;
      display.value = *effectiveValue;
    }
  }
  return display;
}

void GOVoicingDialog::ApplySettingLimits() {
  const SettingLimits &limits = SETTING_LIMITS[m_Setting];
  const int sliderMin = (int)(limits.sliderMin * limits.sliderScale);
  const int sliderMax = (int)(limits.sliderMax * limits.sliderScale);
  const bool wasRefreshing = m_IsRefreshing;

  m_IsRefreshing = true;
  p_MasterSlider->SetRange(sliderMin, sliderMax);
  p_MasterSpin->SetRange(limits.spinMin, limits.spinMax);
  p_MasterSpin->SetIncrement(limits.spinStep);
  p_MasterSpin->SetDigits(limits.nDigits);
  for (NoteControls &noteControls : m_NoteControls) {
    // another setting is shown now, so every control must be updated
    noteControls.isShownDisplayValid = false;
    noteControls.p_Slider->SetRange(sliderMin, sliderMax);
    noteControls.p_Spin->SetRange(limits.spinMin, limits.spinMax);
    noteControls.p_Spin->SetIncrement(limits.spinStep);
    noteControls.p_Spin->SetDigits(limits.nDigits);
  }
  for (OctaveControls &octaveControls : m_OctaveControls) {
    octaveControls.p_LeftQuick->SetRange(sliderMin, sliderMax);
    octaveControls.p_RightQuick->SetRange(sliderMin, sliderMax);
  }
  m_IsRefreshing = wasRefreshing;
}

void GOVoicingDialog::RefreshNote(
  unsigned noteControlI, const wxWindow *pSource) {
  NoteControls &noteControls = m_NoteControls[noteControlI];
  const NoteDisplay display = TakeNoteDisplay(noteControls.midiNoteNumber);

  // Writing a control is slow, so only the controls with a new value are
  // written, and never the one the user is moving
  if (
    !noteControls.isShownDisplayValid || display != noteControls.shownDisplay) {
    const int sliderValue
      = value_to_slider(display.value, SETTING_LIMITS[m_Setting]);

    noteControls.shownDisplay = display;
    noteControls.isShownDisplayValid = true;
    if (
      pSource != noteControls.p_Slider
      && noteControls.p_Slider->GetValue() != sliderValue)
      noteControls.p_Slider->SetValue(sliderValue);
    if (pSource != noteControls.p_Spin) {
      // The pipes of a mixed note have no common value to show
      if (display.isMixed)
        noteControls.p_Spin->SetValue(wxEmptyString);
      else
        noteControls.p_Spin->SetValue(display.value);
    }
    noteControls.p_InheritedLabel->SetLabel(
      display.isInherited ? _("inherited") : wxString());
    noteControls.p_Spin->SetForegroundColour(
      display.isInherited ? wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT)
                          : wxNullColour);
    noteControls.p_Spin->Refresh();
  }
}

void GOVoicingDialog::RefreshQuick(unsigned octaveI) {
  const OctaveControls &octaveControls = m_OctaveControls[octaveI];
  const SettingLimits &limits = SETTING_LIMITS[m_Setting];
  const unsigned lastI
    = octaveControls.firstNoteControlI + octaveControls.nNoteControls - 1;
  const int leftValue = value_to_slider(
    TakeNoteDisplay(
      m_NoteControls[octaveControls.firstNoteControlI].midiNoteNumber)
      .value,
    limits);
  const int rightValue = value_to_slider(
    TakeNoteDisplay(m_NoteControls[lastI].midiNoteNumber).value, limits);

  if (octaveControls.p_LeftQuick->GetValue() != leftValue)
    octaveControls.p_LeftQuick->SetValue(leftValue);
  if (octaveControls.p_RightQuick->GetValue() != rightValue)
    octaveControls.p_RightQuick->SetValue(rightValue);
}

void GOVoicingDialog::RefreshAll() {
  m_IsRefreshing = true;
  for (unsigned nNoteControls = m_NoteControls.size(), noteControlI = 0;
       noteControlI < nNoteControls;
       noteControlI++)
    RefreshNote(noteControlI);
  for (unsigned nOctaves = m_OctaveControls.size(), octaveI = 0;
       octaveI < nOctaves;
       octaveI++)
    RefreshQuick(octaveI);
  p_ResetButton->Enable(m_Voicing.IsAnyVoicedPipeModified());
  m_IsRefreshing = false;
}

void GOVoicingDialog::OnSettingChanged() {
  m_Setting
    = (GOPipeVoicing::ChangedSettingSelector)p_SettingChoice->GetSelection();
  ApplySettingLimits();
  p_MasterSlider->SetValue(0);
  p_MasterSpin->SetValue(0);
  RefreshAll();
}

void GOVoicingDialog::OnMasterChanged(double value) {
  if (!m_IsRefreshing) {
    m_Voicing.ApplySettingValueToAllPipes(m_Setting, (float)value);
    RefreshAll();
    m_IsRefreshing = true;
    p_MasterSlider->SetValue(value_to_slider(value, SETTING_LIMITS[m_Setting]));
    p_MasterSpin->SetValue(value);
    m_IsRefreshing = false;
  }
}

void GOVoicingDialog::OnNoteChanged(
  unsigned noteControlI, double value, const wxWindow *pSource) {
  if (!m_IsRefreshing) {
    const unsigned octaveI = m_NoteControls[noteControlI].octaveI;

    m_Voicing.ApplySettingValueToMidiNote(
      m_NoteControls[noteControlI].midiNoteNumber, m_Setting, (float)value);
    m_IsRefreshing = true;
    RefreshNote(noteControlI, pSource);
    RefreshQuick(octaveI);
    p_ResetButton->Enable();
    m_IsRefreshing = false;
  }
}

void GOVoicingDialog::OnQuickChanged(unsigned octaveI) {
  if (!m_IsRefreshing) {
    const OctaveControls &octaveControls = m_OctaveControls[octaveI];
    const SettingLimits &limits = SETTING_LIMITS[m_Setting];
    const unsigned lastI
      = octaveControls.firstNoteControlI + octaveControls.nNoteControls - 1;

    m_Voicing.ApplySettingRampToMidiNotes(
      m_NoteControls[octaveControls.firstNoteControlI].midiNoteNumber,
      m_NoteControls[lastI].midiNoteNumber,
      m_Setting,
      (float)slider_to_value(octaveControls.p_LeftQuick->GetValue(), limits),
      (float)slider_to_value(octaveControls.p_RightQuick->GetValue(), limits));
    m_IsRefreshing = true;
    for (unsigned noteControlI = octaveControls.firstNoteControlI;
         noteControlI <= lastI;
         noteControlI++)
      RefreshNote(noteControlI);
    p_ResetButton->Enable();
    m_IsRefreshing = false;
  }
}

void GOVoicingDialog::OnReset() {
  m_Voicing.RevertVoicedPipeSettings();
  RefreshAll();
}

void GOVoicingDialog::OnSave() {
  if (!f_SaveSettings || f_SaveSettings()) {
    // The values are saved, so a close must not ask again
    m_Voicing.SetVoicedNodes({});
    Close();
  } else
    wxMessageBox(
      _("The settings could not be saved"),
      _("Voicing"),
      wxOK | wxICON_ERROR,
      this);
}

void GOVoicingDialog::OnCloseWindow(wxCloseEvent &event) {
  bool isClosing = true;

  if (event.CanVeto() && m_Voicing.IsAnyVoicedPipeModified()) {
    const int answer = wxMessageBox(
      _("Save the voicing changes? Choose No to restore the values from when "
        "this window was opened."),
      _("Voicing"),
      wxYES_NO | wxCANCEL | wxICON_QUESTION,
      this);

    if (answer == wxYES)
      isClosing = !f_SaveSettings || f_SaveSettings();
    else if (answer == wxNO)
      m_Voicing.RevertVoicedPipeSettings();
    else
      isClosing = false;
  }
  if (isClosing)
    Destroy();
  else
    event.Veto();
}
