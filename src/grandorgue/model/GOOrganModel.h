/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOORGANMODEL_H
#define GOORGANMODEL_H

#include <memory>
#include <set>
#include <unordered_map>

#include "ptrvector.h"

#include "combinations/control/GOCombinationButtonSet.h"
#include "combinations/control/GOCombinationControllerProxy.h"
#include "combinations/model/GOCombinationDefinition.h"
#include "midi/elements/GOMidiSendProxy.h"
#include "modification/GOModificationProxy.h"
#include "pipe-config/GOPipeConfigListener.h"
#include "pipe-config/GOPipeConfigTreeNode.h"
#include "sound/interfaces/GOSoundSamplerPlayerProxy.h"

#include "GOEventHandlerList.h"

class GOConfig;
class GOConfigReader;
class GODivisionalCoupler;
class GOEnclosure;
class GOGeneralButtonControl;
class GOManual;
class GOPistonControl;
class GORank;
class GOSwitch;
class GOTremulant;
class GOWindchest;

class GOOrganModel : private GOCombinationButtonSet,
                     public GOCombinationControllerProxy,
                     public GOEventHandlerList,
                     public GOSoundSamplerPlayerProxy,
                     public GOMidiSendProxy,
                     public GOPipeConfigListener {
private:
  GOConfig &m_config;

  GOModificationProxy m_ModificationProxy;
  GOCombinationDefinition m_GeneralTemplate;

  wxString m_OrganName;
  bool m_DivisionalsStoreIntermanualCouplers;
  bool m_DivisionalsStoreIntramanualCouplers;
  bool m_DivisionalsStoreTremulants;
  bool m_GeneralsStoreDivisionalCouplers;
  bool m_CombinationsStoreNonDisplayedDrawstops;

  GOPipeConfigTreeNode m_RootPipeConfigNode;

  /** One entry per windchest, populated by AddWindchest(): maps a windchest's
   * own GOPipeConfigNode to its windchest number. Membership in this map is
   * the only test CollectWindchestsForNode() uses for "is this node a
   * windchest's own config node", not tree depth. */
  std::unordered_map<const GOPipeConfigNode *, unsigned>
    m_WindchestNByPipeConfig;

  bool m_OrganModelModified;

  /**
   * Walks across all manuals with divisional coupler engaged and returns the
   *   set of manuals where the divisional with the same number should be pushed
   * @param startManual the first manual index where a divisional is pushed
   * @param manualSet the resulting set of manuals. It always contains
   *   startManual
   */
  void FillCoupledManualsForDivisional(
    unsigned startManual, std::set<unsigned> &manualSet) const;

protected:
  ptr_vector<GOWindchest> m_windchests;
  ptr_vector<GOManual> m_manuals;
  ptr_vector<GOEnclosure> m_enclosures;
  ptr_vector<GOSwitch> m_switches;
  ptr_vector<GOTremulant> m_tremulants;
  ptr_vector<GORank> m_ranks;
  ptr_vector<GOPistonControl> m_pistons;
  ptr_vector<GODivisionalCoupler> m_DivisionalCoupler;
  ptr_vector<GOGeneralButtonControl> m_generals;
  unsigned m_FirstManual;
  unsigned m_ODFManualCount;
  unsigned m_ODFRankCount;
  unsigned m_ODFEnclosureCount;
  unsigned m_ODFTremulantCount;

  /**
   * Undoes LoadCmbButtons(): deletes the generals and clears the general
   * template. The owned elements unregister themselves in their destructors,
   * so it must be called while the registries are not frozen.
   */
  void CleanupCmbButtons();

  /**
   * Undoes Load(): deletes the divisional couplers, pistons, ranks,
   * tremulants, switches, enclosures, manuals and windchests in the reverse
   * order of their loading. The owned elements unregister themselves in their
   * destructors, so it must be called while the registries are not frozen.
   * The windchests and enclosures added later by AddWindchest() and
   * AddEnclosure() must be removed by RemoveWindchest() and RemoveEnclosure()
   * before.
   */
  void Cleanup();

  /**
   * Update all generals buttons light.
   * @param buttonToLight - the button that should be lighted on. All other
   *   divisionals are lighted off
   * @param manualIndexOnlyFor - if >= 0 change lighting of this manual only
   */
  void UpdateAllButtonsLight(
    GOButtonControl *buttonToLight, int manualIndexOnlyFor) override;

public:
  GOOrganModel(GOConfig &config);
  virtual ~GOOrganModel();

  void Load(GOConfigReader &cfg);

  /**
   * Called after Load() and InitCmbTemplates();
   * Init general and divisional templates
   * Load generals and divisionals from ODF/cmb
   */
  void LoadCmbButtons(GOConfigReader &cfg);

  const GOConfig &GetConfig() const { return m_config; }
  GOConfig &GetConfig() { return m_config; }

  const wxString &GetOrganName() const { return m_OrganName; }

  unsigned GetRecorderElementID(const wxString &name);

  const GOCombinationDefinition &GetGeneralTemplate() const {
    return m_GeneralTemplate;
  }

  /* combinations properties */
  bool DivisionalsStoreIntermanualCouplers() const {
    return m_DivisionalsStoreIntermanualCouplers;
  }

  bool DivisionalsStoreIntramanualCouplers() const {
    return m_DivisionalsStoreIntramanualCouplers;
  }

  bool DivisionalsStoreTremulants() const {
    return m_DivisionalsStoreTremulants;
  }

  bool CombinationsStoreNonDisplayedDrawstops() const {
    return m_CombinationsStoreNonDisplayedDrawstops;
  }

  bool GeneralsStoreDivisionalCouplers() const {
    return m_GeneralsStoreDivisionalCouplers;
  }

  GOPipeConfigNode &GetRootPipeConfigNode() { return m_RootPipeConfigNode; }

  bool IsOrganModelModified() const { return m_OrganModelModified; }
  void SetOrganModelModified(bool modified);
  void NotifyPipeConfigModified() override { SetOrganModelModified(true); }
  void ResetOrganModelModified() { SetOrganModelModified(false); }

  /**
   * Saves the organ settings. The base implementation saves nothing:
   * GOOrganModel alone has no file to save to. GOOrganController overrides it
   * @return whether the settings have been saved
   */
  virtual bool SaveOrganSettings() { return false; }

  /**
   * Adds a listener of the modified state of the organ model
   * @param pListener the listener to add, not null. It must be removed with
   *   RemoveModelModificationListener() before it is destroyed
   */
  void AddModelModificationListener(GOModificationListener *pListener) {
    m_ModificationProxy.AddModificationListener(pListener);
  }

  /**
   * Removes a listener added by AddModelModificationListener()
   * @param pListener the listener to remove
   */
  void RemoveModelModificationListener(GOModificationListener *pListener) {
    m_ModificationProxy.RemoveModificationListener(pListener);
  }

  void UpdateTremulant(GOTremulant *tremulant);
  void UpdateVolume();

  const ptr_vector<GOWindchest> &GetWindchests() const { return m_windchests; }
  unsigned GetWindchestCount() const { return m_windchests.size(); }
  /**
   * Takes the ownership of the windchest and registers it in the model.
   * @return the one-based number of the windchest
   */
  unsigned AddWindchest(std::unique_ptr<GOWindchest> &&oWindchest);
  /**
   * Deletes the windchest added by AddWindchest(). The mirror of
   * AddWindchest(): the windchest must be the last added one (an assertion
   * failure in Debug; ignored in Release if it is not the last one).
   * @param pWindchest the windchest to remove
   */
  void RemoveWindchest(GOWindchest *pWindchest);
  // Returns the windchest by it's index starting with 0
  GOWindchest *GetWindchest(unsigned index) { return m_windchests[index]; }

  const ptr_vector<GOEnclosure> &GetEnclosures() const { return m_enclosures; }
  GOEnclosure *GetEnclosureElement(unsigned index);
  unsigned GetEnclosureCount();

  /** @return the number of enclosures declared in the ODF only; excludes the
   * internal enclosures added later via AddEnclosure(). Use it for validating
   * enclosure references that come from the ODF */
  unsigned GetODFEnclosureCount() const { return m_ODFEnclosureCount; }
  /**
   * Takes the ownership of the enclosure and registers it in the model.
   * @return the zero-based index of the enclosure
   */
  unsigned AddEnclosure(std::unique_ptr<GOEnclosure> &&oEnclosure);
  /**
   * Deletes the enclosure added by AddEnclosure(). The mirror of
   * AddEnclosure(): the enclosure must be the last added one (an assertion
   * failure in Debug; ignored in Release if it is not the last one).
   * @param pEnclosure the enclosure to remove
   */
  void RemoveEnclosure(GOEnclosure *pEnclosure);

  unsigned GetSwitchCount() const { return m_switches.size(); }
  GOSwitch *GetSwitch(unsigned index) { return m_switches[index]; }
  /**
   * Find a switch by it's name
   * @param name - the name of switch to find
   * @return the switch index or -1 if the tremulant is not found
   */
  int FindSwitchByName(const wxString &name) const;

  unsigned GetTremulantCount() const { return m_tremulants.size(); }

  /** @return the number of tremulants declared in the ODF only; excludes the
   * internal tremulants added later via AddTremulant(). Use it for validating
   * tremulant references that come from the ODF */
  unsigned GetODFTremulantCount() const { return m_ODFTremulantCount; }
  GOTremulant *GetTremulant(unsigned index) { return m_tremulants[index]; }
  const GOTremulant *GetTremulant(unsigned index) const {
    return m_tremulants[index];
  }
  /**
   * Takes the ownership of the tremulant and registers it in the model.
   * @return the zero-based index of the tremulant
   */
  unsigned AddTremulant(std::unique_ptr<GOTremulant> &&oTremulant);
  /**
   * Deletes the tremulant added by AddTremulant(). The mirror of
   * AddTremulant(): the tremulant must be the last added one (an assertion
   * failure in Debug; ignored in Release if it is not the last one).
   * @param pTremulant the tremulant to remove
   */
  void RemoveTremulant(GOTremulant *pTremulant);
  /**
   * Find a tremulant by it's name
   * @param name - the name of tremulant to find
   * @return the tremulant index or -1 if the tremulant is not found
   */
  int FindTremulantByName(const wxString &name) const;

  unsigned GetManualAndPedalCount();
  unsigned GetODFManualCount();
  unsigned GetFirstManualIndex();
  GOManual *GetManual(unsigned index);

  /** @return the number of ranks declared in the ODF [Ranks] section only;
   * excludes ranks added later via AddRank(), such as inline stop ranks and
   * the metronome rank */
  unsigned GetODFRankCount() const { return m_ODFRankCount; }

  /** @return the total number of ranks, including ODF ranks and ranks added
   * later via AddRank() */
  unsigned GetRankCount() const { return m_ranks.size(); }

  const GORank *GetRank(unsigned index) const { return m_ranks[index]; }
  GORank *GetRank(unsigned index) { return m_ranks[index]; }
  /** Takes the ownership of the rank and registers it in the model. */
  void AddRank(std::unique_ptr<GORank> &&oRank);
  /**
   * Deletes the rank added by AddRank(). The mirror of AddRank(): the rank
   * must be the last added one (an assertion failure in Debug; ignored in
   * Release if it is not the last one).
   * @param pRank the rank to remove
   */
  void RemoveRank(GORank *pRank);

  /**
   * Scans every sounding pipe of every rank and collects the distinct
   * (windchestN, audioGroupId) pairs actually used - the pairs the sound
   * engine needs a GOSoundWindchestGroupTask for.
   * @return the distinct (windchestN, audioGroupId) pairs used by the
   *   organ's pipes
   */
  std::set<std::pair<unsigned, unsigned>> GetUsedWindchestGroupPairs() const;

  /**
   * Verifies, in Debug builds, that a pipe on windchestN is already routable
   * to audioGroupId - i.e. that whoever is about to change a pipe's audio
   * group ran the necessary pre-scan (GOOrganController::
   * EnsureSoundRoutingFor()) first. The base implementation is a no-op:
   * GOOrganModel alone has no engine to check against, so it trusts the
   * caller. GOOrganController overrides it once an engine exists.
   * @param windchestN the pipe's windchest
   * @param audioGroupId the audio group the pipe is about to be assigned to
   */
  virtual void AssertSoundRoutingFor(
    unsigned windchestN, unsigned audioGroupId) const {}

  /**
   * Makes every pair in pairs routable, suspending and resuming the organ
   * exactly once if (and only if) any pair was actually missing. Callers
   * must run this before changing any pipe's audio group to one of these
   * pairs - GOSoundingPipe::UpdateAudioGroup() only asserts routability, it
   * does not establish it. The base implementation is a no-op: GOOrganModel
   * alone has no engine to route with. GOOrganController overrides it once
   * an engine exists.
   * @param pairs the (windchestN, audioGroupId) pairs that must be routable
   *   afterwards; windchestN first, audioGroupId second
   */
  virtual void EnsureSoundRoutingFor(
    const std::set<std::pair<unsigned, unsigned>> &pairs) {}

  /**
   * Finds every windchest reached by node: node itself if it is the organ
   * root (every windchest), otherwise the single windchest owning the
   * nearest GOPipeConfigNode ancestor (including node itself) found in
   * m_WindchestNByPipeConfig.
   * @param node the tree node about to have its audio group reassigned
   * @param outWindchests windchest numbers reached by node are inserted here
   */
  void CollectWindchestsForNode(
    const GOPipeConfigNode &node, std::set<unsigned> &outWindchests) const;

  /**
   * Re-renders the wave forms of the given tremulants from their current
   * parameters and installs them in the running sound engine. Call it after
   * changing the parameters. The base implementation is a no-op: GOOrganModel
   * alone has no engine. GOOrganController overrides it.
   * @param tremulantIndices the indexes of the changed tremulants in the organ
   *   model
   */
  virtual void RebuildTremulantWaveForms(
    const std::set<unsigned> &tremulantIndices) {}

  unsigned GetNumberOfReversiblePistons();
  GOPistonControl *GetPiston(unsigned index);

  unsigned GetDivisionalCouplerCount() const {
    return m_DivisionalCoupler.size();
  }
  GODivisionalCoupler *GetDivisionalCoupler(unsigned index) {
    return m_DivisionalCoupler[index];
  }

  /**
   * Walks recursively across all manuals with divisional coupler engaged and
   *   returns a set of manuals where the divisional with the same number should
   *   be pushed
   * @param startManual the first manual index where a divisional is pushed
   * @return the resulting set of manuals. It always contains startManual
   */
  std::set<unsigned> GetCoupledManualsForDivisional(unsigned startManual) const;

  /**
   * Find a divisional coupler by it's name
   * @param name - the name of the divisional coupler to find
   * @return the divisional coupler index or -1 if the coupler is not found
   */
  int FindDivisionalCouplerByName(const wxString &name) const;

  unsigned GetGeneralCount();
  GOGeneralButtonControl *GetGeneral(unsigned index);

  unsigned GetStopCount();
  unsigned GetCouplerCount();
  unsigned GetODFCouplerCount();
};

#endif
