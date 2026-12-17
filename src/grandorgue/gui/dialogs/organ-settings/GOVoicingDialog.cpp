/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOVoicingDialog.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include <wx/arrstr.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/gdicmn.h>
#include <wx/menu.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include "gui/dialogs/common/GODialogSizeSet.h"
#include "gui/size/GOAdditionalSizeKeeper.h"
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
/** The key of the layout in the size keeper of the window */
static const wxString WX_HORIZONTAL_OCTAVES = wxT("HorizontalOctaves");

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
 * The names of the voiced nodes, in a stable order
 * @param mpNodes the voiced nodes
 * @return their names, sorted
 */
static wxArrayString take_sorted_names(
  const std::set<GOPipeConfigNode *> &mpNodes) {
  wxArrayString names;

  for (const GOPipeConfigNode *pNode : mpNodes)
    names.Add(pNode->GetName());
  names.Sort();
  return names;
}

/**
 * The names of a few nodes, or their number if there are many
 * @param mpNodes the voiced nodes
 * @return the window title
 */
static wxString make_title(const std::set<GOPipeConfigNode *> &mpNodes) {
  const wxArrayString names = take_sorted_names(mpNodes);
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
 * The selector of the size keeper of the window. Every selection keeps its
 * own size, and wxJoin escaping makes the key unique per set of names
 * @param mpNodes the voiced nodes
 * @return the selector for GODialogSizeSet
 */
static wxString make_sizekeeper_selector(
  const std::set<GOPipeConfigNode *> &mpNodes) {
  return wxJoin(take_sorted_names(mpNodes), wxT(','));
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

/**
 * Calls fHandle while the slider is dragged and when it is released.
 * wxEVT_SLIDER is sent on wxMSW only when the thumb is released, so the
 * dragging is handled by wxEVT_SCROLL_THUMBTRACK. Releasing the thumb sends
 * both. The second one changes nothing because the value is the same
 */
template <typename F>
static void bind_slider_drag(wxSlider *pSlider, F fHandle) {
  pSlider->Bind(wxEVT_SLIDER, [fHandle](wxCommandEvent &) { fHandle(); });
  pSlider->Bind(
    wxEVT_SCROLL_THUMBTRACK, [fHandle](wxScrollEvent &) { fHandle(); });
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
    make_sizekeeper_selector(mpNodes),
    0,
    wxCLOSE | wxHELP),
    f_OnHidden(fOnHidden),
    f_OnPipesChanged(fOnPipesChanged),
    m_Setting(GOPipeVoicing::SETTING_GAIN),
    m_IsRefreshing(false),
    p_SettingChoice(nullptr),
    p_MasterSlider(nullptr),
    p_MasterSpin(nullptr),
    m_MasterOffset(0.0),
    p_RevertButton(nullptr),
    p_NoteScroll(nullptr),
    m_IsHorizontalLayout(false) {
  m_Voicing.SetVoicedNodes(
    std::vector<GOPipeConfigNode *>(mpNodes.begin(), mpNodes.end()));

  wxBoxSizer *const pMainSizer = new wxBoxSizer(wxVERTICAL);

  pMainSizer->Add(CreateTopRow(), 0, wxEXPAND | wxALL, 5);

  // The note controls scroll, so the window can be small (a 1024x600 screen)
  p_NoteScroll = new wxScrolledWindow(
    this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxVSCROLL);
  p_NoteScroll->SetScrollRate(10, 10);
  p_NoteScroll->SetMinSize(wxSize(200, 150));
  p_NoteScroll->SetToolTip(
    _("Right-click to place the octaves side by side or one under another"));
  p_NoteScroll->Bind(
    wxEVT_CONTEXT_MENU, &GOVoicingDialog::OnLayoutContextMenu, this);
  CreateNoteControls(p_NoteScroll);
  p_NoteScroll->FitInside();
  pMainSizer->Add(p_NoteScroll, 1, wxEXPAND | wxLEFT | wxRIGHT, 5);

  // The button bar is Help - Center handles - (stretch) - Revert - Close
  wxSizer *const pButtonSizer = GetButtonSizer();
  wxButton *const pCenterButton
    = new wxButton(this, wxID_ANY, _("Center handles"));

  p_RevertButton = new wxButton(this, wxID_ANY, _("Revert"));
  pCenterButton->SetToolTip(
    _("Returns the All pipes handle and the octave handles to 0 without "
      "changing any pipe. The next move of a handle starts from 0"));
  p_RevertButton->SetToolTip(
    _("Restores the values that the pipes had when this window was opened"));
  if (pButtonSizer) {
    // The standard items are Help, a stretch spacer and Close, in this order,
    // from index 1. Revert goes after the stretch, before Close
    pButtonSizer->Insert(
      3, p_RevertButton, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    // Center handles goes right after Help
    pButtonSizer->Insert(
      2, pCenterButton, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, 2);
    pButtonSizer->InsertSpacer(2, 10);
  }

  LayoutWithInnerSizer(pMainSizer);

  // The default size. It is replaced by the size kept from the previous session
  const wxRect displayRect = wxGetClientDisplayRect();

  SetSize(
    std::min(1000, displayRect.width - 16),
    std::min(560, displayRect.height - 60));

  pCenterButton->Bind(
    wxEVT_BUTTON, [this](wxCommandEvent &) { ZeroHandles(); });
  p_RevertButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { OnRevert(); });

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
    new wxStaticText(this, wxID_ANY, _("All pipes:")),
    0,
    wxALIGN_CENTER_VERTICAL | wxRIGHT,
    5);
  p_MasterSlider = new wxSlider(
    this, wxID_ANY, 0, -1, 1, wxDefaultPosition, wxSize(200, -1));
  p_MasterSpin = new wxSpinCtrlDouble(
    this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1));

  const wxString masterToolTip = _(
    "Adds the change of this handle to all pipes. The differences between the "
    "pipes are kept");

  p_MasterSlider->SetToolTip(masterToolTip);
  p_MasterSpin->SetToolTip(masterToolTip);
  bind_slider_drag(p_MasterSlider, [this]() {
    OnMasterChanged(
      slider_to_value(p_MasterSlider->GetValue(), SETTING_LIMITS[m_Setting]));
  });
  p_MasterSpin->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxSpinDoubleEvent &) {
    OnMasterChanged(p_MasterSpin->GetValue());
  });
  pRow->Add(p_MasterSlider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  pRow->Add(p_MasterSpin, 0, wxALIGN_CENTER_VERTICAL);

  return pRow;
}

void GOVoicingDialog::CreateNoteControls(wxWindow *pParent) {
  wxBoxSizer *const pOctaves
    = new wxBoxSizer(m_IsHorizontalLayout ? wxHORIZONTAL : wxVERTICAL);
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

      bind_slider_drag(noteControls.pSlider, [this, noteControlI]() {
        OnNoteChanged(
          noteControlI,
          slider_to_value(
            m_NoteControls[noteControlI].pSlider->GetValue(),
            SETTING_LIMITS[m_Setting]),
          m_NoteControls[noteControlI].pSlider);
      });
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

    // The quick handles are outside the box next to the first and the last
    // note, at the height of the note sliders. The check box under a handle
    // links it with the neighbouring handles
    int boxBorderTop = 0;
    int boxBorderOther = 0; // not used

    pBox->GetStaticBox()->GetBordersForSizer(&boxBorderTop, &boxBorderOther);

    const int quickTopBorder
      = boxBorderTop + NOTE_COLUMN_BORDER + captionHeight;
    const auto fCreateQuick
      = [&](bool isRight, wxSlider *&outPQuick, wxCheckBox *&outPLink) {
          outPQuick = new wxSlider(
            pParent,
            wxID_ANY,
            0,
            -1,
            1,
            wxDefaultPosition,
            wxSize(-1, NOTE_SLIDER_HEIGHT),
            wxSL_VERTICAL | wxSL_INVERSE);
          outPLink = new wxCheckBox(pParent, wxID_ANY, wxEmptyString);
          outPQuick->SetToolTip(
            isRight ? _("Adds the change of this handle to the notes of the "
                        "octave, more to the last note and less to the first "
                        "one")
                    : _("Adds the change of this handle to the notes of the "
                        "octave, more to the first note and less to the last "
                        "one"));
          outPLink->SetToolTip(
            _("Link: this handle moves together with the neighbouring ticked "
              "handles of this and of the adjacent octaves"));
          bind_slider_drag(outPQuick, [this, octaveI, isRight]() {
            OnQuickChanged(octaveI, isRight);
          });
        };

    octaveControls.leftOffset = 0.0;
    octaveControls.rightOffset = 0.0;
    fCreateQuick(false, octaveControls.pLeftQuick, octaveControls.pLeftLink);
    fCreateQuick(true, octaveControls.pRightQuick, octaveControls.pRightLink);

    // The row is not expanded, so every handle stays next to its note
    wxBoxSizer *const pOctaveRow = new wxBoxSizer(wxHORIZONTAL);
    wxBoxSizer *const pLeftColumn = new wxBoxSizer(wxVERTICAL);
    wxBoxSizer *const pRightColumn = new wxBoxSizer(wxVERTICAL);

    pLeftColumn->Add(octaveControls.pLeftQuick, 0, wxTOP, quickTopBorder);
    pLeftColumn->Add(octaveControls.pLeftLink, 0, wxALIGN_CENTER_HORIZONTAL);
    pRightColumn->Add(octaveControls.pRightQuick, 0, wxTOP, quickTopBorder);
    pRightColumn->Add(octaveControls.pRightLink, 0, wxALIGN_CENTER_HORIZONTAL);
    pOctaveRow->Add(pLeftColumn, 0);
    pOctaveRow->Add(pBox, 0);
    pOctaveRow->Add(pRightColumn, 0);
    pOctaves->Add(pOctaveRow, 0, wxALL | wxALIGN_TOP, 3);
    m_OctaveControls.push_back(octaveControls);
  }
  pParent->SetSizer(pOctaves);
}

void GOVoicingDialog::SetHorizontalLayout(bool isHorizontal) {
  if (isHorizontal != m_IsHorizontalLayout) {
    // The octave controls are recreated, so their state is saved
    const std::vector<OctaveControls> oldOctaveControls = m_OctaveControls;
    std::vector<std::array<bool, 2>> oldLinks;

    for (const OctaveControls &octaveControls : oldOctaveControls)
      oldLinks.push_back(
        {octaveControls.pLeftLink->GetValue(),
         octaveControls.pRightLink->GetValue()});

    m_IsHorizontalLayout = isHorizontal;
    m_IsRefreshing = true;
    p_NoteScroll->SetSizer(nullptr);
    p_NoteScroll->DestroyChildren();
    m_NoteControls.clear();
    m_NoteControlIndicesByMidiNote.clear();
    m_OctaveControls.clear();
    CreateNoteControls(p_NoteScroll);
    ApplySettingLimits();

    const SettingLimits &limits = SETTING_LIMITS[m_Setting];

    // The octaves are the same, because the voiced notes have not changed
    for (unsigned n = m_OctaveControls.size(), octaveI = 0; octaveI < n;
         octaveI++) {
      OctaveControls &octaveControls = m_OctaveControls[octaveI];

      octaveControls.leftOffset = oldOctaveControls[octaveI].leftOffset;
      octaveControls.rightOffset = oldOctaveControls[octaveI].rightOffset;
      octaveControls.pLeftQuick->SetValue(
        value_to_slider(octaveControls.leftOffset, limits));
      octaveControls.pRightQuick->SetValue(
        value_to_slider(octaveControls.rightOffset, limits));
      octaveControls.pLeftLink->SetValue(oldLinks[octaveI][0]);
      octaveControls.pRightLink->SetValue(oldLinks[octaveI][1]);
    }
    m_IsRefreshing = false;
    RefreshAll();
    p_NoteScroll->Layout();
    p_NoteScroll->FitInside();
  }
}

void GOVoicingDialog::OnLayoutContextMenu(wxContextMenuEvent &event) {
  wxMenu menu;
  wxMenuItem *const pItem
    = menu.AppendCheckItem(wxID_ANY, _("Octaves side by side"));
  const wxPoint screenPos = event.GetPosition();

  pItem->Check(m_IsHorizontalLayout);
  // The controls are destroyed by the switch, and the event may come from one
  // of them, so the switch is done after the menu is closed
  menu.Bind(
    wxEVT_MENU,
    [this](wxCommandEvent &) {
      CallAfter([this]() { SetHorizontalLayout(!m_IsHorizontalLayout); });
    },
    pItem->GetId());
  p_NoteScroll->PopupMenu(
    &menu,
    screenPos == wxDefaultPosition ? wxDefaultPosition
                                   : p_NoteScroll->ScreenToClient(screenPos));
}

void GOVoicingDialog::ApplyAdditionalSizes(
  const GOAdditionalSizeKeeper &sizeKeeper) {
  const int storedLayout = sizeKeeper.GetAdditionalSize(WX_HORIZONTAL_OCTAVES);

  // -1 means that no layout has been stored
  if (storedLayout >= 0)
    SetHorizontalLayout(storedLayout != 0);
}

void GOVoicingDialog::CaptureAdditionalSizes(
  GOAdditionalSizeKeeper &sizeKeeper) const {
  sizeKeeper.SetAdditionalSize(
    WX_HORIZONTAL_OCTAVES, m_IsHorizontalLayout ? 1 : 0);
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

void GOVoicingDialog::ShowNoteDisplay(
  unsigned noteControlI, const NoteDisplay &display, const wxWindow *pSource) {
  NoteControls &noteControls = m_NoteControls[noteControlI];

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

void GOVoicingDialog::RefreshNote(
  unsigned noteControlI, const wxWindow *pSource) {
  ShowNoteDisplay(
    noteControlI,
    TakeNoteDisplay(m_NoteControls[noteControlI].midiNoteNumber),
    pSource);
}

void GOVoicingDialog::ShiftNoteDisplays(double delta) {
  const SettingLimits &limits = SETTING_LIMITS[m_Setting];
  const bool isToneBalance = m_Setting == GOPipeVoicing::SETTING_TONE_BALANCE;

  for (unsigned n = m_NoteControls.size(), noteControlI = 0; noteControlI < n;
       noteControlI++) {
    const NoteControls &noteControls = m_NoteControls[noteControlI];
    const NoteDisplay &shownDisplay = noteControls.shownDisplay;

    if (
      noteControls.isShownDisplayValid && !shownDisplay.isMixed
      && !shownDisplay.isInherited) {
      // All pipes of the note have the shown value, so they all get the same
      // new value. It is calculated like in GOPipeVoicing
      float newValue = std::clamp(
        (float)shownDisplay.value + (float)delta,
        (float)limits.spinMin,
        (float)limits.spinMax);

      if (isToneBalance)
        newValue = (float)std::lround(newValue);
      ShowNoteDisplay(noteControlI, {false, false, newValue});
    } else
      // The new value depends on the pipes
      RefreshNote(noteControlI);
  }
}

void GOVoicingDialog::ZeroHandles() {
  const bool wasRefreshing = m_IsRefreshing;

  m_IsRefreshing = true;
  m_MasterOffset = 0.0;
  p_MasterSlider->SetValue(0);
  p_MasterSpin->SetValue(0);
  for (OctaveControls &octaveControls : m_OctaveControls) {
    octaveControls.leftOffset = 0.0;
    octaveControls.rightOffset = 0.0;
    octaveControls.pLeftQuick->SetValue(0);
    octaveControls.pRightQuick->SetValue(0);
  }
  m_IsRefreshing = wasRefreshing;
}

void GOVoicingDialog::UpdateRevertButton() {
  if (p_RevertButton)
    p_RevertButton->Enable(m_Voicing.IsAnyVoicedPipeModified());
}

void GOVoicingDialog::RefreshAll() {
  const bool wasRefreshing = m_IsRefreshing;

  m_IsRefreshing = true;
  for (unsigned nNoteControls = m_NoteControls.size(), noteControlI = 0;
       noteControlI < nNoteControls;
       noteControlI++)
    RefreshNote(noteControlI);
  UpdateRevertButton();
  m_IsRefreshing = wasRefreshing;
}

void GOVoicingDialog::RefreshMidiNotes(const std::vector<unsigned> &midiNotes) {
  const bool wasRefreshing = m_IsRefreshing;

  m_IsRefreshing = true;
  for (unsigned midiNote : midiNotes) {
    const auto it = m_NoteControlIndicesByMidiNote.find(midiNote);

    // The note may be voiced by another window only
    if (it != m_NoteControlIndicesByMidiNote.end())
      RefreshNote(it->second);
  }
  UpdateRevertButton();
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
  ZeroHandles();
  RefreshAll();
}

void GOVoicingDialog::OnMasterChanged(double value) {
  if (!m_IsRefreshing) {
    const double delta = value - m_MasterOffset;

    m_MasterOffset = value;
    if (delta != 0.0) {
      const int sliderValue = value_to_slider(value, SETTING_LIMITS[m_Setting]);

      m_Voicing.ApplySettingDeltaToAllPipes(m_Setting, (float)delta);

      // Now all voiced pipes have got the same delta, so the notes are
      // calculated instead of being read from the pipes
      m_IsRefreshing = true;
      if (p_MasterSlider->GetValue() != sliderValue)
        p_MasterSlider->SetValue(sliderValue);
      if (p_MasterSpin->GetValue() != value)
        p_MasterSpin->SetValue(value);
      ShiftNoteDisplays(delta);
      UpdateRevertButton();
      m_IsRefreshing = false;
      NotifyPipesChanged(m_Voicing.GetVoicedMidiNotes());
    }
  }
}

void GOVoicingDialog::OnNoteChanged(
  unsigned noteControlI, double value, const wxWindow *pSource) {
  if (!m_IsRefreshing) {
    m_Voicing.ApplySettingValueToMidiNote(
      m_NoteControls[noteControlI].midiNoteNumber, m_Setting, (float)value);
    m_IsRefreshing = true;
    RefreshNote(noteControlI, pSource);
    // Setting a value back to the old one changes nothing
    UpdateRevertButton();
    m_IsRefreshing = false;
    NotifyPipesChanged({m_NoteControls[noteControlI].midiNoteNumber});
  }
}

void GOVoicingDialog::OnQuickChanged(unsigned octaveI, bool isRight) {
  if (!m_IsRefreshing) {
    // The handles are numbered as 2 * octaveI for the left one and
    // 2 * octaveI + 1 for the right one
    const SettingLimits &limits = SETTING_LIMITS[m_Setting];
    const unsigned nOctaves = m_OctaveControls.size();
    const unsigned nHandles = nOctaves * 2;
    const unsigned draggedHandleI = octaveI * 2 + (isRight ? 1 : 0);
    const auto fIsLinked = [this](unsigned handleI) {
      const OctaveControls &octaveControls = m_OctaveControls[handleI / 2];

      return (handleI % 2 ? octaveControls.pRightLink
                          : octaveControls.pLeftLink)
        ->GetValue();
    };
    const auto fGetOffset = [this](unsigned handleI) -> double & {
      OctaveControls &octaveControls = m_OctaveControls[handleI / 2];

      return handleI % 2 ? octaveControls.rightOffset
                         : octaveControls.leftOffset;
    };
    const auto fGetSlider = [this](unsigned handleI) {
      const OctaveControls &octaveControls = m_OctaveControls[handleI / 2];

      return handleI % 2 ? octaveControls.pRightQuick
                         : octaveControls.pLeftQuick;
    };
    // Are the last note of the octave and the first note of the next one
    // neighbours?
    const auto fAreOctavesAdjacent = [this](unsigned lowerOctaveI) {
      const OctaveControls &lower = m_OctaveControls[lowerOctaveI];
      const OctaveControls &upper = m_OctaveControls[lowerOctaveI + 1];

      return m_NoteControls[lower.firstNoteControlI + lower.nNoteControls - 1]
               .midiNoteNumber
        + 1
        == m_NoteControls[upper.firstNoteControlI].midiNoteNumber;
    };

    // Collect the handles that move together with the dragged one: the
    // connected run of the ticked handles. An unticked handle moves alone
    std::vector<bool> areMoved(nHandles, false);
    std::vector<unsigned> toVisitHandleIs;

    areMoved[draggedHandleI] = true;
    if (fIsLinked(draggedHandleI))
      toVisitHandleIs.push_back(draggedHandleI);
    while (!toVisitHandleIs.empty()) {
      const unsigned handleI = toVisitHandleIs.back();
      // the other handle of the same octave and the handle across the border
      unsigned nearHandleIs[2] = {handleI ^ 1, nHandles};

      toVisitHandleIs.pop_back();
      if (handleI % 2) {
        if (handleI / 2 + 1 < nOctaves && fAreOctavesAdjacent(handleI / 2))
          nearHandleIs[1] = handleI + 1;
      } else if (handleI / 2 > 0 && fAreOctavesAdjacent(handleI / 2 - 1))
        nearHandleIs[1] = handleI - 1;
      for (unsigned nearHandleI : nearHandleIs)
        if (
          nearHandleI < nHandles && !areMoved[nearHandleI]
          && fIsLinked(nearHandleI)) {
          areMoved[nearHandleI] = true;
          toVisitHandleIs.push_back(nearHandleI);
        }
    }

    // The change of the dragged handle is added to the other moved ones
    const double draggedDelta
      = slider_to_value(fGetSlider(draggedHandleI)->GetValue(), limits)
      - fGetOffset(draggedHandleI);
    std::vector<unsigned> midiNotes;

    m_IsRefreshing = true;
    for (unsigned octaveJ = 0; octaveJ < nOctaves; octaveJ++) {
      double deltas[2] = {0.0, 0.0};

      for (unsigned sideI = 0; sideI < 2; sideI++) {
        const unsigned handleI = octaveJ * 2 + sideI;

        if (areMoved[handleI]) {
          wxSlider *const pSlider = fGetSlider(handleI);
          double &rOffset = fGetOffset(handleI);
          const int sliderValue
            = value_to_slider(rOffset + draggedDelta, limits);

          if (pSlider->GetValue() != sliderValue)
            pSlider->SetValue(sliderValue);
          deltas[sideI] = slider_to_value(sliderValue, limits) - rOffset;
          rOffset += deltas[sideI];
        }
      }
      if (deltas[0] != 0.0 || deltas[1] != 0.0) {
        const OctaveControls &octaveControls = m_OctaveControls[octaveJ];
        const unsigned lastNoteControlI
          = octaveControls.firstNoteControlI + octaveControls.nNoteControls - 1;

        m_Voicing.ApplySettingDeltaRampToMidiNotes(
          m_NoteControls[octaveControls.firstNoteControlI].midiNoteNumber,
          m_NoteControls[lastNoteControlI].midiNoteNumber,
          m_Setting,
          (float)deltas[0],
          (float)deltas[1]);
        for (unsigned noteControlI = octaveControls.firstNoteControlI;
             noteControlI <= lastNoteControlI;
             noteControlI++) {
          RefreshNote(noteControlI);
          midiNotes.push_back(m_NoteControls[noteControlI].midiNoteNumber);
        }
      }
    }
    UpdateRevertButton();
    m_IsRefreshing = false;
    if (!midiNotes.empty())
      NotifyPipesChanged(midiNotes);
  }
}

void GOVoicingDialog::OnRevert() {
  m_Voicing.RevertVoicedPipeSettings();
  RefreshAll();
  ZeroHandles();
  NotifyPipesChanged(m_Voicing.GetVoicedMidiNotes());
}

void GOVoicingDialog::OnHide() {
  // The window is destroyed after this, so it must be forgotten now
  if (f_OnHidden)
    f_OnHidden(*this);
  GOSimpleDialog::OnHide();
}
