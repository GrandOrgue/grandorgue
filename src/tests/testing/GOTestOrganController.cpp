/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestOrganController.h"

#include <array>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <wx/intl.h>

#include "combinations/GOSetter.h"
#include "combinations/model/GOCombinationDefinition.h"
#include "combinations/model/GOGeneralCombination.h"
#include "combinations/model/GOSetterState.h"
#include "config/GOConfig.h"
#include "config/GOConfigFileWriter.h"
#include "config/GOConfigWriter.h"
#include "control/GOButtonControl.h"
#include "loader/GOOrganReader.h"
#include "loader/GOProgressMonitor.h"
#include "midi/elements/GOMidiShortcutReceiver.h"
#include "model/GOEnclosure.h"
#include "model/GOManual.h"
#include "model/GORank.h"
#include "model/GOSoundingPipe.h"
#include "model/GOTremulant.h"
#include "model/GOWindchest.h"
#include "model/pipe-config/GOPipeConfig.h"
#include "model/pipe-config/GOPipeConfigNode.h"
#include "temperaments/GOTemperament.h"
#include "temperaments/GOTemperamentFollower.h"
#include "temperaments/GOTemperamentFollowerListener.h"
#if defined(GO_USE_MTS_ESP)
#include "temperaments/GOTemperamentMtsEsp.h"
#endif // GO_USE_MTS_ESP

#include "GOBuffer.h"
#include "GOOrgan.h"
#include "GOOrganController.h"
#if defined(GO_USE_MTS_ESP)
#include "GOTestMtsEspSource.h"
#endif // GO_USE_MTS_ESP
#include "GOTestScope.h"

// Smallest ODF that survives LoadOrganCoreData() to completion: one
// windchest group, one manual, no stops/couplers/tremulants/switches/ranks
// (all optional, default to 0). Checked into src/tests/testing/resources
// rather than generated at runtime.
static const wxString MINIMAL_ODF_PATH
  = wxT(GO_TEST_RESOURCES_DIR "/minimal.organ");

// Has an enclosure without the mandatory AmpMinimumLevel, so
// LoadOrganCoreData() throws after the enclosure is created.
static const wxString BROKEN_ENCLOSURE_ODF_PATH
  = wxT(GO_TEST_RESOURCES_DIR "/broken-enclosure.organ");

// Has a general without the mandatory keys, so LoadOrganCoreData() throws in
// LoadCmbButtons(), after the metronome windchest and the internal enclosures
// are added.
static const wxString BROKEN_GENERAL_ODF_PATH
  = wxT(GO_TEST_RESOURCES_DIR "/broken-general.organ");

static class GOTestProgressMonitor : public GOProgressMonitor {
public:
  void Setup(long max, const wxString &title, const wxString &msg) override {}
  void Reset(long max, const wxString &msg) override {}
  bool Update(unsigned value, const wxString &msg) override { return true; }
} s_ProgressMonitor;

GOTestOrganController::~GOTestOrganController() {}

std::string GOTestOrganController::GetName() { return name; }

void GOTestOrganController::run() {
  try {
    GO_RUN_TEST(TestOnStateLifecycleSending())
    GO_RUN_TEST(TestGetSetterBeforeLoad())
    GO_RUN_TEST(TestClearIdempotency())
    GO_RUN_TEST(TestOrganCoreData())
    GO_RUN_TEST(TestLoadAfterFailedLoad())
    GO_RUN_TEST(TestLoadAfterLateFailedLoad())
    GO_RUN_TEST(TestClearResetsSetterButtons())
    GO_RUN_TEST(TestClearResetsButtonShortcuts())
    GO_RUN_TEST(TestInternalTremulantsInCombinations())
    GO_RUN_TEST(TestEngineTremulantTasks())
#if defined(GO_USE_MTS_ESP)
    GO_RUN_TEST(TestTemperamentFollower())
#endif // GO_USE_MTS_ESP
  } catch (const wxString &e) {
    throw GOTestException(
      std::string("Unexpected wxString exception: ") + e.ToStdString());
  }
}

void GOTestOrganController::TestOnStateLifecycleSending() {
  GOAssert(
    controller->p_OnStateButton,
    "The On indicator button should exist after the constructor");
  GOAssert(
    !controller->p_OnStateButton->IsLifecycleSendingEnabled(),
    "The On indicator should not send MIDI events in the lifecycle calls");
}

bool GOTestOrganController::RegistrySets::HasSameSizes(
  const RegistrySets &other) const {
  return cacheObjects.size() == other.cacheObjects.size()
    && referencingObjects.size() == other.referencingObjects.size()
    && combinationButtonSets.size() == other.combinationButtonSets.size()
    && midiObjects.size() == other.midiObjects.size()
    && midiEventHandlers.size() == other.midiEventHandlers.size()
    && lifecycleListeners.size() == other.lifecycleListeners.size()
    && saveableObjects.size() == other.saveableObjects.size();
}

std::string GOTestOrganController::RegistrySets::ToString() const {
  return "cache: " + std::to_string(cacheObjects.size()) + ", referencing: "
    + std::to_string(referencingObjects.size()) + ", combination button sets: "
    + std::to_string(combinationButtonSets.size())
    + ", midi objects: " + std::to_string(midiObjects.size())
    + ", event handlers: " + std::to_string(midiEventHandlers.size())
    + ", lifecycle listeners: " + std::to_string(lifecycleListeners.size())
    + ", saveable: " + std::to_string(saveableObjects.size());
}

// Collects the registered objects as addresses
template <class T>
static std::set<const void *> to_address_set(const std::vector<T *> &objects) {
  std::set<const void *> addresses;

  for (T *pObj : objects)
    addresses.insert(pObj);
  return addresses;
}

GOTestOrganController::RegistrySets GOTestOrganController::GetRegistrySets() {
  controller->SetFrozen(true);

  const RegistrySets sets{
    to_address_set(controller->GetCacheObjects()),
    to_address_set(controller->GetReferencingObjects()),
    to_address_set(controller->GetCombinationButtonSets()),
    to_address_set(controller->GetMidiObjects()),
    to_address_set(controller->GetMidiEventHandlers()),
    to_address_set(controller->GetLifecycleListeners()),
    to_address_set(controller->GetSaveableObjects())};

  controller->SetFrozen(false);
  return sets;
}

void GOTestOrganController::CheckClearedCoreData() {
  GOAssert(
    controller->GetWindchestCount() == 0,
    "ClearOrganCoreData() should remove all windchests");
  GOAssert(
    controller->GetEnclosureCount() == 0,
    "ClearOrganCoreData() should remove all enclosures");
  GOAssert(
    controller->GetRankCount() == 0,
    "ClearOrganCoreData() should remove all ranks");
  GOAssert(
    !controller->GetMasterEnclosure(),
    "ClearOrganCoreData() should reset the master enclosure");
  GOAssert(
    controller->GetRootPipeConfigNode().GetChildCount() == 0,
    "ClearOrganCoreData() should detach all children of the root pipe config "
    "node");
  GOAssert(
    controller->GetGeneralTemplate().GetElements().empty(),
    "ClearOrganCoreData() should clear the general template");
}

void GOTestOrganController::LoadCoreData(const wxString &odfPath) {
  const GOOrgan organ(odfPath);
  GOOrganReader organReader(
    controller->m_config,
    organ,
    wxEmptyString,
    controller->m_FileStore,
    s_ProgressMonitor);

  controller->LoadOrganCoreData(organReader.GetConfigReader());
  organReader.ReportUnused();
}

std::string GOTestOrganController::SaveCoreData() {
  GOConfigFileWriter cfgFile;
  GOConfigWriter cfgWriter(cfgFile, false);

  controller->SetFrozen(true);
  controller->SaveOrganCoreData(cfgWriter);
  controller->SetFrozen(false);

  const wxString cmbPath
    = wxString::Format(wxT("%s/test.cmb"), organ_directory);

  GOAssert(
    cfgFile.Save(cmbPath), "SaveOrganCoreData() output should be writable");
  GOAssert(wxFileExists(cmbPath), "The .cmb file should have been created");

  // the file is compressed, so take the plain content from the writer
  GOBuffer<uint8_t> cmbBuf;

  GOAssert(
    cfgFile.GetFileContent(cmbBuf, false),
    "The plain .cmb content should be available");

  const std::string cmbText((const char *)cmbBuf.get(), cmbBuf.GetSize());

  for (const char *pGroup :
       {"[SetterMasterVolume]", "[SetterMaster001]", "[SetterMaster002]"})
    GOAssert(
      cmbText.find(pGroup) != std::string::npos,
      std::string("The saved .cmb should contain ") + pGroup);
  return cmbText;
}

void GOTestOrganController::CheckLoadedCoreData() {
  GOAssert(
    controller->GetOrganName() == wxT("Test Organ"),
    "LoadOrganCoreData() should populate the organ name from the ODF");
  // 1 windchest group from the ODF (NumberOfWindchestGroups=1) plus 1 more
  // that GOMetronome::createWindchest() creates to route its own sound and
  // LoadOrganCoreData() registers, regardless of the ODF's own count.
  GOAssert(
    controller->GetWindchestCount() == 2,
    "LoadOrganCoreData() should populate the ODF's windchest group plus "
    "GOMetronome's own, got: "
      + std::to_string(controller->GetWindchestCount()));

  // The internal enclosures: the master and one per windchest (including the
  // metronome's), created by the controller and not by the GUI panel.
  const unsigned nWindchests = controller->GetWindchestCount();

  GOAssert(
    controller->GetEnclosureCount() == 1 + nWindchests,
    "InitInternalEnclosures() should create the master and one enclosure per "
    "windchest, got: "
      + std::to_string(controller->GetEnclosureCount()));
  GOAssert(
    controller->GetODFEnclosureCount() == 0,
    "The internal enclosures should not be counted as ODF enclosures, got: "
      + std::to_string(controller->GetODFEnclosureCount()));
  GOAssert(
    controller->GetMasterEnclosure()
      && controller->GetMasterEnclosure()->GetName() == wxT("Master")
      && controller->GetEnclosureElement(0) == controller->GetMasterEnclosure(),
    "The master enclosure should be the first enclosure");
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    GOEnclosure *pEnc = controller->GetInternalEnclosure(windchestI);
    const std::vector<GOEnclosure *> &windchestEncs
      = controller->GetWindchest(windchestI)->GetEnclosures();
    const std::string suffix
      = ", windchest index: " + std::to_string(windchestI);

    GOAssert(
      pEnc == controller->GetEnclosureElement(windchestI + 1),
      "Internal enclosures should follow the master in the windchest "
      "order"
        + suffix);
    GOAssert(
      pEnc->GetName() == controller->GetWindchest(windchestI)->GetName(),
      "An internal enclosure should be named after its windchest" + suffix);
    GOAssert(
      windchestEncs.size() == 2
        && windchestEncs[0] == controller->GetMasterEnclosure()
        && windchestEncs[1] == pEnc,
      "A windchest should have the master and its own enclosure" + suffix);
  }
  GOAssert(
    controller->GetInternalEnclosure(0)->GetHardName() == wxT("Windchest001"),
    "An ODF windchest without a hard name should give Windchest001");
  GOAssert(
    controller->GetInternalEnclosure(nWindchests - 1)->GetHardName()
      == wxT("Metronome"),
    "The metronome windchest should have an internal enclosure with its hard "
    "name");

  // The internal tremulants: one per windchest, after the ODF ones.
  GOAssert(
    controller->GetODFTremulantCount() == 0,
    "The internal tremulants should not be counted as ODF tremulants, got: "
      + std::to_string(controller->GetODFTremulantCount()));
  GOAssert(
    controller->GetTremulantCount()
      == controller->GetODFTremulantCount() + nWindchests,
    "InitInternalTremulants() should create one tremulant per windchest, got: "
      + std::to_string(controller->GetTremulantCount()));
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    GOTremulant *pTremulant = controller->GetInternalTremulant(windchestI);
    GOWindchest *pWindchest = controller->GetWindchest(windchestI);
    const std::string suffix
      = ", windchest index: " + std::to_string(windchestI);

    GOAssert(
      pTremulant
        == controller->GetTremulant(
          controller->GetODFTremulantCount() + windchestI),
      "Internal tremulants should follow the ODF ones in the windchest order"
        + suffix);
    GOAssert(
      pWindchest->GetTremulantCount() == 1
        && pWindchest->GetTremulantId(0)
          == controller->GetODFTremulantCount() + windchestI,
      "A windchest should have its own internal tremulant" + suffix);
    GOAssert(
      pTremulant->GetTremulantType() == GOTremulant::SYNTH
        && !pTremulant->IsOdfDefined(),
      "An internal tremulant should be a not-ODF synth one" + suffix);
    GOAssert(
      pTremulant->GetContext()
        && pTremulant->GetContext()->GetName() == wxT("tremulants-internal"),
      "An internal tremulant should be in the tremulants-internal context"
        + suffix);
    GOAssert(
      pTremulant->GetHardName()
        == controller->GetInternalEnclosure(windchestI)->GetHardName(),
      "An internal tremulant should have the hard name of its windchest"
        + suffix);
  }
  GOAssert(
    GOOrganController::getInternalTremulantName(2)
      == wxT("InternalTremulant002"),
    "getInternalTremulantName() should give a 3-digit group name");

  // Regression test: GOOrganModel::Load() must register every ODF windchest
  // in m_WindchestNByPipeConfig (via AddWindchest()), not just push it onto
  // m_windchests directly. GOCommonControllerTest-based fixtures always
  // build windchests through AddWindchest() themselves, so only a real
  // Load() call - as done here - can catch a regression where the ODF
  // windchest loop bypasses it and CollectWindchestsForNode() then fails
  // its assert(windchestN) for every real ODF windchest.
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    std::set<unsigned> outWindchests;

    controller->CollectWindchestsForNode(
      controller->GetWindchest(windchestI)->GetPipeConfig(), outWindchests);
    GOAssert(
      outWindchests == std::set<unsigned>{windchestI + 1},
      "CollectWindchestsForNode() should resolve a real ODF-loaded "
      "windchest's own node to its windchest number, windchest index: "
        + std::to_string(windchestI));
  }
}

void GOTestOrganController::TestGetSetterBeforeLoad() {
  GOAssert(
    controller->GetSetter(),
    "The setter should exist before the first loading");
}

void GOTestOrganController::TestClearIdempotency() {
  const RegistrySets setsBefore = GetRegistrySets();
  GOSetter *const pSetter = controller->GetSetter();

  controller->ClearOrganCoreData();
  controller->ClearOrganCoreData();
  GOAssert(
    GetRegistrySets() == setsBefore,
    "ClearOrganCoreData() without a loading should not change the "
    "registries");
  GOAssert(
    controller->GetSetter() == pSetter,
    "ClearOrganCoreData() without a loading should keep the setter");
}

// Deliberately does not go through the public Load()/Clear(), since those
// unconditionally call LoadObjects() (whose error path pops up a
// GOMessageBox, needing a display, when GOMetronome's sound files aren't
// installed in this environment). GOTestOrganController is a friend of
// GOOrganController precisely so this test can call the non-cache phase
// methods (LoadOrganCoreData/SaveOrganCoreData/ClearOrganCoreData)
// directly, skipping the other phases entirely.
void GOTestOrganController::TestOrganCoreData() {
  const RegistrySets setsAfterConstructor = GetRegistrySets();

  LoadCoreData(MINIMAL_ODF_PATH);
  CheckLoadedCoreData();

  const RegistrySets setsAfterLoad = GetRegistrySets();
  const std::string cmbText = SaveCoreData();

  for (const char *pGroup :
       {"[SetterMasterVolume]",
        "[SetterMaster001]",
        "[SetterMaster002]",
        "[InternalTremulant001]",
        "[InternalTremulant002]"})
    GOAssert(
      cmbText.find(pGroup) != std::string::npos,
      std::string("The saved .cmb should contain ") + pGroup);

  // ClearOrganCoreData() idempotency: calling it multiple times must not
  // crash, and a second call must be a safe no-op (this is exactly what
  // the m_IsOrganCoreDataLoaded flag is for).
  controller->ClearOrganCoreData();
  CheckClearedCoreData();
  controller->ClearOrganCoreData();
  CheckClearedCoreData();
  GOAssert(
    GetRegistrySets() == setsAfterConstructor,
    "ClearOrganCoreData() should return the registries to the state after "
    "the constructor: "
      + setsAfterConstructor.ToString()
      + ", got: " + GetRegistrySets().ToString());

  // The same controller loads again and behaves as a fresh one
  LoadCoreData(MINIMAL_ODF_PATH);
  CheckLoadedCoreData();

  const RegistrySets setsAfterReload = GetRegistrySets();

  GOAssert(
    setsAfterReload.HasSameSizes(setsAfterLoad),
    "The repeated loading should give the registries of the same sizes: "
      + setsAfterLoad.ToString() + ", got: " + setsAfterReload.ToString());
  GOAssert(
    SaveCoreData() == cmbText,
    "The repeated loading should save the same .cmb");

  // Used to fail with "pure virtual method called" because the root node kept
  // dangling children after the first clearing
  GOPipeConfig &rootPipeConfig
    = controller->GetRootPipeConfigNode().GetPipeConfig();

  rootPipeConfig.SetAmplitude(rootPipeConfig.GetAmplitude() + 10);
  controller->ClearOrganCoreData();
  CheckClearedCoreData();
}

void GOTestOrganController::TestLoadAfterFailedLoad() {
  const RegistrySets setsAfterConstructor = GetRegistrySets();
  bool isThrown = false;

  try {
    LoadCoreData(BROKEN_ENCLOSURE_ODF_PATH);
  } catch (const wxString &) {
    isThrown = true;
  }
  GOAssert(isThrown, "LoadOrganCoreData() should fail on the broken enclosure");
  // the half-loaded enclosure must have been deleted without a crash or leak
  controller->SetFrozen(false);
  controller->ClearOrganCoreData();
  CheckClearedCoreData();
  GOAssert(
    GetRegistrySets() == setsAfterConstructor,
    "ClearOrganCoreData() after a failed loading should return the registries "
    "to the state after the constructor");

  LoadCoreData(MINIMAL_ODF_PATH);
  CheckLoadedCoreData();
  controller->ClearOrganCoreData();
}

void GOTestOrganController::TestLoadAfterLateFailedLoad() {
  const RegistrySets setsAfterConstructor = GetRegistrySets();
  bool isThrown = false;

  try {
    LoadCoreData(BROKEN_GENERAL_ODF_PATH);
  } catch (const wxString &) {
    isThrown = true;
  }
  GOAssert(isThrown, "LoadOrganCoreData() should fail on the broken general");
  GOAssert(
    controller->GetMasterEnclosure(),
    "The internal enclosures should have been added before the failure");
  controller->SetFrozen(false);
  controller->ClearOrganCoreData();
  CheckClearedCoreData();
  GOAssert(
    GetRegistrySets() == setsAfterConstructor,
    "ClearOrganCoreData() after a late failed loading should return the "
    "registries to the state after the constructor");

  LoadCoreData(MINIMAL_ODF_PATH);
  CheckLoadedCoreData();
  controller->ClearOrganCoreData();
}

void GOTestOrganController::TestClearResetsSetterButtons() {
  static const wxString buttonNames[]
    = {wxT("Home"), wxT("L3"), wxT("General01")};

  GOSetter *const pSetter = controller->GetSetter();

  LoadCoreData(MINIMAL_ODF_PATH);
  for (const wxString &buttonName : buttonNames)
    pSetter->GetButtonControl(buttonName, false)->Display(true);
  controller->ClearOrganCoreData();
  for (const wxString &buttonName : buttonNames)
    GOAssert(
      !pSetter->GetButtonControl(buttonName, false)->IsEngaged(),
      "ClearOrganCoreData() should switch off the setter button "
        + buttonName.ToStdString());
}

void GOTestOrganController::TestClearResetsButtonShortcuts() {
  static const unsigned SHORTCUT_KEY = 65;

  GOMidiShortcutReceiver *const pReceiver
    = controller->GetSetter()
        ->GetButtonControl(wxT("L3"), false)
        ->GetMidiShortcutReceiver();

  GOAssert(pReceiver, "A setter button should have a shortcut receiver");
  LoadCoreData(MINIMAL_ODF_PATH);
  pReceiver->SetShortcut(SHORTCUT_KEY);
  controller->ClearOrganCoreData();
  GOAssert(
    pReceiver->GetShortcut() == 0,
    "ClearOrganCoreData() should reset the shortcut key of a setter button");

  // the organ without a ShortcutKey must not inherit the previous key
  LoadCoreData(MINIMAL_ODF_PATH);
  GOAssert(
    pReceiver->GetShortcut() == 0,
    "A reloaded organ should not inherit the shortcut key of a setter button");
  controller->ClearOrganCoreData();
}

void GOTestOrganController::TestInternalTremulantsInCombinations() {
  LoadCoreData(MINIMAL_ODF_PATH);

  const unsigned nWindchests = controller->GetWindchestCount();
  const unsigned nOdfTremulants = controller->GetODFTremulantCount();
  const GOCombinationDefinition &generalTemplate
    = controller->GetGeneralTemplate();
  GOGeneralCombination general(*controller, false);
  std::vector<int> elementNs;

  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    const int elementN = generalTemplate.FindElement(
      GOCombinationDefinition::COMBINATION_TREMULANT,
      -1,
      nOdfTremulants + windchestI + 1);
    const std::string suffix
      = ", windchest index: " + std::to_string(windchestI);

    GOAssert(
      elementN >= 0,
      "The general template should contain the internal tremulant" + suffix);
    GOAssert(
      generalTemplate.GetElements()[elementN].control
          == controller->GetInternalTremulant(windchestI)
        && generalTemplate.GetElements()[elementN].store_unconditional,
      "The template element should be the internal tremulant stored "
      "unconditionally"
        + suffix);
    elementNs.push_back(elementN);
  }

  GOSetterState regularStore;
  GOSetterState scopeStore;
  GOSetterState scopedStore;
  const GOSetterState restore;

  regularStore.isSetActive = true;
  scopeStore.isSetActive = true;
  scopeStore.m_SetterType = GOSetterState::SETTER_SCOPE;
  scopedStore.isSetActive = true;
  scopedStore.m_SetterType = GOSetterState::SETTER_SCOPED;

  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++)
    controller->GetInternalTremulant(windchestI)
      ->SetCombinationState(true, wxEmptyString);

  // A regular general stores the engaged tremulants and engages them back
  general.Push(regularStore);
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    GOAssert(
      general.GetElementState(elementNs[windchestI]) == BOOL3_TRUE,
      "A regular general should store an engaged internal tremulant, "
      "windchest index: "
        + std::to_string(windchestI));
    controller->GetInternalTremulant(windchestI)
      ->SetCombinationState(false, wxEmptyString);
  }
  general.Push(restore);
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    GOAssert(
      controller->GetInternalTremulant(windchestI)->IsEngaged(),
      "A general should engage the stored internal tremulant back, windchest "
      "index: "
        + std::to_string(windchestI));
  }

  // A regular general stores a disengaged tremulant as disengaged
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++)
    controller->GetInternalTremulant(windchestI)
      ->SetCombinationState(false, wxEmptyString);
  general.Push(regularStore);
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    GOAssert(
      general.GetElementState(elementNs[windchestI]) == BOOL3_FALSE,
      "A regular general should store a disengaged internal tremulant as "
      "disengaged, windchest index: "
        + std::to_string(windchestI));
    controller->GetInternalTremulant(windchestI)
      ->SetCombinationState(true, wxEmptyString);
  }
  general.Push(restore);
  for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++) {
    GOAssert(
      !controller->GetInternalTremulant(windchestI)->IsEngaged(),
      "A general should disengage the stored internal tremulant, windchest "
      "index: "
        + std::to_string(windchestI));
  }

  // A scope general takes only the engaged tremulants into the scope
  controller->GetInternalTremulant(0)->SetCombinationState(true, wxEmptyString);
  for (unsigned windchestI = 1; windchestI < nWindchests; windchestI++)
    controller->GetInternalTremulant(windchestI)
      ->SetCombinationState(false, wxEmptyString);
  general.Push(scopeStore);
  GOAssert(
    general.GetElementState(elementNs[0]) == BOOL3_TRUE,
    "A scope general should take an engaged internal tremulant into the "
    "scope");
  for (unsigned windchestI = 1; windchestI < nWindchests; windchestI++)
    GOAssert(
      general.GetElementState(elementNs[windchestI]) == BOOL3_DEFAULT,
      "A scope general should leave a disengaged internal tremulant out of "
      "the scope, windchest index: "
        + std::to_string(windchestI));

  // A scoped general does not touch a tremulant that is out of its scope
  controller->GetInternalTremulant(0)->SetCombinationState(
    false, wxEmptyString);
  for (unsigned windchestI = 1; windchestI < nWindchests; windchestI++)
    controller->GetInternalTremulant(windchestI)
      ->SetCombinationState(true, wxEmptyString);
  general.Push(scopedStore);
  GOAssert(
    general.GetElementState(elementNs[0]) == BOOL3_FALSE,
    "A scoped general should refresh an internal tremulant that is in its "
    "scope");
  for (unsigned windchestI = 1; windchestI < nWindchests; windchestI++)
    GOAssert(
      general.GetElementState(elementNs[windchestI]) == BOOL3_DEFAULT,
      "A scoped general should not take an internal tremulant that is out of "
      "its scope, windchest index: "
        + std::to_string(windchestI));
  general.Push(restore);
  for (unsigned windchestI = 1; windchestI < nWindchests; windchestI++)
    GOAssert(
      controller->GetInternalTremulant(windchestI)->IsEngaged(),
      "A general should not touch an internal tremulant that is out of its "
      "scope, windchest index: "
        + std::to_string(windchestI));

  // The divisionals never contain the internal tremulants
  for (unsigned manualN = controller->GetFirstManualIndex();
       manualN <= controller->GetManualAndPedalCount();
       manualN++) {
    GOManual *pManual = controller->GetManual(manualN);

    for (unsigned tremulantI = 0; tremulantI < pManual->GetTremulantCount();
         tremulantI++)
      for (unsigned windchestI = 0; windchestI < nWindchests; windchestI++)
        GOAssert(
          pManual->GetTremulant(tremulantI)
            != controller->GetInternalTremulant(windchestI),
          "A manual should not contain an internal tremulant, manual: "
            + std::to_string(manualN));
  }

  controller->ClearOrganCoreData();
}

void GOTestOrganController::TestEngineTremulantTasks() {
  LoadCoreData(MINIMAL_ODF_PATH);

  const unsigned nTremulants = controller->GetTremulantCount();

  GOAssert(
    nTremulants > controller->GetODFTremulantCount(),
    "The organ should have internal tremulants");

  GOSoundOrganEngine &engine = controller->GetSoundEngine();
  const unsigned nAudioGroups = 1;

  engine.SetNAudioGroups(nAudioGroups);
  engine.SetNAuxThreads(0);
  engine.BuildEngine(
    GOSoundOrganEngine::createDefaultOutputConfigs(nAudioGroups), 128, 96000);
  GOAssert(
    engine.mo_TremulantTasks.size() == nTremulants,
    "The engine should have a tremulant task for every tremulant, the "
    "internal ones included: "
      + std::to_string(nTremulants)
      + ", got: " + std::to_string(engine.mo_TremulantTasks.size()));
  engine.DestroyEngine();
  controller->ClearOrganCoreData();
}

#if defined(GO_USE_MTS_ESP)
void GOTestOrganController::TestTemperamentFollower() {
  // a fake master whose tuning and connection the test changes
  std::array<double, 128> retunings;
  bool hasMaster = false;

  retunings.fill(0);

  auto oSource = std::make_unique<GOTestMtsEspSource>();

  oSource->f_GetRetuning
    = [&retunings](unsigned noteNumber) { return retunings[noteNumber]; };
  oSource->f_HasMaster = [&hasMaster] { return hasMaster; };
  oSource->f_GetScaleName = [] { return wxString(wxT("Meantone")); };

  const GOTemperamentMtsEsp live(std::move(oSource));
  const wxString &label = controller->GetTemperamentLabel()->GetContent();
  const GOTemperament fixed(wxT("Fixed"));
  GOTemperamentFollower &follower = *controller->o_TemperamentFollower;
  // clears the followed temperament however the test ends, before `live` is
  // destroyed
  struct ClearTemperamentOnExit {
    GOTemperamentFollower &r_follower;

    ~ClearTemperamentOnExit() { r_follower.ClearTemperament(); }
  } clearTemperament{follower};

  // a rank with one retuned pipe of note 61, owned by the organ
  auto oRank = std::make_unique<GORank>(*controller);

  // the parent of a rank is its windchest node, here the organ
  oRank->GetPipeConfig().SetParent(&controller->GetRootPipeConfigNode());
  GOSoundingPipe *pPipe
    = new GOSoundingPipe(controller, oRank.get(), 1, 61, 8, 100, 100, true);

  oRank->AddPipe(pPipe);
  controller->AddRank(std::move(oRank));

  controller->SetTemperament(live);
  GOAssert(
    follower.IsFollowing(), "Selecting a live temperament should follow it");
  GOAssert(
    label == wxT("MTS-ESP: ") + _("no master"),
    "The label should show that no master is connected, got: "
      + label.ToStdString());
  controller->SetTemperament(live);
  GOAssert(
    follower.IsFollowing(),
    "Selecting the live temperament again should still follow it");

  // a change of the master reaches the pipe through the timer tick
  retunings[61] = 0.25;
  follower.HandleTimer();
  GOAssert(
    std::abs(pPipe->m_TemperamentOffset - 25) < 1e-3,
    "A changed tuning should be re-applied to the pipes of the organ");

  // a master connecting is shown by the next tick
  hasMaster = true;
  follower.HandleTimer();
  GOAssert(
    label == wxT("MTS-ESP: Meantone"),
    "The label should show the scale of the connected master, got: "
      + label.ToStdString());

  controller->SetTemperament(fixed);
  GOAssert(
    label == wxT("Fixed"),
    "A temperament without a status should show only its title, got: "
      + label.ToStdString());
  GOAssert(
    !follower.IsFollowing(),
    "Selecting a temperament that is not live should stop following");

  // the change detection, the timer's call made directly
  struct CountingListener : public GOTemperamentFollowerListener {
    unsigned nChanges = 0;
    unsigned nStatusChanges = 0;

    void OnTemperamentOffsetsChanged(const GOTemperament &) override {
      ++nChanges;
    }
    void OnTemperamentStatusChanged(const GOTemperament &) override {
      ++nStatusChanges;
    }
  } listener;
  unsigned &nChanges = listener.nChanges;
  unsigned &nStatusChanges = listener.nStatusChanges;
  GOTemperamentFollower counting(*controller->m_timer, listener);
  ClearTemperamentOnExit clearCounting{counting};

  retunings.fill(0);
  hasMaster = false;
  counting.SetTemperament(live);
  counting.HandleTimer();
  GOAssert(nChanges == 0, "An unchanged tuning should not be re-applied");
  retunings[61] = 0.25;
  counting.HandleTimer();
  counting.HandleTimer();
  GOAssert(
    nChanges == 1,
    "A changed tuning should be re-applied once, got: "
      + std::to_string(nChanges));
  GOAssert(
    nStatusChanges == 0,
    "A changed tuning alone should not report a status change");
  // a master connecting with the equal temperament changes no offset
  retunings.fill(0);
  counting.HandleTimer();
  hasMaster = true;
  counting.HandleTimer();
  counting.HandleTimer();
  GOAssert(
    nChanges == 2 && nStatusChanges == 1,
    "A master connecting should report one status change and no tuning "
    "change, got: "
      + std::to_string(nStatusChanges) + " status and "
      + std::to_string(nChanges) + " tuning changes in all");
  // setting the same temperament again does not re-read it, so the change
  // is still reported by the next tick
  retunings[61] = 0.75;
  counting.SetTemperament(live);
  counting.HandleTimer();
  GOAssert(
    nChanges == 3,
    "Setting the same temperament again should not hide a change, got: "
      + std::to_string(nChanges));
  counting.ClearTemperament();
  retunings[61] = 0.5;
  counting.HandleTimer();
  GOAssert(nChanges == 3, "A stopped follower should not re-apply");

  // clearing the organ stops following before the ranks are freed
  controller->SetTemperament(live);
  controller->Clear();
  GOAssert(!follower.IsFollowing(), "Clearing the organ should stop following");
}
#endif // GO_USE_MTS_ESP
