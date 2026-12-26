/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOOrganModel.h"

#include <cassert>
#include <ranges>

#include <wx/intl.h>

#include "combinations/control/GOGeneralButtonControl.h"
#include "config/GOConfig.h"
#include "config/GOConfigReader.h"
#include "control/GOPistonControl.h"
#include "midi/objects/GOMidiObjectContext.h"
#include "modification/GOModificationListener.h"

#include "go_clear_in_reverse.h"

#include "GODivisionalCoupler.h"
#include "GOEnclosure.h"
#include "GOManual.h"
#include "GORank.h"
#include "GOReferencingObject.h"
#include "GOSoundingPipe.h"
#include "GOSwitch.h"
#include "GOTremulant.h"
#include "GOWindchest.h"

static const GOMidiObjectContext MIDI_CONTEXT_ENCLOSURES(
  wxT("enclosures"), _("enclosures"));
static const GOMidiObjectContext MIDI_CONTEXT_GENERALS(
  wxT("generals"), _("generals"));
static const GOMidiObjectContext MIDI_CONTEXT_MANUALS(
  wxT("manuals"), _("manuals"));
static const GOMidiObjectContext MIDI_CONTEXT_RANKS(wxT("ranks"), _("ranks"));
static const GOMidiObjectContext MIDI_CONTEXT_SWITCHES(
  wxT("switches"), _("switches"));
static const GOMidiObjectContext MIDI_CONTEXT_TREMULANTS(
  wxT("tremulants"), _("tremulants"));
static const wxString WX_OBJ_NUM_FMT = wxT("%03u");

GOOrganModel::GOOrganModel(GOConfig &config)
  : m_config(config),
    m_GeneralTemplate(*this),
    m_DivisionalsStoreIntermanualCouplers(false),
    m_DivisionalsStoreIntramanualCouplers(false),
    m_DivisionalsStoreTremulants(false),
    m_GeneralsStoreDivisionalCouplers(false),
    m_CombinationsStoreNonDisplayedDrawstops(false),
    m_RootPipeConfigNode(nullptr, this, nullptr),
    m_OrganModelModified(false),
    m_FirstManual(0),
    m_ODFManualCount(0),
    m_ODFRankCount(0),
    m_ODFEnclosureCount(0),
    m_ODFTremulantCount(0) {
  RegisterCombinationButtonSet(this);
}

GOOrganModel::~GOOrganModel() {}

unsigned GOOrganModel::GetRecorderElementID(const wxString &name) {
  return m_config.GetMidiMap().EnsureRecorderElementName(name);
}

static const wxString WX_ORGAN = wxT("Organ");

static void set_name_for_context(GOMidiObject *pObj, unsigned n) {
  pObj->SetHardName(wxString::Format(WX_OBJ_NUM_FMT, n));
}

void GOOrganModel::Load(GOConfigReader &cfg) {
  m_OrganName = cfg.ReadStringTrim(ODFSetting, WX_ORGAN, wxT("ChurchName"));
  m_DivisionalsStoreIntermanualCouplers = cfg.ReadBoolean(
    ODFSetting, WX_ORGAN, wxT("DivisionalsStoreIntermanualCouplers"));
  m_DivisionalsStoreIntramanualCouplers = cfg.ReadBoolean(
    ODFSetting, WX_ORGAN, wxT("DivisionalsStoreIntramanualCouplers"));
  m_DivisionalsStoreTremulants
    = cfg.ReadBoolean(ODFSetting, WX_ORGAN, wxT("DivisionalsStoreTremulants"));
  m_GeneralsStoreDivisionalCouplers = cfg.ReadBoolean(
    ODFSetting, WX_ORGAN, wxT("GeneralsStoreDivisionalCouplers"));
  m_CombinationsStoreNonDisplayedDrawstops = cfg.ReadBoolean(
    ODFSetting, WX_ORGAN, wxT("CombinationsStoreNonDisplayedDrawstops"), false);

  unsigned NumberOfWindchestGroups = cfg.ReadInteger(
    ODFSetting, WX_ORGAN, wxT("NumberOfWindchestGroups"), 1, 999);

  m_RootPipeConfigNode.Load(cfg, WX_ORGAN, wxEmptyString);
  m_WindchestNByPipeConfig.clear();
  m_windchests.resize(0);
  for (unsigned i = 0; i < NumberOfWindchestGroups; i++)
    AddWindchest(std::make_unique<GOWindchest>(*this));

  m_ODFManualCount
    = cfg.ReadInteger(ODFSetting, WX_ORGAN, wxT("NumberOfManuals"), 1, 16) + 1;
  m_FirstManual
    = cfg.ReadBoolean(ODFSetting, WX_ORGAN, wxT("HasPedals")) ? 0 : 1;

  m_manuals.resize(0);
  m_manuals.resize(m_FirstManual); // Add empty slot for pedal, if necessary
  for (unsigned int i = m_FirstManual; i < m_ODFManualCount; i++)
    m_manuals.push_back(new GOManual(*this, i, &MIDI_CONTEXT_MANUALS));

  for (unsigned i = m_ODFManualCount, l = i + 4; i < l; i++)
    m_manuals.push_back(new GOManual(*this, i, &MIDI_CONTEXT_MANUALS));

  m_ODFEnclosureCount
    = cfg.ReadInteger(ODFSetting, WX_ORGAN, wxT("NumberOfEnclosures"), 0, 999);

  m_enclosures.resize(0);
  for (unsigned i = 0; i < m_ODFEnclosureCount; i++) {
    // owned by the unique_ptr until it is pushed: if Load() throws, the
    // half-loaded enclosure is deleted
    std::unique_ptr<GOEnclosure> oEnclosure
      = std::make_unique<GOEnclosure>(*this);
    unsigned num = i + 1;

    oEnclosure->SetContext(&MIDI_CONTEXT_ENCLOSURES);
    set_name_for_context(oEnclosure.get(), num);
    oEnclosure->Load(cfg, wxString::Format(wxT("Enclosure%03u"), i + 1));
    m_enclosures.push_back(std::move(oEnclosure));
  }

  // Switches must be loaded before manuals because manuals reference to
  // switches
  unsigned NumberOfSwitches
    = cfg.ReadInteger(ODFSetting, WX_ORGAN, wxT("NumberOfSwitches"), 0, 999, 0);
  m_switches.resize(0);
  for (unsigned i = 0; i < NumberOfSwitches; i++) {
    std::unique_ptr<GOSwitch> oSwitch = std::make_unique<GOSwitch>(*this);
    unsigned num = i + 1;

    set_name_for_context(oSwitch.get(), num);
    oSwitch->Load(cfg, wxString::Format(wxT("Switch%03d"), num));
    m_switches.push_back(std::move(oSwitch));
  }

  m_ODFTremulantCount
    = cfg.ReadInteger(ODFSetting, WX_ORGAN, wxT("NumberOfTremulants"), 0, 999);
  for (unsigned i = 0; i < m_ODFTremulantCount; i++) {
    std::unique_ptr<GOTremulant> oTremulant
      = std::make_unique<GOTremulant>(*this);
    unsigned num = i + 1;

    oTremulant->SetContext(&MIDI_CONTEXT_TREMULANTS);
    set_name_for_context(oTremulant.get(), num);
    oTremulant->Load(cfg, wxString::Format(wxT("Tremulant%03u"), num));
    AddTremulant(std::move(oTremulant));
  }

  for (unsigned i = 0; i < NumberOfWindchestGroups; i++)
    m_windchests[i]->Load(
      cfg, wxString::Format(wxT("WindchestGroup%03d"), i + 1), i);

  m_ODFRankCount = cfg.ReadInteger(
    ODFSetting, WX_ORGAN, wxT("NumberOfRanks"), 0, 999, false);
  for (unsigned i = 0; i < m_ODFRankCount; i++) {
    std::unique_ptr<GORank> oRank = std::make_unique<GORank>(*this);
    unsigned num = i + 1;

    oRank->SetContext(&MIDI_CONTEXT_RANKS);
    set_name_for_context(oRank.get(), num);
    oRank->Load(cfg, wxString::Format(wxT("Rank%03d"), num), -1);
    m_ranks.push_back(std::move(oRank));
  }

  // Switches must be loaded before manuals because manuals reference to
  // switches
  for (unsigned int i = m_FirstManual; i < m_ODFManualCount; i++)
    m_manuals[i]->Load(cfg, wxString::Format(wxT("Manual%03d"), i));

  unsigned min_key = 0xff, max_key = 0;
  for (unsigned i = GetFirstManualIndex(); i < GetODFManualCount(); i++) {
    GOManual *manual = GetManual(i);
    if ((unsigned)manual->GetFirstLogicalKeyMIDINoteNumber() < min_key)
      min_key = manual->GetFirstLogicalKeyMIDINoteNumber();
    if (
      manual->GetFirstLogicalKeyMIDINoteNumber() + manual->GetLogicalKeyCount()
      > max_key)
      max_key = manual->GetFirstLogicalKeyMIDINoteNumber()
        + manual->GetLogicalKeyCount();
  }
  for (unsigned i = GetODFManualCount(); i <= GetManualAndPedalCount(); i++)
    GetManual(i)->Init(
      cfg,
      wxString::Format(wxT("SetterFloating%03d"), i - GetODFManualCount() + 1),
      min_key,
      max_key - min_key);

  unsigned NumberOfReversiblePistons = cfg.ReadInteger(
    ODFSetting, WX_ORGAN, wxT("NumberOfReversiblePistons"), 0, 32);
  m_pistons.resize(0);
  for (unsigned i = 0; i < NumberOfReversiblePistons; i++) {
    m_pistons.push_back(new GOPistonControl(*this));
    m_pistons[i]->Load(
      cfg, wxString::Format(wxT("ReversiblePiston%03d"), i + 1));
  }

  unsigned NumberOfDivisionalCouplers = cfg.ReadInteger(
    ODFSetting, WX_ORGAN, wxT("NumberOfDivisionalCouplers"), 0, 8);
  m_DivisionalCoupler.resize(0);
  for (unsigned i = 0; i < NumberOfDivisionalCouplers; i++) {
    m_DivisionalCoupler.push_back(new GODivisionalCoupler(*this));
    m_DivisionalCoupler[i]->Load(
      cfg, wxString::Format(wxT("DivisionalCoupler%03d"), i + 1));
  }

  for (unsigned i = 0; i < m_enclosures.size(); i++)
    m_enclosures[i]->SetElementId(
      GetRecorderElementID(wxString::Format(wxT("E%d"), i)));

  for (unsigned i = 0; i < m_switches.size(); i++) {
    GOSwitch *pSwitch = m_switches[i];
    int switchManualIdx = pSwitch->GetAssociatedManualN();
    const GOMidiObjectContext *pSwitchContext = switchManualIdx >= 0
      ? m_manuals[switchManualIdx]->GetSwitchesContext()
      : nullptr;
    unsigned num
      = switchManualIdx >= 0 ? pSwitch->GetIndexInManual() + 1 : i + 1;

    pSwitch->SetContext(pSwitchContext);
    set_name_for_context(pSwitch, num);
    pSwitch->SetElementId(
      GetRecorderElementID(wxString::Format(wxT("S%d"), i)));
  }

  for (unsigned i = 0; i < m_tremulants.size(); i++)
    m_tremulants[i]->SetElementId(
      GetRecorderElementID(wxString::Format(wxT("T%d"), i)));

  // ResolveReferences is the only reader of the referencing objects during
  // the loading, so it is enough to freeze only this registry here
  SetReferencingObjectsFrozen(true);
  for (GOReferencingObject *pObj : GetReferencingObjects())
    pObj->ResolveReferences();
}

void GOOrganModel::LoadCmbButtons(GOConfigReader &cfg) {
  // Generals
  unsigned NumberOfGenerals
    = cfg.ReadInteger(ODFSetting, WX_ORGAN, wxT("NumberOfGenerals"), 0, 99);

  m_GeneralTemplate.InitGeneral();
  m_generals.resize(0);
  for (unsigned i = 0; i < NumberOfGenerals; i++) {
    std::unique_ptr<GOGeneralButtonControl> oGeneral
      = std::make_unique<GOGeneralButtonControl>(*this, false);

    oGeneral->SetContext(&MIDI_CONTEXT_GENERALS);
    oGeneral->Load(cfg, wxString::Format(wxT("General%03d"), i + 1));
    m_generals.push_back(std::move(oGeneral));
  }

  // Divisionals
  for (unsigned i = m_FirstManual; i < m_manuals.size(); i++)
    m_manuals[i]->LoadDivisionals(cfg);
}

void GOOrganModel::CleanupCmbButtons() {
  go_clear_in_reverse(m_generals);
  // the template refers to the controls that are deleted by Cleanup()
  m_GeneralTemplate.Clear();
}

void GOOrganModel::Cleanup() {
  go_clear_in_reverse(m_DivisionalCoupler);
  go_clear_in_reverse(m_pistons);
  go_clear_in_reverse(m_ranks);
  go_clear_in_reverse(m_tremulants);
  go_clear_in_reverse(m_switches);
  go_clear_in_reverse(m_enclosures);
  go_clear_in_reverse(m_manuals);
  // The pipe config nodes of the ranks are children of the nodes of the
  // windchests, but the destructors of the nodes detach each other in any
  // order
  go_clear_in_reverse(m_windchests);
  m_WindchestNByPipeConfig.clear();
  assert(m_RootPipeConfigNode.GetChildCount() == 0);
}

void GOOrganModel::SetOrganModelModified(bool modified) {
  const bool isChanged = modified != m_OrganModelModified;

  m_OrganModelModified = modified;
  if (modified || isChanged)
    m_ModificationProxy.OnIsModifiedChanged(modified);
}

void GOOrganModel::UpdateTremulant(GOTremulant *tremulant) {
  for (unsigned i = 0; i < m_windchests.size(); i++)
    m_windchests[i]->UpdateTremulant(tremulant);
}

void GOOrganModel::UpdateVolume() {
  for (unsigned i = 0; i < m_windchests.size(); i++)
    m_windchests[i]->UpdateVolume();
}

unsigned GOOrganModel::AddWindchest(std::unique_ptr<GOWindchest> &&oWindchest) {
  GOWindchest *pWindchest = oWindchest.get();

  m_windchests.push_back(std::move(oWindchest));

  const unsigned windchestN = m_windchests.size();

  m_WindchestNByPipeConfig[&pWindchest->GetPipeConfig()] = windchestN;
  return windchestN;
}

void GOOrganModel::RemoveWindchest(GOWindchest *pWindchest) {
  const unsigned nWindchests = m_windchests.size();
  const bool isLast
    = nWindchests && m_windchests[nWindchests - 1] == pWindchest;

  assert(isLast);
  if (isLast) {
    m_WindchestNByPipeConfig.erase(&pWindchest->GetPipeConfig());
    m_windchests.pop_back();
  }
}

unsigned GOOrganModel::GetManualAndPedalCount() {
  if (!m_manuals.size())
    return 0;
  return m_manuals.size() - 1;
}

unsigned GOOrganModel::GetODFManualCount() { return m_ODFManualCount; }

unsigned GOOrganModel::GetFirstManualIndex() { return m_FirstManual; }

GOManual *GOOrganModel::GetManual(unsigned index) { return m_manuals[index]; }

unsigned GOOrganModel::GetStopCount() {
  unsigned cnt = 0;
  for (unsigned i = m_FirstManual; i < m_manuals.size(); i++)
    cnt += m_manuals[i]->GetStopCount();
  return cnt;
}

unsigned GOOrganModel::GetCouplerCount() {
  unsigned cnt = 0;
  for (unsigned i = m_FirstManual; i < m_manuals.size(); i++)
    cnt += m_manuals[i]->GetCouplerCount();
  return cnt;
}

unsigned GOOrganModel::GetODFCouplerCount() {
  unsigned cnt = 0;
  for (unsigned i = m_FirstManual; i < m_manuals.size(); i++)
    cnt += m_manuals[i]->GetODFCouplerCount();
  return cnt;
}

GOEnclosure *GOOrganModel::GetEnclosureElement(unsigned index) {
  return m_enclosures[index];
}

unsigned GOOrganModel::GetEnclosureCount() { return m_enclosures.size(); }

unsigned GOOrganModel::AddEnclosure(std::unique_ptr<GOEnclosure> &&oEnclosure) {
  m_enclosures.push_back(std::move(oEnclosure));
  return m_enclosures.size() - 1;
}

void GOOrganModel::RemoveEnclosure(GOEnclosure *pEnclosure) {
  const unsigned nEnclosures = m_enclosures.size();
  const bool isLast
    = nEnclosures && m_enclosures[nEnclosures - 1] == pEnclosure;

  assert(isLast);
  if (isLast)
    m_enclosures.pop_back();
}

int GOOrganModel::FindSwitchByName(const wxString &name) const {
  int resIndex = -1;

  for (unsigned l = m_switches.size(), i = 0; i < l; i++)
    if (m_switches[i]->GetName() == name) {
      resIndex = i;
      break;
    }
  return resIndex;
}

int GOOrganModel::FindTremulantByName(const wxString &name) const {
  int resIndex = -1;

  for (unsigned l = m_tremulants.size(), i = 0; i < l; i++)
    if (m_tremulants[i]->GetName() == name) {
      resIndex = i;
      break;
    }
  return resIndex;
}

unsigned GOOrganModel::AddTremulant(std::unique_ptr<GOTremulant> &&oTremulant) {
  m_tremulants.push_back(std::move(oTremulant));
  return m_tremulants.size() - 1;
}

void GOOrganModel::RemoveTremulant(GOTremulant *pTremulant) {
  const unsigned nTremulants = m_tremulants.size();
  const bool isLast
    = nTremulants && m_tremulants[nTremulants - 1] == pTremulant;

  assert(isLast);
  if (isLast)
    m_tremulants.pop_back();
}

void GOOrganModel::AddRank(std::unique_ptr<GORank> &&oRank) {
  oRank->SetContext(&MIDI_CONTEXT_RANKS);
  m_ranks.push_back(std::move(oRank));
}

void GOOrganModel::RemoveRank(GORank *pRank) {
  const unsigned nRanks = m_ranks.size();
  const bool isLast = nRanks && m_ranks[nRanks - 1] == pRank;

  assert(isLast);
  if (isLast)
    m_ranks.pop_back();
}

std::set<std::pair<unsigned, unsigned>> GOOrganModel::
  GetUsedWindchestGroupPairs() const {
  std::set<std::pair<unsigned, unsigned>> pairs;

  for (unsigned n = GetRankCount(), rankI = 0; rankI < n; rankI++) {
    const GORank *pRank = GetRank(rankI);

    for (unsigned m = pRank->GetPipeCount(), pipeI = 0; pipeI < m; pipeI++) {
      const GOSoundingPipe *pPipe
        = dynamic_cast<const GOSoundingPipe *>(pRank->GetPipe(pipeI));

      if (pPipe)
        pairs.insert(
          {pPipe->GetWindchestN(), pPipe->GetEffectiveAudioGroupId()});
    }
  }

  return pairs;
}

void GOOrganModel::CollectWindchestsForNode(
  const GOPipeConfigNode &node, std::set<unsigned> &outWindchests) const {
  const bool isWholeOrgan = &node == &m_RootPipeConfigNode;

  if (isWholeOrgan) {
    // selecting the organ root itself reassigns every windchest at once
    const auto allWindchestNs
      = std::views::iota(1u, static_cast<unsigned>(m_windchests.size()) + 1);

    outWindchests.insert(allWindchestNs.begin(), allWindchestNs.end());
  } else {
    unsigned windchestN = 0;

    for (const GOPipeConfigNode *p = &node; p && !windchestN;
         p = p->GetParent()) {
      const auto it = m_WindchestNByPipeConfig.find(p);

      if (it != m_WindchestNByPipeConfig.end())
        windchestN = it->second;
    }
    assert(windchestN); // a valid non-root node always has a windchest ancestor
    outWindchests.insert(windchestN);
  }
}

unsigned GOOrganModel::GetNumberOfReversiblePistons() {
  return m_pistons.size();
}

GOPistonControl *GOOrganModel::GetPiston(unsigned index) {
  return m_pistons[index];
}

int GOOrganModel::FindDivisionalCouplerByName(const wxString &name) const {
  int resIndex = -1;

  for (unsigned l = m_DivisionalCoupler.size(), i = 0; i < l; i++)
    if (m_DivisionalCoupler[i]->GetName() == name) {
      resIndex = i;
      break;
    }
  return resIndex;
}

unsigned GOOrganModel::GetGeneralCount() { return m_generals.size(); }

GOGeneralButtonControl *GOOrganModel::GetGeneral(unsigned index) {
  return m_generals[index];
}

void GOOrganModel::FillCoupledManualsForDivisional(
  unsigned startManual, std::set<unsigned> &manualSet) const {
  // protection against infinite recursion
  if (manualSet.insert(startManual).second) {
    // walk on the couplers
    for (const GODivisionalCoupler *coupler : m_DivisionalCoupler)
      for (auto otherManual : coupler->GetCoupledManuals(startManual))
        FillCoupledManualsForDivisional(otherManual, manualSet);
  }
}

std::set<unsigned> GOOrganModel::GetCoupledManualsForDivisional(
  unsigned startManual) const {
  std::set<unsigned> res;

  FillCoupledManualsForDivisional(startManual, res);
  return res;
}

void GOOrganModel::UpdateAllButtonsLight(
  GOButtonControl *buttonToLight, int manualIndexOnlyFor) {
  if (manualIndexOnlyFor < 0)
    for (GOGeneralButtonControl *pGeneral : m_generals)
      updateOneButtonLight(pGeneral, buttonToLight);
}
