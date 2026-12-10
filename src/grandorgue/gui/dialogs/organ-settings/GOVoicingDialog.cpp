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
#include <vector>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/gdicmn.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include "gui/dialogs/common/GODialogSizeSet.h"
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
static const unsigned MAX_NAMED_NODES = 3;
static const int NOTE_SLIDER_HEIGHT = 110;
static const int NOTE_COLUMN_BORDER = 2;
static const int SPIN_WIDTH = 48;

// The captions of the notes imitate a keyboard. Both kinds have a background
// of their own, so that they look right with any theme of the system
static const wxColour WHITE_KEY_BACKGROUND(235, 235, 235);
static const wxColour WHITE_KEY_FOREGROUND(20, 20, 20);
static const wxColour BLACK_KEY_BACKGROUND(40, 40, 40);
static const wxColour BLACK_KEY_FOREGROUND(235, 235, 235);

static bool is_black_key(unsigned midiNoteNumber) {
  const unsigned noteInOctave = midiNoteNumber % NOTES_PER_OCTAVE;

  return noteInOctave == 1 || noteInOctave == 3 || noteInOctave == 6
    || noteInOctave == 8 || noteInOctave == 10;
}

static wxString note_name(unsigned midiNoteNumber) {
  static const char *const NAMES[NOTES_PER_OCTAVE]
    = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

  return wxString::Format(
    wxT("%s%d"),
    wxString::FromUTF8(NAMES[midiNoteNumber % NOTES_PER_OCTAVE]),
    (int)(midiNoteNumber / NOTES_PER_OCTAVE) - 1);
}

/**
 * The names of a few nodes, or their number if there are many. The nodes are
 * in the order of their addresses, so the names are sorted
 */
static wxString make_title(const std::set<GOPipeConfigNode *> &mpNodes) {
  std::vector<wxString> names;

  for (const GOPipeConfigNode *pNode : mpNodes)
    names.push_back(pNode->GetName());
  std::sort(names.begin(), names.end());

  const unsigned nNames = names.size();
  wxString description;

  if (nNames <= MAX_NAMED_NODES)
    for (unsigned nameI = 0; nameI < nNames; nameI++)
      description += (nameI ? wxT(", ") : wxT("")) + names[nameI];
  else
    description = wxString::Format(_("%u items"), nNames);
  return wxString::Format(_("Voicing - %s"), description);
}

/**
 * The selector of the size keeper of the window. Every selection has its own
 * window size, so it is made of the names of the first nodes and the count
 */
static wxString make_selector(const std::set<GOPipeConfigNode *> &mpNodes) {
  std::vector<wxString> names;
  wxString selector;

  for (const GOPipeConfigNode *pNode : mpNodes)
    names.push_back(pNode->GetName());
  std::sort(names.begin(), names.end());

  const unsigned nNames = names.size();

  for (unsigned nameI = 0; nameI < nNames && nameI < MAX_NAMED_NODES; nameI++)
    selector += (nameI ? wxT(",") : wxT("")) + names[nameI];
  if (nNames > MAX_NAMED_NODES)
    selector += wxString::Format(wxT("+%u"), nNames);
  return selector;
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
  GODialogSizeSet &dialogSizes,
  const std::set<GOPipeConfigNode *> &mpNodes,
  const std::function<void(GOVoicingDialog &)> &fOnHidden,
  const std::function<void(GOVoicingDialog &, const std::vector<unsigned> &)>
    &fOnPipesChanged)
  : GOSimpleDialog(
    pParent,
    wxT("Voicing"),
    make_title(mpNodes),
    dialogSizes,
    make_selector(mpNodes),
    0,
    wxCLOSE | wxHELP),
    f_OnHidden(fOnHidden),
    f_OnPipesChanged(fOnPipesChanged),
    m_Setting(GOPipeVoicing::SETTING_GAIN),
    m_IsRefreshing(false),
    p_SettingChoice(nullptr),
    p_MasterSlider(nullptr),
    p_MasterSpin(nullptr),
    p_ResetButton(nullptr) {
  m_Voicing.SetVoicedNodes(
    std::vector<GOPipeConfigNode *>(mpNodes.begin(), mpNodes.end()));

  wxBoxSizer *const pMainSizer = new wxBoxSizer(wxVERTICAL);

  pMainSizer->Add(CreateTopRow(), 0, wxEXPAND | wxALL, 5);

  // The note controls scroll, so the window can be small (a 1024x600 screen)
  wxScrolledWindow *const pScroll = new wxScrolledWindow(
    this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxVSCROLL);

  pScroll->SetScrollRate(10, 10);
  pScroll->SetMinSize(wxSize(200, 150));
  CreateNoteControls(pScroll);
  pScroll->FitInside();
  pMainSizer->Add(pScroll, 1, wxEXPAND | wxLEFT | wxRIGHT, 5);

  // Reset is added to the standard buttons (Close, Help) at their left side
  wxSizer *const pButtonSizer = GetButtonSizer();

  p_ResetButton = new wxButton(this, wxID_ANY, _("Reset"));
  if (pButtonSizer)
    pButtonSizer->Insert(
      0, p_ResetButton, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
  LayoutWithInnerSizer(pMainSizer);

  // The default size. It is replaced by the size kept from the previous session
  const wxRect displayRect = wxGetClientDisplayRect();

  SetSize(
    std::min(1000, displayRect.width - 16),
    std::min(560, displayRect.height - 60));

  p_ResetButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { OnReset(); });

  ApplySettingLimits();
  RefreshAll();
}

wxSizer *GOVoicingDialog::CreateTopRow() {
  wxBoxSizer *const pRow = new wxBoxSizer(wxHORIZONTAL);

  p_SettingChoice = new wxChoice(this, wxID_ANY);
  p_SettingChoice->Append(_("Gain (dB)"));
  p_SettingChoice->Append(_("Manual tuning (cent)"));
  p_SettingChoice->Append(_("Auto-tuning correction (cent)"));
  p_SettingChoice->Append(_("Tone balance"));
  p_SettingChoice->SetSelection(m_Setting);
  p_SettingChoice->Bind(
    wxEVT_CHOICE, [this](wxCommandEvent &) { OnSettingChanged(); });
  pRow->Add(
    new wxStaticText(this, wxID_ANY, _("Setting:")),
    0,
    wxALIGN_CENTER_VERTICAL | wxRIGHT,
    5);
  pRow->Add(p_SettingChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 20);

  pRow->Add(
    new wxStaticText(this, wxID_ANY, _("MSTR (all pipes):")),
    0,
    wxALIGN_CENTER_VERTICAL | wxRIGHT,
    5);
  p_MasterSlider = new wxSlider(
    this, wxID_ANY, 0, -1, 1, wxDefaultPosition, wxSize(200, -1));
  p_MasterSpin = new wxSpinCtrlDouble(
    this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1));

  // wxEVT_SLIDER is sent on wxMSW only when the thumb is released, so the
  // dragging is handled by wxEVT_SCROLL_THUMBTRACK. Releasing the thumb sends
  // both. The second one changes nothing because the value is the same
  const auto fOnMasterSlider = [this]() {
    OnMasterChanged(
      slider_to_value(p_MasterSlider->GetValue(), SETTING_LIMITS[m_Setting]));
  };

  p_MasterSlider->Bind(
    wxEVT_SLIDER, [fOnMasterSlider](wxCommandEvent &) { fOnMasterSlider(); });
  p_MasterSlider->Bind(
    wxEVT_SCROLL_THUMBTRACK,
    [fOnMasterSlider](wxScrollEvent &) { fOnMasterSlider(); });
  p_MasterSpin->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxSpinDoubleEvent &) {
    OnMasterChanged(p_MasterSpin->GetValue());
  });
  pRow->Add(p_MasterSlider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  pRow->Add(p_MasterSpin, 0, wxALIGN_CENTER_VERTICAL);
  return pRow;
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
    int captionHeight = 0;

    octaveControls.firstNoteControlI = m_NoteControls.size();
    for (; noteI < nNotes && notes[noteI] / NOTES_PER_OCTAVE == octave;
         noteI++) {
      const unsigned noteControlI = m_NoteControls.size();
      const bool isBlackKey = is_black_key(notes[noteI]);
      wxBoxSizer *const pColumn = new wxBoxSizer(wxVERTICAL);
      NoteControls noteControls;

      noteControls.midiNoteNumber = notes[noteI];
      noteControls.octaveI = octaveI;
      noteControls.shownDisplay = {false, false, 0.0};
      noteControls.isShownDisplayValid = false;
      noteControls.pSlider = new wxSlider(
        pBoxWindow,
        wxID_ANY,
        0,
        -1,
        1,
        wxDefaultPosition,
        wxSize(-1, NOTE_SLIDER_HEIGHT),
        wxSL_VERTICAL | wxSL_INVERSE);
      noteControls.pSpin = new wxSpinCtrlDouble(
        pBoxWindow,
        wxID_ANY,
        wxEmptyString,
        wxDefaultPosition,
        wxSize(SPIN_WIDTH, -1));
      // A fixed size keeps the layout stable when the label changes
      noteControls.pInheritedLabel = new wxStaticText(
        pBoxWindow,
        wxID_ANY,
        wxEmptyString,
        wxDefaultPosition,
        wxSize(SPIN_WIDTH, -1),
        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);
      noteControls.pInheritedLabel->SetToolTip(
        _("The pipe inherits this tone balance from its rank, windchest or "
          "organ. Move the slider to give the pipe its own tone balance"));

      wxStaticText *const pCaption = new wxStaticText(
        pBoxWindow,
        wxID_ANY,
        note_name(notes[noteI]),
        wxDefaultPosition,
        wxSize(SPIN_WIDTH, -1),
        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);

      pCaption->SetBackgroundColour(
        isBlackKey ? BLACK_KEY_BACKGROUND : WHITE_KEY_BACKGROUND);
      pCaption->SetForegroundColour(
        isBlackKey ? BLACK_KEY_FOREGROUND : WHITE_KEY_FOREGROUND);
      captionHeight = pCaption->GetSize().y;

      // See the master slider about the two events
      const auto fOnNoteSlider = [this, noteControlI]() {
        OnNoteChanged(
          noteControlI,
          slider_to_value(
            m_NoteControls[noteControlI].pSlider->GetValue(),
            SETTING_LIMITS[m_Setting]),
          m_NoteControls[noteControlI].pSlider);
      };

      noteControls.pSlider->Bind(
        wxEVT_SLIDER, [fOnNoteSlider](wxCommandEvent &) { fOnNoteSlider(); });
      noteControls.pSlider->Bind(
        wxEVT_SCROLL_THUMBTRACK,
        [fOnNoteSlider](wxScrollEvent &) { fOnNoteSlider(); });
      noteControls.pSpin->Bind(
        wxEVT_SPINCTRLDOUBLE, [this, noteControlI](wxSpinDoubleEvent &) {
          OnNoteChanged(
            noteControlI,
            m_NoteControls[noteControlI].pSpin->GetValue(),
            m_NoteControls[noteControlI].pSpin);
        });
      pColumn->Add(pCaption, 0, wxALIGN_CENTER_HORIZONTAL);
      pColumn->Add(noteControls.pSlider, 1, wxALIGN_CENTER_HORIZONTAL);
      pColumn->Add(noteControls.pSpin, 0, wxALIGN_CENTER_HORIZONTAL);
      pColumn->Add(noteControls.pInheritedLabel, 0, wxALIGN_CENTER_HORIZONTAL);
      pNotesRow->Add(pColumn, 0, wxALL, NOTE_COLUMN_BORDER);
      m_NoteControlIndicesByMidiNote[noteControls.midiNoteNumber]
        = m_NoteControls.size();
      m_NoteControls.push_back(noteControls);
    }
    octaveControls.nNoteControls
      = m_NoteControls.size() - octaveControls.firstNoteControlI;
    pBox->Add(pNotesRow, 1, wxEXPAND);

    // QUICK: the left and the right end of a linear ramp over the octave. The
    // sliders are outside the box next to the first and the last note, at the
    // height of the note sliders
    int boxBorderTop = 0;
    int boxBorderOther = 0; // not used

    pBox->GetStaticBox()->GetBordersForSizer(&boxBorderTop, &boxBorderOther);

    const int quickTopBorder
      = boxBorderTop + NOTE_COLUMN_BORDER + captionHeight;
    const auto fCreateQuick = [&](const wxString &toolTip) {
      wxSlider *const pQuick = new wxSlider(
        pParent,
        wxID_ANY,
        0,
        -1,
        1,
        wxDefaultPosition,
        wxSize(-1, NOTE_SLIDER_HEIGHT),
        wxSL_VERTICAL | wxSL_INVERSE);
      const auto fOnQuickSlider
        = [this, octaveI]() { OnQuickChanged(octaveI); };

      pQuick->SetToolTip(toolTip);
      pQuick->Bind(
        wxEVT_SLIDER, [fOnQuickSlider](wxCommandEvent &) { fOnQuickSlider(); });
      pQuick->Bind(wxEVT_SCROLL_THUMBTRACK, [fOnQuickSlider](wxScrollEvent &) {
        fOnQuickSlider();
      });
      return pQuick;
    };

    octaveControls.pLeftQuick = fCreateQuick(
      _("Quick: the value of the first note of the octave. The notes between "
        "the two quick sliders get a linear ramp"));
    octaveControls.pRightQuick = fCreateQuick(
      _("Quick: the value of the last note of the octave. The notes between "
        "the two quick sliders get a linear ramp"));

    // The row is not expanded, so every quick slider stays next to its note
    wxBoxSizer *const pOctaveRow = new wxBoxSizer(wxHORIZONTAL);

    pOctaveRow->Add(octaveControls.pLeftQuick, 0, wxTOP, quickTopBorder);
    pOctaveRow->Add(pBox, 0);
    pOctaveRow->Add(octaveControls.pRightQuick, 0, wxTOP, quickTopBorder);
    pOctaves->Add(pOctaveRow, 0, wxALL, 3);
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
    noteControls.pSlider->SetRange(sliderMin, sliderMax);
    noteControls.pSpin->SetRange(limits.spinMin, limits.spinMax);
    noteControls.pSpin->SetIncrement(limits.spinStep);
    noteControls.pSpin->SetDigits(limits.nDigits);
  }
  for (OctaveControls &octaveControls : m_OctaveControls) {
    octaveControls.pLeftQuick->SetRange(sliderMin, sliderMax);
    octaveControls.pRightQuick->SetRange(sliderMin, sliderMax);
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
      pSource != noteControls.pSlider
      && noteControls.pSlider->GetValue() != sliderValue)
      noteControls.pSlider->SetValue(sliderValue);
    if (pSource != noteControls.pSpin) {
      // The pipes of a mixed note have no common value to show
      if (display.isMixed)
        noteControls.pSpin->SetValue(wxEmptyString);
      else
        noteControls.pSpin->SetValue(display.value);
    }
    noteControls.pInheritedLabel->SetLabel(
      display.isInherited ? _("inherited") : wxString());
    noteControls.pSpin->SetForegroundColour(
      display.isInherited ? wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT)
                          : wxNullColour);
    noteControls.pSpin->Refresh();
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

  if (octaveControls.pLeftQuick->GetValue() != leftValue)
    octaveControls.pLeftQuick->SetValue(leftValue);
  if (octaveControls.pRightQuick->GetValue() != rightValue)
    octaveControls.pRightQuick->SetValue(rightValue);
}

void GOVoicingDialog::UpdateResetButton() {
  if (p_ResetButton)
    p_ResetButton->Enable(m_Voicing.IsAnyVoicedPipeModified());
}

void GOVoicingDialog::RefreshAll() {
  const bool wasRefreshing = m_IsRefreshing;

  m_IsRefreshing = true;
  for (unsigned nNoteControls = m_NoteControls.size(), noteControlI = 0;
       noteControlI < nNoteControls;
       noteControlI++)
    RefreshNote(noteControlI);
  for (unsigned nOctaves = m_OctaveControls.size(), octaveI = 0;
       octaveI < nOctaves;
       octaveI++)
    RefreshQuick(octaveI);
  UpdateResetButton();
  m_IsRefreshing = wasRefreshing;
}

void GOVoicingDialog::RefreshMidiNotes(const std::vector<unsigned> &midiNotes) {
  const bool wasRefreshing = m_IsRefreshing;
  std::set<unsigned> octaveIs;

  m_IsRefreshing = true;
  for (unsigned midiNote : midiNotes) {
    const auto it = m_NoteControlIndicesByMidiNote.find(midiNote);

    // The note may be voiced by another window only
    if (it != m_NoteControlIndicesByMidiNote.end()) {
      RefreshNote(it->second);
      octaveIs.insert(m_NoteControls[it->second].octaveI);
    }
  }
  for (unsigned octaveI : octaveIs)
    RefreshQuick(octaveI);
  UpdateResetButton();
  m_IsRefreshing = wasRefreshing;
}

void GOVoicingDialog::NotifyPipesChanged(
  const std::vector<unsigned> &midiNotes) {
  if (f_OnPipesChanged)
    f_OnPipesChanged(*this, midiNotes);
}

void GOVoicingDialog::OnSettingChanged() {
  const int selection = p_SettingChoice->GetSelection();
  const int nSettings = sizeof SETTING_LIMITS / sizeof SETTING_LIMITS[0];

  if (selection >= 0 && selection < nSettings)
    m_Setting = (GOPipeVoicing::ChangedSettingSelector)selection;
  ApplySettingLimits();
  m_IsRefreshing = true;
  p_MasterSlider->SetValue(0);
  p_MasterSpin->SetValue(0);
  m_IsRefreshing = false;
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
    NotifyPipesChanged(m_Voicing.GetVoicedMidiNotes());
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
    // Setting a value back to the old one changes nothing
    UpdateResetButton();
    m_IsRefreshing = false;
    NotifyPipesChanged({m_NoteControls[noteControlI].midiNoteNumber});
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
      (float)slider_to_value(octaveControls.pLeftQuick->GetValue(), limits),
      (float)slider_to_value(octaveControls.pRightQuick->GetValue(), limits));
    m_IsRefreshing = true;

    std::vector<unsigned> midiNotes;

    for (unsigned noteControlI = octaveControls.firstNoteControlI;
         noteControlI <= lastI;
         noteControlI++) {
      RefreshNote(noteControlI);
      midiNotes.push_back(m_NoteControls[noteControlI].midiNoteNumber);
    }
    UpdateResetButton();
    m_IsRefreshing = false;
    NotifyPipesChanged(midiNotes);
  }
}

void GOVoicingDialog::OnReset() {
  m_Voicing.RevertVoicedPipeSettings();
  RefreshAll();
  // The master controls keep the last value that was applied to all pipes
  m_IsRefreshing = true;
  p_MasterSlider->SetValue(0);
  p_MasterSpin->SetValue(0);
  m_IsRefreshing = false;
  NotifyPipesChanged(m_Voicing.GetVoicedMidiNotes());
}

void GOVoicingDialog::OnHide() {
  // The window is destroyed after this, so it must be forgotten now
  if (f_OnHidden)
    f_OnHidden(*this);
  GOSimpleDialog::OnHide();
}
