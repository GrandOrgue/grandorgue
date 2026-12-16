/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSetter.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <string>

#include <wx/app.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/window.h>
#include <yaml-cpp/yaml.h>

#include "config/GOConfig.h"
#include "config/GOConfigReader.h"
#include "config/GOConfigWriter.h"
#include "control/GOCallbackButtonControl.h"
#include "control/GODivisionalButtonControl.h"
#include "control/GOGeneralButtonControl.h"
#include "midi/objects/GOMidiObjectContext.h"
#include "model/GODivisionalCoupler.h"
#include "model/GOManual.h"
#include "yaml/go-wx-yaml.h"

#include "GOEvent.h"
#include "GOOrganController.h"
#include "go_ids.h"

#define FRAME_GENERALS 1000
#define GENERAL_BANKS 20
#define GENERALS 50
#define CRESCENDO_STEPS 32

static const char *const SIMPLE_GENERALS = "generals";
static const char *const BANKED_GENERALS = "banked-generals";
static const char *const CRESCENDOS = "crescendos";
static const char *const OVERRIDE_MODE = "override-mode";
static const char *const STEPS = "steps";
static const char *const SEQUENCER = "sequencer";

static const GOMidiObjectContext MIDI_CONTEXT_BANKED_GENERALS(
  BANKED_GENERALS, _("banked-generals"));
static const GOMidiObjectContext MIDI_CONTEXT_CRESCENDOS(
  CRESCENDOS, _("crescendos"));
static const GOMidiObjectContext MIDI_CONTEXT_PITCH(wxT("Pitch"), _("Pitch"));
static const GOMidiObjectContext MIDI_CONTEXT_SEQUENCER(
  wxT("Sequencer"), _("Sequencer"));
static const GOMidiObjectContext MIDI_CONTEXT_SETTER(
  wxT("Setter"), _("Setter"));
static const GOMidiObjectContext MIDI_CONTEXT_TEMPERAMENT(
  wxT("Temperament"), _("Temperament"));
static const GOMidiObjectContext MIDI_CONTEXT_TRANSPOSE(
  wxT("Transpose"), _("Transpose"));
static const GOMidiObjectContext MIDI_CONTEXT_VOLUME(
  wxT("Volume"), _("Volume"));

const wxString GOSetter::KEY_REFRESH_FILES = wxT("RefreshFiles");
const wxString GOSetter::KEY_PREV_FILE = wxT("PrevFile");
const wxString GOSetter::KEY_CURR_FILE_NAME = wxT("CurrFileName");
const wxString GOSetter::KEY_NEXT_FILE = wxT("NextFile");
const wxString GOSetter::KEY_LOAD_FILE = wxT("LoadFile");
const wxString GOSetter::KEY_SAVE_FILE = wxT("SaveFile");
const wxString GOSetter::KEY_SAVE_SETTINGS = wxT("Save");

const wxString GOSetter::KEY_ON_STATE = wxT("OnState");

const wxString GOSetter::KEY_VOLUME_DOWN = wxT("VolumeDown");
const wxString GOSetter::KEY_VOLUME_UP = wxT("VolumeUp");
const wxString GOSetter::KEY_VOLUME_LABEL = wxT("VolumeLabel");

const wxString GOSetter::GROUP_REFRESH_FILES = wxT("SetterRefreshFiles");
const wxString GOSetter::GROUP_PREV_FILE = wxT("SetterPrevFile");
const wxString GOSetter::GROUP_CURR_FILE_NAME = wxT("SetterCurrFileName");
const wxString GOSetter::GROUP_NEXT_FILE = wxT("SetterNextFile");
const wxString GOSetter::GROUP_LOAD_FILE = wxT("SetterLoadFile");
const wxString GOSetter::GROUP_SAVE_FILE = wxT("SetterSaveFile");
const wxString GOSetter::GROUP_SAVE_SETTINGS = wxT("SetterSave");

static const GOElementCreator::ButtonDefinitionEntry BUTTON_DEFS[] = {
  {wxT("Prev"),
   GOSetter::ID_SETTER_PREV,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("Next"),
   GOSetter::ID_SETTER_NEXT,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("Set"),
   GOSetter::ID_SETTER_SET,
   true,
   false,
   false,
   &MIDI_CONTEXT_SETTER},
  {wxT("M1"),
   GOSetter::ID_SETTER_M1,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("M10"),
   GOSetter::ID_SETTER_M10,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("M100"),
   GOSetter::ID_SETTER_M100,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("P1"),
   GOSetter::ID_SETTER_P1,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("P10"),
   GOSetter::ID_SETTER_P10,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("P100"),
   GOSetter::ID_SETTER_P100,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("Current"),
   GOSetter::ID_SETTER_CURRENT,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("Home"),
   GOSetter::ID_SETTER_HOME,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("GC"), GOSetter::ID_SETTER_GC, true, true, false, &MIDI_CONTEXT_SETTER},
  {wxT("L0"),
   GOSetter::ID_SETTER_L0,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L1"),
   GOSetter::ID_SETTER_L1,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L2"),
   GOSetter::ID_SETTER_L2,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L3"),
   GOSetter::ID_SETTER_L3,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L4"),
   GOSetter::ID_SETTER_L4,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L5"),
   GOSetter::ID_SETTER_L5,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L6"),
   GOSetter::ID_SETTER_L6,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L7"),
   GOSetter::ID_SETTER_L7,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L8"),
   GOSetter::ID_SETTER_L8,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("L9"),
   GOSetter::ID_SETTER_L9,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("SetterN"),
   GOSetter::ID_SETTER_N,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("Regular"),
   GOSetter::ID_SETTER_REGULAR,
   true,
   true,
   false,
   &MIDI_CONTEXT_SETTER},
  {wxT("Scope"),
   GOSetter::ID_SETTER_SCOPE,
   true,
   true,
   false,
   &MIDI_CONTEXT_SETTER},
  {wxT("Scoped"),
   GOSetter::ID_SETTER_SCOPED,
   true,
   true,
   false,
   &MIDI_CONTEXT_SETTER},
  {wxT("Full"),
   GOSetter::ID_SETTER_FULL,
   true,
   false,
   false,
   &MIDI_CONTEXT_SETTER},
  {wxT("Insert"),
   GOSetter::ID_SETTER_INSERT,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {wxT("Delete"),
   GOSetter::ID_SETTER_DELETE,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {GOSetter::KEY_REFRESH_FILES,
   GOSetter::ID_SETTER_REFRESH_FILES,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {GOSetter::KEY_PREV_FILE,
   GOSetter::ID_SETTER_PREV_FILE,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {GOSetter::KEY_NEXT_FILE,
   GOSetter::ID_SETTER_NEXT_FILE,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {GOSetter::KEY_LOAD_FILE,
   GOSetter::ID_SETTER_LOAD_FILE,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {GOSetter::KEY_SAVE_FILE,
   GOSetter::ID_SETTER_SAVE_FILE,
   true,
   true,
   false,
   &MIDI_CONTEXT_SEQUENCER},
  {GOSetter::KEY_SAVE_SETTINGS,
   GOSetter::ID_SETTER_SAVE_SETTINGS,
   true,
   true,
   false,
   &MIDI_CONTEXT_SETTER},

  {wxT("General01"),
   GOSetter::ID_SETTER_GENERAL00,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General02"),
   GOSetter::ID_SETTER_GENERAL01,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General03"),
   GOSetter::ID_SETTER_GENERAL02,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General04"),
   GOSetter::ID_SETTER_GENERAL03,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General05"),
   GOSetter::ID_SETTER_GENERAL04,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General06"),
   GOSetter::ID_SETTER_GENERAL05,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General07"),
   GOSetter::ID_SETTER_GENERAL06,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General08"),
   GOSetter::ID_SETTER_GENERAL07,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General09"),
   GOSetter::ID_SETTER_GENERAL08,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General10"),
   GOSetter::ID_SETTER_GENERAL09,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General11"),
   GOSetter::ID_SETTER_GENERAL10,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General12"),
   GOSetter::ID_SETTER_GENERAL11,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General13"),
   GOSetter::ID_SETTER_GENERAL12,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General14"),
   GOSetter::ID_SETTER_GENERAL13,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General15"),
   GOSetter::ID_SETTER_GENERAL14,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General16"),
   GOSetter::ID_SETTER_GENERAL15,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General17"),
   GOSetter::ID_SETTER_GENERAL16,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General18"),
   GOSetter::ID_SETTER_GENERAL17,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General19"),
   GOSetter::ID_SETTER_GENERAL18,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General20"),
   GOSetter::ID_SETTER_GENERAL19,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General21"),
   GOSetter::ID_SETTER_GENERAL20,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General22"),
   GOSetter::ID_SETTER_GENERAL21,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General23"),
   GOSetter::ID_SETTER_GENERAL22,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General24"),
   GOSetter::ID_SETTER_GENERAL23,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General25"),
   GOSetter::ID_SETTER_GENERAL24,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General26"),
   GOSetter::ID_SETTER_GENERAL25,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General27"),
   GOSetter::ID_SETTER_GENERAL26,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General28"),
   GOSetter::ID_SETTER_GENERAL27,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General29"),
   GOSetter::ID_SETTER_GENERAL28,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General30"),
   GOSetter::ID_SETTER_GENERAL29,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General31"),
   GOSetter::ID_SETTER_GENERAL30,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General32"),
   GOSetter::ID_SETTER_GENERAL31,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General33"),
   GOSetter::ID_SETTER_GENERAL32,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General34"),
   GOSetter::ID_SETTER_GENERAL33,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General35"),
   GOSetter::ID_SETTER_GENERAL34,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General36"),
   GOSetter::ID_SETTER_GENERAL35,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General37"),
   GOSetter::ID_SETTER_GENERAL36,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General38"),
   GOSetter::ID_SETTER_GENERAL37,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General39"),
   GOSetter::ID_SETTER_GENERAL38,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General40"),
   GOSetter::ID_SETTER_GENERAL39,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General41"),
   GOSetter::ID_SETTER_GENERAL40,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General42"),
   GOSetter::ID_SETTER_GENERAL41,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General43"),
   GOSetter::ID_SETTER_GENERAL42,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General44"),
   GOSetter::ID_SETTER_GENERAL43,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General45"),
   GOSetter::ID_SETTER_GENERAL44,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General46"),
   GOSetter::ID_SETTER_GENERAL45,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General47"),
   GOSetter::ID_SETTER_GENERAL46,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General48"),
   GOSetter::ID_SETTER_GENERAL47,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General49"),
   GOSetter::ID_SETTER_GENERAL48,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("General50"),
   GOSetter::ID_SETTER_GENERAL49,
   true,
   true,
   true,
   &MIDI_CONTEXT_BANKED_GENERALS},

  {wxT("GeneralPrev"),
   GOSetter::ID_SETTER_GENERAL_PREV,
   true,
   true,
   false,
   &MIDI_CONTEXT_BANKED_GENERALS},
  {wxT("GeneralNext"),
   GOSetter::ID_SETTER_GENERAL_NEXT,
   true,
   true,
   false,
   &MIDI_CONTEXT_BANKED_GENERALS},

  {wxT("CrescendoPrev"),
   GOSetter::ID_SETTER_CRESCENDO_PREV,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoCurrent"),
   GOSetter::ID_SETTER_CRESCENDO_CURRENT,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoNext"),
   GOSetter::ID_SETTER_CRESCENDO_NEXT,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoA"),
   GOSetter::ID_SETTER_CRESCENDO_A,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoB"),
   GOSetter::ID_SETTER_CRESCENDO_B,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoC"),
   GOSetter::ID_SETTER_CRESCENDO_C,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoD"),
   GOSetter::ID_SETTER_CRESCENDO_D,
   true,
   true,
   false,
   &MIDI_CONTEXT_CRESCENDOS},
  {wxT("CrescendoOverride"),
   GOSetter::ID_SETTER_CRESCENDO_OVERRIDE,
   true,
   false,
   false,
   &MIDI_CONTEXT_CRESCENDOS},

  {wxT("TemperamentPrev"),
   GOSetter::ID_SETTER_TEMPERAMENT_PREV,
   true,
   true,
   false,
   &MIDI_CONTEXT_TEMPERAMENT},
  {wxT("TemperamentNext"),
   GOSetter::ID_SETTER_TEMPERAMENT_NEXT,
   true,
   true,
   false,
   &MIDI_CONTEXT_TEMPERAMENT},
  {wxT("PitchM1"),
   GOSetter::ID_SETTER_PITCH_M1,
   true,
   true,
   false,
   &MIDI_CONTEXT_PITCH},
  {wxT("PitchM10"),
   GOSetter::ID_SETTER_PITCH_M10,
   true,
   true,
   false,
   &MIDI_CONTEXT_PITCH},
  {wxT("PitchM100"),
   GOSetter::ID_SETTER_PITCH_M100,
   true,
   true,
   false,
   &MIDI_CONTEXT_PITCH},
  {wxT("PitchP1"),
   GOSetter::ID_SETTER_PITCH_P1,
   true,
   true,
   false,
   &MIDI_CONTEXT_PITCH},
  {wxT("PitchP10"),
   GOSetter::ID_SETTER_PITCH_P10,
   true,
   true,
   false,
   &MIDI_CONTEXT_PITCH},
  {wxT("PitchP100"),
   GOSetter::ID_SETTER_PITCH_P100,
   true,
   true,
   false,
   &MIDI_CONTEXT_PITCH},
  {wxT("TransposeDown"),
   GOSetter::ID_SETTER_TRANSPOSE_DOWN,
   true,
   true,
   false,
   &MIDI_CONTEXT_TRANSPOSE},
  {wxT("TransposeUp"),
   GOSetter::ID_SETTER_TRANSPOSE_UP,
   true,
   true,
   false,
   &MIDI_CONTEXT_TRANSPOSE},
  {GOSetter::KEY_VOLUME_DOWN,
   GOSetter::ID_SETTER_VOLUME_DOWN,
   true,
   true,
   false,
   &MIDI_CONTEXT_VOLUME},
  {GOSetter::KEY_VOLUME_UP,
   GOSetter::ID_SETTER_VOLUME_UP,
   true,
   true,
   false,
   &MIDI_CONTEXT_VOLUME},

  {GOSetter::KEY_ON_STATE,
   GOSetter::ID_SETTER_ON,
   false,
   true,
   false,
   &MIDI_CONTEXT_SETTER},

  {wxT("PanicButton"),
   GOSetter::ID_SETTER_AUDIO_PANIC,
   true,
   true,
   true,
   &MIDI_CONTEXT_SETTER},
  {wxT("ExitGO"),
   GOSetter::ID_SETTER_FILE_EXIT,
   true,
   true,
   true,
   &MIDI_CONTEXT_SETTER},

  {wxT(""), -1, false, false, false}};

const GOSetter::ButtonDefinitionEntry *const GOSetter::P_BUTTON_DEFS
  = BUTTON_DEFS;

GOSetter::GOSetter(GOOrganController *organController)
  : m_OrganController(organController),
    m_framegeneral(0),
    m_general(0),
    m_crescendo(0),
    m_CurrFileDisplay(*organController, &MIDI_CONTEXT_SEQUENCER),
    m_PosDisplay(*organController, &MIDI_CONTEXT_SEQUENCER),
    m_BankDisplay(*organController, &MIDI_CONTEXT_BANKED_GENERALS),
    m_CrescendoDisplay(*organController, &MIDI_CONTEXT_CRESCENDOS),
    m_TransposeDisplay(*organController, &MIDI_CONTEXT_TRANSPOSE),
    m_VolumeDisplay(*organController, &MIDI_CONTEXT_VOLUME),
    m_NameDisplay(*organController, &MIDI_CONTEXT_SETTER),
    m_CrescendoCtrl(*organController) {
  CreateButtons(*m_OrganController, BUTTON_DEFS);

  m_CrescendoCtrl.SetContext(&MIDI_CONTEXT_CRESCENDOS);

  ResetState();

  m_OrganController->RegisterLifecycleListener(this);
  m_OrganController->RegisterCombinationButtonSet(this);
  m_OrganController->RegisterControlChangedHandler(this);
  m_OrganController->RegisterSaveableObject(this);
}

GOSetter::~GOSetter() {
  // in the reverse order of the constructor
  m_OrganController->UnregisterSaveableObject(this);
  m_OrganController->UnRegisterControlChangedHandler(this);
  m_OrganController->UnRegisterCombinationButtonSet(this);
  m_OrganController->UnRegisterLifecycleListener(this);
}

static const wxString WX_OVERRIDE_MODE = wxT("OverrideMode");
static const wxString WX_EMPTY_STRING = wxEmptyString;

static wxString crescendo_cmb_state_name(
  bool isOverride, uint8_t crescendoIdx) {
  return isOverride ? WX_EMPTY_STRING
                    : wxString::Format("crescendo-%c", 'A' + crescendoIdx);
}

wxString GOSetter::GetCrescendoCmbStateName(uint8_t crescendoIdx) const {
  return crescendo_cmb_state_name(
    m_CrescendoOverrideMode[crescendoIdx], crescendoIdx);
}

void GOSetter::ResetState() {
  // working with combination files
  m_CmbFilesDir.Clear();
  m_CmbFileList.Clear();
  m_IsCmbFileListPopulated = false;
  m_CmbFileLastLoaded.Clear();
  m_CmbFileDisplayed.Clear();
  m_CmbFilePos = -1;

  m_state = GOSetterState();
  m_pos = 0;
  m_bank = 0;
  m_crescendopos = 0;
  m_crescendobank = 0;
  m_NumericModeDigitsEntered = -1;
  m_NumericModeAccomulated = 0;
  std::fill(
    std::begin(m_CrescendoOverrideMode),
    std::end(m_CrescendoOverrideMode),
    false);
  SetSetterType(GOSetterState::SETTER_REGULAR);
  SetCrescendoType(0);
}

void GOSetter::ClearLoaded() {
  m_crescendo.clear();
  m_general.clear();
  m_framegeneral.clear();
  ResetState();
  // the buttons that follow m_state and the numeric mode
  m_buttons[ID_SETTER_SET]->Display(false);
  m_buttons[ID_SETTER_FULL]->Display(false);
  m_buttons[ID_SETTER_N]->Display(false);
  // the selected piston of the Home, L0-L9 and banked general buttons
  UpdateAllButtonsLight(nullptr, -1);
}

void GOSetter::Load(GOConfigReader &cfg) {
  wxString buffer;

  m_framegeneral.resize(0);
  for (unsigned i = 0; i < FRAME_GENERALS; i++) {
    m_framegeneral.push_back(
      new GOGeneralCombination(*m_OrganController, true));
    buffer.Printf(wxT("FrameGeneral%03d"), i + 1);
    m_framegeneral[i]->Load(cfg, buffer);
  }

  m_general.resize(0);
  for (unsigned i = 0; i < GENERALS * GENERAL_BANKS; i++) {
    m_general.push_back(new GOGeneralCombination(*m_OrganController, true));
    buffer.Printf(wxT("SetterGeneral%03d"), i + 1);
    m_general[i]->Load(cfg, buffer);
  }

  m_crescendo.resize(0);
  for (unsigned i = 0; i < N_CRESCENDOS; i++) {
    buffer.Printf(wxT("SetterCrescendo%d"), i);

    bool defaultAddMode
      = cfg.ReadBoolean(ODFSetting, buffer, WX_OVERRIDE_MODE, false, true);

    m_CrescendoOverrideMode[i] = cfg.ReadBoolean(
      CMBSetting, buffer, WX_OVERRIDE_MODE, false, defaultAddMode);
  }
  for (uint8_t crescendoIdx = 0; crescendoIdx < N_CRESCENDOS; crescendoIdx++) {
    wxString cmbStateName = GetCrescendoCmbStateName(crescendoIdx);

    for (unsigned i = 0; i < CRESCENDO_STEPS; i++) {
      GOGeneralCombination *pCmb
        = new GOGeneralCombination(*m_OrganController, true);

      m_crescendo.push_back(pCmb);
      pCmb->Load(
        cfg,
        wxString::Format(
          wxT("SetterCrescendo%d_%03d"), crescendoIdx + 1, i + 1));
      pCmb->SetCombinationStateName(cmbStateName);
    }
  }

  m_buttons[ID_SETTER_PREV]->Init(cfg, wxT("SetterPrev"), _("Previous"));
  m_buttons[ID_SETTER_NEXT]->Init(cfg, wxT("SetterNext"), _("Next"));
  m_buttons[ID_SETTER_SET]->Init(cfg, wxT("SetterSet"), _("Set"));
  m_buttons[ID_SETTER_M1]->Init(cfg, wxT("SetterM1"), _("-1"));
  m_buttons[ID_SETTER_M10]->Init(cfg, wxT("SetterM10"), _("-10"));
  m_buttons[ID_SETTER_M100]->Init(cfg, wxT("SetterM100"), _("-100"));
  m_buttons[ID_SETTER_P1]->Init(cfg, wxT("SetterP1"), _("+1"));
  m_buttons[ID_SETTER_P10]->Init(cfg, wxT("SetterP10"), _("+10"));
  m_buttons[ID_SETTER_P100]->Init(cfg, wxT("SetterP100"), _("+100"));
  m_buttons[ID_SETTER_CURRENT]->Init(cfg, wxT("SetterCurrent"), _("Current"));
  m_buttons[ID_SETTER_HOME]->Init(cfg, wxT("SetterHome"), _("000"));
  m_buttons[ID_SETTER_GC]->Init(cfg, wxT("SetterGC"), _("G.C."));

  m_buttons[ID_SETTER_REGULAR]->Init(cfg, wxT("SetterRegular"), _("Regular"));
  m_buttons[ID_SETTER_SCOPE]->Init(cfg, wxT("SetterScope"), _("Scope"));
  m_buttons[ID_SETTER_SCOPED]->Init(cfg, wxT("SetterScoped"), _("Scoped"));
  m_buttons[ID_SETTER_FULL]->Init(cfg, wxT("SetterFull"), _("Full"));

  m_buttons[ID_SETTER_INSERT]->Init(cfg, wxT("SetterInsert"), _("Insert"));
  m_buttons[ID_SETTER_DELETE]->Init(cfg, wxT("SetterDelete"), _("Delete"));

  m_buttons[ID_SETTER_REFRESH_FILES]->Init(
    cfg, GROUP_REFRESH_FILES, _("Refresh files"));
  m_buttons[ID_SETTER_PREV_FILE]->Init(cfg, GROUP_PREV_FILE, _("Prev file"));
  m_buttons[ID_SETTER_NEXT_FILE]->Init(cfg, GROUP_NEXT_FILE, _("Next file"));
  m_buttons[ID_SETTER_LOAD_FILE]->Init(cfg, GROUP_LOAD_FILE, _("Load file"));
  m_buttons[ID_SETTER_SAVE_FILE]->Init(cfg, GROUP_SAVE_FILE, _("Save file"));
  m_buttons[ID_SETTER_SAVE_SETTINGS]->Init(
    cfg, GROUP_SAVE_SETTINGS, _("Save settings"));

  m_buttons[ID_SETTER_CRESCENDO_PREV]->Init(
    cfg, wxT("SetterCrescendoPrev"), _("<"));
  m_buttons[ID_SETTER_CRESCENDO_NEXT]->Init(
    cfg, wxT("SetterCrescendoNext"), _(">"));
  m_buttons[ID_SETTER_CRESCENDO_CURRENT]->Init(
    cfg, wxT("SetterCrescendoCurrent"), _("Current"));
  m_buttons[ID_SETTER_CRESCENDO_A]->Init(cfg, wxT("SetterCrescendoA"), _("A"));
  m_buttons[ID_SETTER_CRESCENDO_B]->Init(cfg, wxT("SetterCrescendoB"), _("B"));
  m_buttons[ID_SETTER_CRESCENDO_C]->Init(cfg, wxT("SetterCrescendoC"), _("C"));
  m_buttons[ID_SETTER_CRESCENDO_D]->Init(cfg, wxT("SetterCrescendoD"), _("D"));
  m_buttons[ID_SETTER_CRESCENDO_OVERRIDE]->Init(
    cfg, wxT("SetterCrescendoOverride"), _("Override"));
  m_buttons[ID_SETTER_CRESCENDO_OVERRIDE]->Display(
    m_CrescendoOverrideMode[m_crescendobank]);

  m_buttons[ID_SETTER_PITCH_M1]->Init(cfg, wxT("SetterPitchM1"), _("-1"));
  m_buttons[ID_SETTER_PITCH_M10]->Init(cfg, wxT("SetterPitchM10"), _("-10"));
  m_buttons[ID_SETTER_PITCH_M100]->Init(cfg, wxT("SetterPitchM100"), _("-100"));
  m_buttons[ID_SETTER_PITCH_P1]->Init(cfg, wxT("SetterPitchP1"), _("+1"));
  m_buttons[ID_SETTER_PITCH_P10]->Init(cfg, wxT("SetterPitchP10"), _("+10"));
  m_buttons[ID_SETTER_PITCH_P100]->Init(cfg, wxT("SetterPitchP100"), _("+100"));
  m_buttons[ID_SETTER_TEMPERAMENT_PREV]->Init(
    cfg, wxT("SetterTemperamentPrev"), _("<"));
  m_buttons[ID_SETTER_TEMPERAMENT_NEXT]->Init(
    cfg, wxT("SetterTemperamentNext"), _(">"));
  m_buttons[ID_SETTER_TRANSPOSE_DOWN]->Init(
    cfg, wxT("SetterTransposeDown"), _("-"));
  m_buttons[ID_SETTER_TRANSPOSE_UP]->Init(
    cfg, wxT("SetterTransposeUp"), _("+"));
  m_buttons[ID_SETTER_VOLUME_DOWN]->Init(cfg, wxT("SetterVolumeDown"), _("-"));
  m_buttons[ID_SETTER_VOLUME_UP]->Init(cfg, wxT("SetterVolumeUp"), _("+"));

  m_buttons[ID_SETTER_ON]->Init(cfg, wxT("SetterOn"), _("ON"));
  m_buttons[ID_SETTER_ON]->Display(true);

  m_buttons[ID_SETTER_AUDIO_PANIC]->Init(cfg, wxT("AudioPanic"), _("Panic"));
  m_buttons[ID_SETTER_FILE_EXIT]->Init(
    cfg, wxT("ExitGO"), _("Exit GrandOrgue"));

  m_CrescendoCtrl.Init(cfg, wxT("SetterSwell"), _("Crescendo"), 0);

  m_PosDisplay.Init(cfg, wxT("SetterCurrentPosition"), _("sequencer position"));
  m_BankDisplay.Init(cfg, wxT("SetterGeneralBank"), _("general bank"));
  m_CrescendoDisplay.Init(
    cfg, wxT("SetterCrescendoPosition"), _("crescendo position"));
  m_TransposeDisplay.Init(cfg, wxT("SetterTranspose"), _("transpose"));
  m_VolumeDisplay.Init(cfg, wxT("SetterVolume"), _("volume"));
  m_NameDisplay.Init(cfg, wxT("SetterName"), _("organ name"));
  m_CurrFileDisplay.Init(cfg, KEY_CURR_FILE_NAME, _("current file name"));

  for (unsigned i = 0; i < 10; i++) {
    wxString group;
    wxString buffer;
    buffer.Printf(_("__%d"), i);
    group.Printf(wxT("SetterL%d"), i);
    m_buttons[ID_SETTER_L0 + i]->Init(cfg, group, buffer);
  }

  m_buttons[ID_SETTER_N]->Init(cfg, wxT("SetterN"), _("N"));

  for (unsigned i = 0; i < GENERALS; i++) {
    wxString group;
    wxString buffer;
    buffer.Printf(_("%d"), i + 1);
    group.Printf(wxT("SetterGeneral%d"), i);
    m_buttons[ID_SETTER_GENERAL00 + i]->Init(cfg, group, buffer);
  }
  m_buttons[ID_SETTER_GENERAL_PREV]->Init(
    cfg, wxT("SetterGeneralPrev"), _("Prev"));
  m_buttons[ID_SETTER_GENERAL_NEXT]->Init(
    cfg, wxT("SetterGeneralNext"), _("Next"));
}

void GOSetter::DisplayCmbFile(const wxString &fileName) {
  const bool isValid = !fileName.IsEmpty();
  const bool isTheSameAsLoaded = fileName == m_CmbFileLastLoaded;

  m_CmbFileDisplayed = fileName;
  m_CurrFileDisplay.SetContent(
    isValid ? wxFileName(fileName).GetName() : wxString());
  m_buttons[ID_SETTER_LOAD_FILE]->Display(isValid && !isTheSameAsLoaded);
  m_buttons[ID_SETTER_SAVE_FILE]->Display(
    isValid && isTheSameAsLoaded && m_state.m_IsModified);
}

int GOSetter::FindCmbFilePosFor(const wxString &yamlFile) {
  return yamlFile.IsEmpty() ? -1 : m_CmbFileList.Index(yamlFile);
}

void GOSetter::MoveToCmbFile(int offset) {
  if (!m_IsCmbFileListPopulated) {
    // read the list of combination files
    wxDir cmbDir(m_CmbFilesDir);

    m_CmbFileList.Clear();
    wxDir::GetAllFiles(m_CmbFilesDir, &m_CmbFileList, wxT("*.yaml"));
    m_CmbFileList.Sort();
    m_CmbFilePos = FindCmbFilePosFor(m_CmbFileDisplayed);
    m_IsCmbFileListPopulated = true;
  }

  unsigned l = m_CmbFileList.GetCount();

  if (l) {
    assert(abs(offset) <= l);

    // move along the list
    if (m_CmbFilePos < 0 && offset < 0)
      m_CmbFilePos = 0;                             // move from the end
    m_CmbFilePos = (m_CmbFilePos + offset + l) % l; // wrap around the margins
    DisplayCmbFile(m_CmbFileList[m_CmbFilePos]);
  }
}

void GOSetter::NotifyCmbChanged() {
  // Temporary we mark the organ modified when a combination is changed for
  // the user would save the preset.
  // But we intend to split combinations and organ settings, so in the future
  // we will only mark the combinations as modified, not the organ settings
  m_OrganController->SetOrganModified();
}

void GOSetter::NotifyCmbPushed(bool isChanged, bool isForceSet) {
  if (
    isChanged && (m_state.isSetActive || isForceSet) && !m_state.m_IsModified) {
    m_state.m_IsModified = true;
    // light the save button if the last loaded combination file  is displayed
    if (
      !m_CmbFileDisplayed.IsEmpty()
      && m_CmbFileDisplayed == m_CmbFileLastLoaded)
      m_buttons[ID_SETTER_SAVE_FILE]->Display(true);
    NotifyCmbChanged();
  }
}

void GOSetter::Save(GOConfigWriter &cfg) {
  for (unsigned i = 0; i < N_CRESCENDOS; i++) {
    cfg.WriteBoolean(
      wxString::Format(wxT("SetterCrescendo%d"), i),
      WX_OVERRIDE_MODE,
      m_CrescendoOverrideMode[i]);
  }
  // another objects are saveble themself so they are saved separatelly
}

const wxString WX_C = wxT("%c");
const wxString WX_C02U = wxT("%c%02u");
const wxString WX_U = wxT("%u");
const wxString WX_03U = wxT("%03u");

static wxString general_yaml_key(unsigned i) {
  return wxString::Format(WX_U, i);
}

static wxString banked_general_yaml_key(unsigned i) {
  return wxString::Format(WX_C02U, i / GENERALS + 'A', i % GENERALS + 1);
}

static wxString crescendo_yaml_key(unsigned i) {
  return wxString::Format(WX_C, i + 'A');
}

static wxString crescendo_step_yaml_key(unsigned i) {
  return wxString::Format(WX_U, i + 1);
}

static wxString sequencer_cmb_yaml_key(unsigned i) {
  return wxString::Format(WX_03U, i);
}

void GOSetter::ToYaml(YAML::Node &yamlNode) const {
  // save generals
  YAML::Node generalsNode;

  for (unsigned l = m_OrganController->GetGeneralCount(), i = 0; i < l; i++)
    m_OrganController->GetGeneral(i)->GetCombination().PutToYamlMap(
      generalsNode, general_yaml_key(i));
  put_to_map_if_not_null(yamlNode, SIMPLE_GENERALS, generalsNode);

  // save banked generals
  YAML::Node bankedGeneralsNode;

  for (unsigned l = m_general.size(), i = 0; i < l; i++)
    GOCombination::putToYamlMap(
      bankedGeneralsNode, banked_general_yaml_key(i), m_general[i]);
  put_to_map_if_not_null(yamlNode, BANKED_GENERALS, bankedGeneralsNode);

  // save crescendos
  YAML::Node crescendosNode;

  for (unsigned i = 0; i < N_CRESCENDOS; i++) {
    YAML::Node crescendoSteps;
    unsigned baseIndex = CRESCENDO_STEPS * i;

    for (unsigned j = 0; j < CRESCENDO_STEPS; j++)
      GOCombination::putToYamlMap(
        crescendoSteps, crescendo_step_yaml_key(j), m_crescendo[baseIndex + j]);
    if (!crescendoSteps.IsNull()) {
      YAML::Node crescendoNode = crescendosNode[crescendo_yaml_key(i)];

      crescendoNode[OVERRIDE_MODE] = m_CrescendoOverrideMode[i];
      crescendoNode[STEPS] = crescendoSteps;
    }
  }
  put_to_map_if_not_null(yamlNode, CRESCENDOS, crescendosNode);

  // save sequencer
  YAML::Node sequencerNode;

  for (unsigned i = 0; i < FRAME_GENERALS; i++)
    GOCombination::putToYamlMap(
      sequencerNode, wxString::Format(WX_03U, i), m_framegeneral[i]);
  put_to_map_if_not_null(yamlNode, SEQUENCER, sequencerNode);
}

void GOSetter::FromYaml(const YAML::Node &yamlNode) {
  // restore generals
  const YAML::Node generalsNode = yamlNode[SIMPLE_GENERALS];

  for (unsigned l = m_OrganController->GetGeneralCount(), i = 0; i < l; i++)
    get_from_map_or_null(generalsNode, general_yaml_key(i))
      >> m_OrganController->GetGeneral(i)->GetCombination();

  // restore banked generals
  const YAML::Node bankedGeneralsNode = yamlNode[BANKED_GENERALS];

  for (unsigned l = m_general.size(), i = 0; i < l; i++)
    get_from_map_or_null(bankedGeneralsNode, banked_general_yaml_key(i))
      >> *m_general[i];

  // restore crescendos
  const YAML::Node crescendosNode = yamlNode[CRESCENDOS];

  for (unsigned i = 0; i < N_CRESCENDOS; i++) {
    const YAML::Node crescendoNode
      = get_from_map_or_null(crescendosNode, crescendo_yaml_key(i));
    const YAML::Node crescendoOverridNode
      = get_from_map_or_null(crescendoNode, OVERRIDE_MODE);
    const YAML::Node crescendoSteps
      = get_from_map_or_null(crescendoNode, STEPS);
    unsigned baseIndex = CRESCENDO_STEPS * i;

    m_CrescendoOverrideMode[i] = crescendoOverridNode.as<bool, bool>(true);
    for (unsigned j = 0; j < CRESCENDO_STEPS; j++)
      get_from_map_or_null(crescendoSteps, crescendo_step_yaml_key(j))
        >> *m_crescendo[baseIndex + j];
  }

  // restore sequencer
  const YAML::Node sequencerNode = yamlNode[SEQUENCER];

  for (unsigned i = 0; i < FRAME_GENERALS; i++)
    get_from_map_or_null(sequencerNode, sequencer_cmb_yaml_key(i))
      >> *m_framegeneral[i];
}

bool GOSetter::CopyFrameGenerals(
  unsigned fromIdx, unsigned toIdx, bool changedBefore) {
  const GOGeneralCombination *pNewCmb = m_framegeneral[fromIdx];
  GOGeneralCombination *pOldCmb = m_framegeneral[toIdx];
  bool changed = (changedBefore || !pOldCmb->IsEmpty() || !pNewCmb->IsEmpty());

  pOldCmb->Copy(pNewCmb);
  return changed;
}

// Display entered number on m_PosDisplay in the N__ format
void GOSetter::DisplayNumericPos() {
  std::string numStr;

  if (m_NumericModeDigitsEntered > 0) {
    std::ostringstream oss;

    oss << std::setw(m_NumericModeDigitsEntered) << std::setfill('0')
        << m_NumericModeAccomulated;
    numStr = oss.str();
  }
  std::string strToDisplay
    = numStr + std::string(3 - m_NumericModeDigitsEntered, '_');
  m_PosDisplay.SetContent(strToDisplay);
}

// Display the current sequencer position on m_PosDisplay in the 00N format
void GOSetter::DisplayPos() {
  m_PosDisplay.SetContent(wxString::Format(wxT("%03d"), m_pos));
}

void GOSetter::ButtonStateChanged(int id, bool newState) {
  switch (id) {

  case ID_SETTER_REFRESH_FILES:
    m_IsCmbFileListPopulated = false;
    break;
  case ID_SETTER_PREV_FILE:
    MoveToCmbFile(-1);
    break;
  case ID_SETTER_NEXT_FILE:
    MoveToCmbFile(1);
    break;
  case ID_SETTER_LOAD_FILE:
    if (!m_CmbFileDisplayed.IsEmpty()) {
      // Flash the button until OnCombinationsLoaded()
      m_buttons[ID_SETTER_LOAD_FILE]->Display(true);
      m_OrganController->LoadCombination(m_CmbFileDisplayed);
      // for minimising buttons to press we just make GrandOrgue ready to play
      // from the home position
      SetterActive(false);
      SetPosition(0, true);
    }
    break;
  case ID_SETTER_SAVE_FILE:
    if (
      !m_CmbFileLastLoaded.IsEmpty()
      && m_CmbFileDisplayed == m_CmbFileLastLoaded)
      m_OrganController->ExportCombination(m_CmbFileLastLoaded);
    break;
  case ID_SETTER_PREV:
    Prev();
    break;
  case ID_SETTER_NEXT:
    Next();
    break;
  case ID_SETTER_FULL:
    m_state.m_IsStoreInvisible = newState;
    break;
  case ID_SETTER_SET: {
    m_state.isSetActive = newState;

    wxWindow *const pTopWindow = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;

    if (pTopWindow)
      pTopWindow->UpdateWindowUI();
    break;
  }
  case ID_SETTER_M1:
    SetPosition(m_pos - 1, false);
    break;
  case ID_SETTER_M10:
    SetPosition(m_pos - 10, false);
    break;
  case ID_SETTER_M100:
    SetPosition(m_pos - 100, false);
    break;
  case ID_SETTER_P1:
    SetPosition(m_pos + 1, false);
    break;
  case ID_SETTER_P10:
    SetPosition(m_pos + 10, false);
    break;
  case ID_SETTER_P100:
    SetPosition(m_pos + 100, false);
    break;
  case ID_SETTER_HOME:
    SetPosition(0, false);
    break;
  case ID_SETTER_GC: {
    GOButtonControl *pGc = m_buttons[ID_SETTER_GC];

    pGc->Display(true);
    m_OrganController->Reset();
    pGc->Display(false);
    break;
  }
  case ID_SETTER_CURRENT:
    SetPosition(m_pos);
    break;
  case ID_SETTER_DELETE: {
    bool changed = false;

    for (unsigned j = m_pos; j < m_framegeneral.size() - 1; j++)
      changed = CopyFrameGenerals(j + 1, j, changed);
    UpdateAllButtonsLight(nullptr, -1);
    NotifyCmbPushed(changed, true);
    break;
  }
  case ID_SETTER_INSERT: {
    bool changed = false;

    for (unsigned j = m_framegeneral.size() - 1; j > m_pos; j--)
      changed = CopyFrameGenerals(j - 1, j, changed);
    UpdateAllButtonsLight(nullptr, -1);
    SetPosition(m_pos);
    NotifyCmbPushed(changed, true);
    break;
  }
  case ID_SETTER_L0:
  case ID_SETTER_L1:
  case ID_SETTER_L2:
  case ID_SETTER_L3:
  case ID_SETTER_L4:
  case ID_SETTER_L5:
  case ID_SETTER_L6:
  case ID_SETTER_L7:
  case ID_SETTER_L8:
  case ID_SETTER_L9: {
    unsigned digit = id - ID_SETTER_L0;

    if (m_NumericModeDigitsEntered < 0) {
      // not numeric mode. Change the current position.
      SetPosition(m_pos - (m_pos % 10) + digit);
    } else {
      m_NumericModeDigitsEntered++;
      m_NumericModeAccomulated = m_NumericModeAccomulated * 10 + digit;
      if (m_NumericModeDigitsEntered < 3)
        DisplayNumericPos();
      else {
        m_NumericModeDigitsEntered = -1;
        SetPosition(m_NumericModeAccomulated);
        m_buttons[ID_SETTER_N]->Display(false);
      }
    }
  } break;
  case ID_SETTER_N:
    if (m_NumericModeDigitsEntered < 0) { // enter to the numeric mode
      m_NumericModeDigitsEntered = 0;
      m_NumericModeAccomulated = 0;
      DisplayNumericPos();
    } else { // cancel the numeric mode
      m_NumericModeDigitsEntered = -1;
      DisplayPos();
    }
    m_buttons[ID_SETTER_N]->Display(m_NumericModeDigitsEntered >= 0);
    break;
  case ID_SETTER_GENERAL00:
  case ID_SETTER_GENERAL01:
  case ID_SETTER_GENERAL02:
  case ID_SETTER_GENERAL03:
  case ID_SETTER_GENERAL04:
  case ID_SETTER_GENERAL05:
  case ID_SETTER_GENERAL06:
  case ID_SETTER_GENERAL07:
  case ID_SETTER_GENERAL08:
  case ID_SETTER_GENERAL09:
  case ID_SETTER_GENERAL10:
  case ID_SETTER_GENERAL11:
  case ID_SETTER_GENERAL12:
  case ID_SETTER_GENERAL13:
  case ID_SETTER_GENERAL14:
  case ID_SETTER_GENERAL15:
  case ID_SETTER_GENERAL16:
  case ID_SETTER_GENERAL17:
  case ID_SETTER_GENERAL18:
  case ID_SETTER_GENERAL19:
  case ID_SETTER_GENERAL20:
  case ID_SETTER_GENERAL21:
  case ID_SETTER_GENERAL22:
  case ID_SETTER_GENERAL23:
  case ID_SETTER_GENERAL24:
  case ID_SETTER_GENERAL25:
  case ID_SETTER_GENERAL26:
  case ID_SETTER_GENERAL27:
  case ID_SETTER_GENERAL28:
  case ID_SETTER_GENERAL29:
  case ID_SETTER_GENERAL30:
  case ID_SETTER_GENERAL31:
  case ID_SETTER_GENERAL32:
  case ID_SETTER_GENERAL33:
  case ID_SETTER_GENERAL34:
  case ID_SETTER_GENERAL35:
  case ID_SETTER_GENERAL36:
  case ID_SETTER_GENERAL37:
  case ID_SETTER_GENERAL38:
  case ID_SETTER_GENERAL39:
  case ID_SETTER_GENERAL40:
  case ID_SETTER_GENERAL41:
  case ID_SETTER_GENERAL42:
  case ID_SETTER_GENERAL43:
  case ID_SETTER_GENERAL44:
  case ID_SETTER_GENERAL45:
  case ID_SETTER_GENERAL46:
  case ID_SETTER_GENERAL47:
  case ID_SETTER_GENERAL48:
  case ID_SETTER_GENERAL49:
    PushGeneral(
      *m_general[id - ID_SETTER_GENERAL00 + m_bank * GENERALS], m_buttons[id]);
    break;
  case ID_SETTER_GENERAL_PREV:
  case ID_SETTER_GENERAL_NEXT:
    if (id == ID_SETTER_GENERAL_PREV && m_bank > 0)
      m_bank--;
    if (id == ID_SETTER_GENERAL_NEXT && m_bank < GENERAL_BANKS - 1)
      m_bank++;

    m_BankDisplay.SetContent(wxString::Format(wxT("%c"), m_bank + wxT('A')));
    break;

  case ID_SETTER_REGULAR:
    SetSetterType(GOSetterState::SETTER_REGULAR);
    break;
  case ID_SETTER_SCOPE:
    SetSetterType(GOSetterState::SETTER_SCOPE);
    break;
  case ID_SETTER_SCOPED:
    SetSetterType(GOSetterState::SETTER_SCOPED);
    break;
  case ID_SETTER_CRESCENDO_A:
  case ID_SETTER_CRESCENDO_B:
  case ID_SETTER_CRESCENDO_C:
  case ID_SETTER_CRESCENDO_D:
    SetCrescendoType(id - ID_SETTER_CRESCENDO_A);
    break;

  case ID_SETTER_CRESCENDO_PREV:
    Crescendo(m_crescendopos - 1, true);
    break;
  case ID_SETTER_CRESCENDO_NEXT:
    Crescendo(m_crescendopos + 1, true);
    break;
  case ID_SETTER_CRESCENDO_CURRENT:
    PushGeneral(
      *m_crescendo[m_crescendopos + m_crescendobank * CRESCENDO_STEPS],
      nullptr);
    break;

  case ID_SETTER_CRESCENDO_OVERRIDE: {
    wxString cmbStateName = crescendo_cmb_state_name(newState, m_crescendobank);

    m_CrescendoOverrideMode[m_crescendobank] = newState;
    for (unsigned i = 0; i < CRESCENDO_STEPS; i++)
      m_crescendo[N_CRESCENDOS * m_crescendobank + i]->SetCombinationStateName(
        cmbStateName);
    m_buttons[ID_SETTER_CRESCENDO_OVERRIDE]->Display(newState);
    break;
  }
  case ID_SETTER_PITCH_M1:
    m_OrganController->GetRootPipeConfigNode().ModifyManualTuning(-1);
    m_OrganController->GetRootPipeConfigNode().ModifyAutoTuningCorrection(-1);
    break;
  case ID_SETTER_PITCH_M10:
    m_OrganController->GetRootPipeConfigNode().ModifyManualTuning(-10);
    m_OrganController->GetRootPipeConfigNode().ModifyAutoTuningCorrection(-10);
    break;
  case ID_SETTER_PITCH_M100:
    m_OrganController->GetRootPipeConfigNode().ModifyManualTuning(-100);
    m_OrganController->GetRootPipeConfigNode().ModifyAutoTuningCorrection(-100);
    break;
  case ID_SETTER_PITCH_P1:
    m_OrganController->GetRootPipeConfigNode().ModifyManualTuning(1);
    m_OrganController->GetRootPipeConfigNode().ModifyAutoTuningCorrection(1);
    break;
  case ID_SETTER_PITCH_P10:
    m_OrganController->GetRootPipeConfigNode().ModifyManualTuning(10);
    m_OrganController->GetRootPipeConfigNode().ModifyAutoTuningCorrection(10);
    break;
  case ID_SETTER_PITCH_P100:
    m_OrganController->GetRootPipeConfigNode().ModifyManualTuning(100);
    m_OrganController->GetRootPipeConfigNode().ModifyAutoTuningCorrection(100);
    break;
  case ID_SETTER_SAVE_SETTINGS:
    m_OrganController->Save();
    break;

  case ID_SETTER_TEMPERAMENT_NEXT:
  case ID_SETTER_TEMPERAMENT_PREV: {
    unsigned index
      = m_OrganController->GetSettings().GetTemperaments().GetTemperamentIndex(
        m_OrganController->GetTemperament());
    index += m_OrganController->GetSettings()
               .GetTemperaments()
               .GetTemperamentCount();
    if (id == ID_SETTER_TEMPERAMENT_NEXT)
      index++;
    else
      index--;
    index = index
      % m_OrganController->GetSettings()
          .GetTemperaments()
          .GetTemperamentCount();
    m_OrganController->SetTemperament(
      m_OrganController->GetSettings().GetTemperaments().GetTemperamentName(
        index));
  } break;

  case ID_SETTER_TRANSPOSE_DOWN:
  case ID_SETTER_TRANSPOSE_UP: {
    int value = m_OrganController->GetSettings().Transpose();
    if (id == ID_SETTER_TRANSPOSE_UP)
      value++;
    else
      value--;
    SetTranspose(value);
  } break;
  case ID_SETTER_VOLUME_DOWN:
  case ID_SETTER_VOLUME_UP:
    m_OrganController->SetGain(
      m_OrganController->GetGain() + (id == ID_SETTER_VOLUME_UP ? 1 : -1));
    break;
  case ID_SETTER_AUDIO_PANIC: {
    wxCommandEvent event(wxEVT_MENU, ID_AUDIO_PANIC);
    wxTheApp->GetTopWindow()->GetEventHandler()->AddPendingEvent(event);
  } break;
  case ID_SETTER_FILE_EXIT: {
    wxCommandEvent event(wxEVT_MENU, ID_FILE_EXIT);
    wxTheApp->GetTopWindow()->GetEventHandler()->AddPendingEvent(event);
  } break;
  }
}

void GOSetter::PreparePlayback() {
  DisplayPos();
  m_NameDisplay.SetContent(m_OrganController->GetOrganName());

  wxCommandEvent event(wxEVT_SETVALUE, ID_METER_FRAME_SPIN);

  event.SetInt(m_pos);
  wxTheApp->GetTopWindow()->GetEventHandler()->AddPendingEvent(event);
  m_CrescendoDisplay.SetContent(
    wxString::Format(wxT("%d"), m_crescendopos + 1));
  m_BankDisplay.SetContent(wxString::Format(wxT("%c"), m_bank + wxT('A')));
  UpdateTranspose();
  UpdateGain();
}

void GOSetter::OnCombinationsLoaded(
  const wxString &yamlDir, const wxString &yamlFile) {
  if (yamlDir != m_CmbFilesDir) {
    m_CmbFilesDir = yamlDir;
    m_CmbFileList.clear();
    m_IsCmbFileListPopulated = false;
    m_CmbFilePos = -1;
    // loaded combinations from a new dir
  } else {
    // loaded combinations from the same dir as before
    m_CmbFilePos = m_IsCmbFileListPopulated && !yamlFile.IsEmpty()
      ? FindCmbFilePosFor(yamlFile)
      : -1;
  }
  m_CmbFileLastLoaded = yamlFile;
  m_state.m_IsModified = false;
  DisplayCmbFile(m_CmbFileLastLoaded);
}

void GOSetter::OnCombinationsSaved(const wxString &yamlFile) {
  if (yamlFile == m_CmbFileLastLoaded)
    m_state.m_IsModified = false;
  else if (wxFileName(yamlFile).GetPath() == m_CmbFilesDir) {
    // Possible a new file has been created in the same directory, so we need to
    // refresh
    m_IsCmbFileListPopulated = false;
    // switch to the new file
    m_CmbFileLastLoaded = yamlFile;
    m_state.m_IsModified = false;
  }
  DisplayCmbFile(m_CmbFileLastLoaded);
}

void GOSetter::Update() {}

void GOSetter::SetterActive(bool on) {
  m_buttons[ID_SETTER_SET]->SetButtonState(on);
}

void GOSetter::ToggleSetter() { m_buttons[ID_SETTER_SET]->Push(); }

void GOSetter::UpdateAllButtonsLight(
  GOButtonControl *buttonToLight, int manualIndexOnlyFor) {
  if (manualIndexOnlyFor < 0) {
    updateOneButtonLight(m_buttons[ID_SETTER_HOME], buttonToLight);
    for (unsigned i = 0; i < 10; i++)
      updateOneButtonLight(m_buttons[ID_SETTER_L0 + i], buttonToLight);
    for (unsigned i = 0; i < GENERALS; i++)
      updateOneButtonLight(m_buttons[ID_SETTER_GENERAL00 + i], buttonToLight);
  }
}

void GOSetter::UpdateAllSetsButtonsLight(
  GOButtonControl *buttonToLight, int manualIndexOnlyFor) {
  for (GOCombinationButtonSet *pCmbButtonSet :
       m_OrganController->GetCombinationButtonSets())
    pCmbButtonSet->UpdateAllButtonsLight(buttonToLight, manualIndexOnlyFor);
}

void GOSetter::PushGeneral(
  GOGeneralCombination &cmb, GOButtonControl *pButtonToLight) {
  NotifyCmbPushed(cmb.Push(m_state));
  if (pButtonToLight || IsCurrentCrescendoOverride()) {
    // Otherwise the crescendo in add mode: not to switch off combination
    // buttons
    UpdateAllSetsButtonsLight(pButtonToLight, -1);
  }
}

void GOSetter::ProcessPushDivisional(
  unsigned startManualIndex,
  std::function<std::pair<GOButtonControl *, GODivisionalCombination *>(
    unsigned)> findManualDivisional) {
  // loop across all coupled manual, including the startManual itself
  for (unsigned coupledManualIndex :
       m_OrganController->GetCoupledManualsForDivisional(startManualIndex)) {
    auto coupled = findManualDivisional(coupledManualIndex);

    if (
      coupled.second
      // Set affects only the startManual, not the coupled manuals
      && (!m_state.isSetActive || coupledManualIndex == startManualIndex)) {
      NotifyCmbPushed(coupled.second->Push(m_state));
      if (coupled.first || IsCurrentCrescendoOverride())
        UpdateAllSetsButtonsLight(coupled.first, coupledManualIndex);
    }
  }
}

void GOSetter::Next() { SetPosition(m_pos + 1); }

void GOSetter::Prev() { SetPosition(m_pos - 1); }

void GOSetter::Push() { SetPosition(m_pos); }

unsigned GOSetter::GetPosition() { return m_pos; }

void GOSetter::SetSetterType(GOSetterState::SetterType type) {
  m_state.m_SetterType = type;
  m_buttons[ID_SETTER_REGULAR]->Display(type == GOSetterState::SETTER_REGULAR);
  m_buttons[ID_SETTER_SCOPE]->Display(type == GOSetterState::SETTER_SCOPE);
  m_buttons[ID_SETTER_SCOPED]->Display(type == GOSetterState::SETTER_SCOPED);
}

void GOSetter::SetCrescendoType(unsigned no) {
  m_crescendobank = no;
  m_buttons[ID_SETTER_CRESCENDO_A]->Display(no == 0);
  m_buttons[ID_SETTER_CRESCENDO_B]->Display(no == 1);
  m_buttons[ID_SETTER_CRESCENDO_C]->Display(no == 2);
  m_buttons[ID_SETTER_CRESCENDO_D]->Display(no == 3);
  m_buttons[ID_SETTER_CRESCENDO_OVERRIDE]->Display(
    m_CrescendoOverrideMode[m_crescendobank]);
}

void GOSetter::UpdatePosition(int pos) {
  if (pos != (int)m_pos)
    SetPosition(pos);
}

void GOSetter::SetPosition(int pos, bool push) {
  wxString buffer;
  int old_pos = m_pos;
  while (pos < 0)
    pos += m_framegeneral.size();
  while (pos >= (int)m_framegeneral.size())
    pos -= m_framegeneral.size();
  m_pos = pos;
  if (push) {
    PushGeneral(*m_framegeneral[m_pos], m_buttons[ID_SETTER_L0 + m_pos % 10]);
    m_buttons[ID_SETTER_HOME]->Display(m_pos == 0);
  }
  DisplayPos();
  if (pos != old_pos) {
    wxCommandEvent event(wxEVT_SETVALUE, ID_METER_FRAME_SPIN);
    event.SetInt(m_pos);
    wxTheApp->GetTopWindow()->GetEventHandler()->AddPendingEvent(event);
  }
}

void GOSetter::Crescendo(int newpos, bool force) {
  if (newpos < 0)
    newpos = 0;
  if (newpos > CRESCENDO_STEPS - 1)
    newpos = CRESCENDO_STEPS - 1;
  if (m_state.isSetActive && !force)
    return;
  unsigned pos = newpos;
  if (pos == m_crescendopos)
    return;

  bool crescendoAddMode = !m_CrescendoOverrideMode[m_crescendobank];
  bool changed = false;

  while (pos > m_crescendopos) {
    const unsigned oldIdx = m_crescendopos + m_crescendobank * CRESCENDO_STEPS;
    const unsigned newIdx = oldIdx + 1;

    ++m_crescendopos;
    changed = changed || m_crescendo[newIdx]->Push(m_state);
  }

  while (pos < m_crescendopos) {
    --m_crescendopos;

    const unsigned newIdx = m_crescendopos + m_crescendobank * CRESCENDO_STEPS;

    changed = changed || m_crescendo[newIdx]->Push(m_state);
  }
  // switch combination buttons off in the crescendo override mode
  if (changed && !crescendoAddMode)
    ResetCmbButtons();
  NotifyCmbPushed(changed);

  wxString buffer;
  buffer.Printf(wxT("%d"), m_crescendopos + 1);
  m_CrescendoDisplay.SetContent(buffer);
}

void GOSetter::ControlChanged(GOControl *control) {
  if (control == &m_CrescendoCtrl)
    Crescendo(m_CrescendoCtrl.GetEnclosureValue() * CRESCENDO_STEPS / 128);
}

void GOSetter::UpdateTranspose() {
  m_TransposeDisplay.SetContent(
    wxString::Format(wxT("%d"), m_OrganController->GetSettings().Transpose()));
}

void GOSetter::SetTranspose(int value) {
  if (m_OrganController->GetSettings().Transpose() != value) {
    wxCommandEvent event(wxEVT_SETVALUE, ID_METER_TRANSPOSE_SPIN);
    event.SetInt(value);
    wxTheApp->GetTopWindow()->GetEventHandler()->AddPendingEvent(event);
  }
  m_OrganController->GetSettings().Transpose(value);
  m_OrganController->AllNotesOff();
  UpdateTranspose();
}

void GOSetter::UpdateGain() {
  m_VolumeDisplay.SetContent(
    wxString::Format(wxT("%d dB"), m_OrganController->GetGain()));
}

void GOSetter::UpdateModified(bool modified) {
  if (m_buttons.size())
    m_buttons[ID_SETTER_SAVE_SETTINGS]->Display(modified);
}

GOEnclosure *GOSetter::GetEnclosure(const wxString &name, bool is_panel) {
  if (name == wxT("Swell"))
    return &m_CrescendoCtrl;

  return NULL;
}

GOLabelControl *GOSetter::GetLabelControl(const wxString &name, bool is_panel) {
  if (name == wxT("Label") || name == wxT("SequencerLabel"))
    return &m_PosDisplay;

  if (name == wxT("CrescendoLabel"))
    return &m_CrescendoDisplay;

  if (name == wxT("GeneralLabel"))
    return &m_BankDisplay;

  if (name == wxT("PitchLabel"))
    return m_OrganController->GetPitchLabel();

  if (name == wxT("TemperamentLabel"))
    return m_OrganController->GetTemperamentLabel();

  if (name == wxT("TransposeLabel"))
    return &m_TransposeDisplay;

  if (name == KEY_VOLUME_LABEL)
    return &m_VolumeDisplay;

  if (name == KEY_CURR_FILE_NAME)
    return &m_CurrFileDisplay;

  if (is_panel)
    return NULL;

  if (name == wxT("OrganNameLabel"))
    return &m_NameDisplay;

  return NULL;
}
