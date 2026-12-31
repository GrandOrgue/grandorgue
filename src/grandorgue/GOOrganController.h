/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOORGANCONTROLLER_H
#define GOORGANCONTROLLER_H

#include <memory>
#include <set>
#include <utility>
#include <vector>

#include <wx/filefn.h>
#include <wx/string.h>

#include "ptrvector.h"

#include "config/GOConfig.h"
#include "control/GOEventDistributor.h"
#include "control/GOLabelControl.h"
#include "loader/GOFileStore.h"
#include "loader/GOLoadedOrganInfo.h"
#include "loader/GOProgressMonitor.h"
#include "model/GOOrganModel.h"
#include "modification/GOModificationProxy.h"

#include "sound/GOSoundOrganEngine.h"
#include "temperaments/GOTemperamentFollowerListener.h"

#include "GOMemoryPool.h"
#include "GOOrgan.h"
#include "GOVirtualCouplerController.h"

class GOArchive;
class GOAudioRecorder;
class GOButtonControl;
class GOCache;
class GOConfigWriter;
class GODialogSizeSet;
class GODivisionalSetter;
class GOElementCreator;
class GOEnclosure;
class GOGuiOrgan;
class GOMidiEvent;
class GOMidiPlayer;
class GOMidiRecorder;
class GOMidiSystem;
class GOSetter;
class GOSoundProvider;
class GOSoundRecorderTask;
class GOSoundSystem;
class GOTemperament;
class GOTemperamentFollower;
class GOTimer;
class GOTremulant;
typedef struct _GOHashType GOHashType;

class GOOrganController : public GOEventDistributor,
                          public GOOrganModel,
                          public GOModificationProxy,
                          public GOTemperamentFollowerListener {
  // Exercises LoadOrganCoreData()/LoadObjects()/SaveOrganCoreData()/
  // ClearObjects()/ClearOrganCoreData() directly, bypassing Load()'s
  // unconditional call to LoadObjects() (which needs a live GUI display for
  // its error path).
  friend class GOTestOrganController;

private:
  GOConfig &m_config;
  GOOrgan m_ConfiguredOrgan;
  GOLoadedOrganInfo m_LoadedOrganInfo;
  GOFileStore m_FileStore;
  bool m_Cacheable;
  bool m_IsOrganCoreDataLoaded;
  bool m_IsObjectsLoaded;
  GOSetter *m_setter;
  GODivisionalSetter *m_DivisionalSetter;
  GOAudioRecorder *m_AudioRecorder;
  GOMidiPlayer *m_MidiPlayer;
  GOMidiRecorder *m_MidiRecorder;
  GOTimer *m_timer;
  GOButtonControl *p_OnStateButton;
  wxString m_Temperament;

  /**
   * Follows the selected temperament while it is live and reports the changes
   * of its offsets and status back to this controller, which re-applies it to
   * the ranks and updates the temperament label
   */
  std::unique_ptr<GOTemperamentFollower> o_TemperamentFollower;

  float m_CurrentPitch; // organ pitch
  bool m_OrganModified; // always m_IsOrganModified >= IsModelModified()

  wxString m_ChurchAddress;
  wxString m_OrganBuilder;
  wxString m_OrganBuildDate;
  wxString m_OrganComments;
  wxString m_RecordingDetails;
  wxString m_InfoFilename;

  GOVirtualCouplerController m_VirtualCouplers;

  /**
   * The master volume enclosure that is applied to every windchest. Not an
   * ODF object: it is created by InitInternalEnclosures() and saved to the
   * .cmb group SetterMasterVolume. Non-owning - the organ model owns it; it
   * is removed from the windchests and the model by ClearInternalEnclosures().
   * nullptr while the organ core data is not loaded.
   */
  GOEnclosure *p_MasterEnclosure = nullptr;
  /**
   * The per-windchest volume enclosures, in the windchest order: the item
   * with the index windchestI belongs to GetWindchest(windchestI). Not ODF
   * objects; saved to the .cmb groups SetterMaster%03d. Non-owning - the
   * organ model owns them. Empty while the organ core data is not loaded.
   */
  std::vector<GOEnclosure *> mp_InternalEnclosures;
  /**
   * The windchest of the metronome added by LoadOrganCoreData(). Non-owning -
   * the organ model owns it; removed by ClearOrganCoreData() with
   * RemoveWindchest(). nullptr while it is not added.
   */
  GOWindchest *p_MetronomeWindchest = nullptr;
  /**
   * The per-windchest internal (not ODF) tremulants, in the windchest order:
   * the item with the index windchestI belongs to GetWindchest(windchestI).
   * Not ODF objects; their parameters and state are saved to the .cmb groups
   * InternalTremulant%03d. Non-owning - the organ model owns them; removed by
   * ClearInternalTremulants(). Empty while the organ core data is not loaded.
   */
  std::vector<GOTremulant *> mp_InternalTremulants;

  ptr_vector<GOElementCreator> m_elementcreators;
  /**
   * The number of the element creators made by the constructor (only the
   * setter). ClearOrganCoreData() keeps them and deletes the creators that
   * LoadOrganCoreData() added after them
   */
  unsigned m_NConstructorCreators = 0;

  GOMidiSystem *m_midi;
  std::vector<bool> m_MidiSamplesetMatch;
  int m_SampleSetId1, m_SampleSetId2;

  GOMemoryPool m_pool;
  GOSoundOrganEngine m_SoundEngine;
  /** Non-owning; set in StartOrgan(), cleared in StopOrgan(). Doubles as the
   * "organ is started" guard: SuspendOrgan()/ResumeOrgan() may only be
   * called while it is non-null, and AssertSoundRoutingFor()/
   * EnsureSoundRoutingFor() are no-ops while it is null - there is nothing
   * to check against or to suspend/resume yet. */
  GOSoundSystem *p_SoundSystem = nullptr;
  GOLabelControl m_PitchLabel;
  GOLabelControl m_TemperamentLabel;

  // if modified changes m_IsOrganModified then make a side effect
  void SetOrganModified(bool modified);
  // Called when the IsModelModified changed
  // if modified then sets m_IsOrganModified
  void OnIsModifiedChanged(bool modified);

  /** Reads the non-GUI ODF/CMB data (church info, model, element creators)
   * into this controller. Sets m_IsOrganCoreDataLoaded. The combinations are
   * not read here: Load() reads them after OnLoad(). */
  void LoadOrganCoreData(GOConfigReader &cfg);
  /**
   * Creates the internal (not ODF) enclosures: the master volume and one per
   * windchest, reading their values from the .cmb. Adds them to the model,
   * assigns the MIDI context, the hard name and the recorder element id, and
   * attaches the master and the windchest's own enclosure to every windchest.
   * Fills p_MasterEnclosure and mp_InternalEnclosures.
   *
   * Call order: once per load, after every windchest exists (the ODF ones and
   * the metronome's) and before LoadCmbButtons(), which builds the general
   * combination template. It does not touch the GUI.
   * @param cfg the config reader of the organ being loaded
   */
  void InitInternalEnclosures(GOConfigReader &cfg);
  /**
   * The mirror of InitInternalEnclosures(): removes the internal enclosures
   * from the windchests and from the model in the reverse order of adding and
   * resets p_MasterEnclosure and mp_InternalEnclosures. Idempotent. Must be
   * called after the objects that refer to the enclosures are deleted and
   * before the windchests are removed.
   */
  void ClearInternalEnclosures();
  /**
   * Creates the internal (not ODF) tremulants: one synthesized tremulant per
   * windchest, reading its state and parameters from the .cmb. Adds each of
   * them to the model after all the ODF tremulants (so the ODF tremulant
   * indices do not change) and to its windchest, and assigns the MIDI
   * context tremulants-internal, the hard name of the windchest and the
   * recorder element id ST<windchestI>. Fills mp_InternalTremulants.
   *
   * Call order: once per load, after every windchest exists (the ODF ones
   * and the metronome's) and after InitInternalEnclosures(), and before
   * LoadCmbButtons(), which builds the general combination template (the
   * generals store the internal tremulants). It does not touch the GUI.
   * @param cfg the config reader of the organ being loaded
   */
  void InitInternalTremulants(GOConfigReader &cfg);
  /**
   * The mirror of InitInternalTremulants(): removes the internal tremulants
   * from the windchests and from the model in the reverse order of adding and
   * resets mp_InternalTremulants. Idempotent. Must be called before
   * ClearInternalEnclosures() and after the objects that refer to the
   * tremulants are deleted.
   */
  void ClearInternalTremulants();
  /** Loads pipe/sample data from the cache or, failing that, from the
   * sample files in parallel worker threads. Sets m_IsObjectsLoaded. */
  void LoadObjects(GOProgressMonitor &monitor);
  /** Writes the non-GUI organ state (church info, volume, temperament,
   * saveable objects, virtual couplers) to cfg. */
  void SaveOrganCoreData(GOConfigWriter &cfg);
  /** Undoes LoadObjects if it ran. Idempotent. */
  void ClearObjects();
  /**
   * The counterpart of LoadOrganCoreData(): clears only what it loaded, in the
   * strictly reverse order. Only the objects created by the constructor
   * survive (the setter, the On indicator button and the modification
   * listener), so LoadOrganCoreData() may be called again afterwards.
   * Idempotent. The registries must not be frozen: the owned objects
   * unregister themselves in their destructors.
   */
  void ClearOrganCoreData();
  /**
   * Sends the MIDI events of the On indicator button at the end of starting or
   * after stopping the organ, so that they go last (see issue #1762).
   * Temporarily enables the lifecycle sending of the button.
   * @param isOn true: PreparePlayback+StartPlayback+PrepareRecording,
   *   false: AbortPlayback
   */
  void SendOnStateMidi(bool isOn);
  GOHashType GenerateCacheHash();

  /**
   * Shows the title of the temperament in the temperament label, followed by
   * the status if it is not empty
   * @param temperament the selected temperament
   * @param status the status to show after the title, empty for none
   */
  void UpdateTemperamentLabel(
    const GOTemperament &temperament, const wxString &status);

  /**
   * Sets the offsets of the temperament to the pipes of all ranks, without
   * touching the temperament label
   * @param temperament the selected temperament, or the snapshot of a live one
   */
  void ApplyTemperamentToRanks(const GOTemperament &temperament);

  /**
   * Selects the temperament: follows it while it is live, shows it in the
   * temperament label and applies it, or its snapshot if it is live, to the
   * pipes of all ranks
   * @param temperament the temperament to select
   */
  void SetTemperament(const GOTemperament &temperament);

  /**
   * The counterpart of SetTemperament() for the teardown in Clear(): stops
   * following the selected temperament. The ranks are destroyed by the caller;
   * the label keeps its content until the next SetTemperament()
   */
  void ClearTemperament();

  // Callbacks for GOTemperamentFollowerListener
  void OnTemperamentOffsetsChanged(const GOTemperament &temperament) override {
    ApplyTemperamentToRanks(temperament);
  }

  void OnTemperamentStatusChanged(
    const GOTemperament &temperament, const wxString &newStatus) override {
    UpdateTemperamentLabel(temperament, newStatus);
  }

  void PreconfigRecorder();

  /**
   * Hook for a subclass to load GUI-only data, called after
   * LoadOrganCoreData() and before the ODF/CMB unused-key report. Empty by
   * default - a bare GOOrganController has no GUI.
   * @param cfg the config reader for the ODF/CMB currently being loaded,
   *   the same one passed to LoadOrganCoreData()
   */
  virtual void OnLoad(GOConfigReader &cfg) {}
  /**
   * Hook for a subclass to sync any live UI state (e.g. window
   * position/size) into its own data before Save() writes anything. Called
   * first, before any config writer exists. Empty by default. Takes no
   * parameters - it reads live state (e.g. window position) directly from
   * whatever the subclass holds, not from anything Save() has yet.
   */
  virtual void BeforeSave() {}
  /**
   * Hook for a subclass to save GUI-only data, called after
   * SaveOrganCoreData() and before the file is written. Empty by default.
   * @param cfg the config writer Save() is assembling; core data has
   *   already been written to it by the time this runs
   */
  virtual void OnSave(GOConfigWriter &cfg) {}
  /**
   * Hook for a subclass to clear GUI-only data, called after ClearObjects()
   * and before ClearOrganCoreData() (GUI data may reference core model
   * objects that ClearOrganCoreData() frees). Empty by default. Takes no
   * parameters - it just tears down whatever the subclass loaded in
   * OnLoad().
   */
  virtual void OnClear() {}

  /**
   * Called by SetGain() after the master gain has changed. GUI-aware
   * subclasses override it to sync the toolbar volume spin.
   * @param gain the new gain in dB
   */
  virtual void OnGainChanged(int gain) {}

public:
  GOOrganController(GOConfig &config);
  virtual ~GOOrganController();

  /**
   * @return the master volume enclosure, or nullptr if the organ core data
   *   is not loaded. Not an ODF object; owned by the model.
   */
  GOEnclosure *GetMasterEnclosure() const { return p_MasterEnclosure; }
  /**
   * @param windchestI 0-based windchest index, less than GetWindchestCount()
   * @return the volume enclosure of that windchest. Owned by the model.
   */
  GOEnclosure *GetInternalEnclosure(unsigned windchestI) const;

  /**
   * The name of the internal tremulant of a windchest: the .cmb group of the
   * tremulant object and of its GUI control. The single place that builds it.
   * @param windchestN the windchest number (from 1)
   * @return InternalTremulant<windchestN as 3 digits>, e.g.
   * InternalTremulant001
   */
  static wxString getInternalTremulantName(unsigned windchestN);

  /**
   * @param windchestI the windchest index (from 0), less than
   *   GetWindchestCount(). The organ core data must be loaded.
   * @return the internal tremulant of the windchest
   */
  GOTremulant *GetInternalTremulant(unsigned windchestI) const {
    return mp_InternalTremulants[windchestI];
  }

  // Returns organ modification flag
  bool IsOrganModified() const { return m_OrganModified; }
  // Sets the organ modification flag
  void SetOrganModified() { SetOrganModified(true); }
  // Clears the organ modification flag
  void ResetOrganModified();

  const GOFileStore &GetFileStore() const { return m_FileStore; }
  GODialogSizeSet &GetDialogSizeSet() { return m_config.m_DialogSizes; }

  /**
   * Set the organ directory without providing any odf.
   * Called only from GOPerfTest.
   * @param dir the directory for loading objects from
   */
  void InitOrganDirectory(const wxString &dir) {
    m_FileStore.SetDirectory(dir);
  }

  wxString Load(
    const GOOrgan &organ,
    const wxString &cmb,
    bool isGuiOnly,
    GOProgressMonitor &monitor);
  /** Undoes whatever Load() built (core data, GUI, cached objects), in
   * reverse order. Idempotent - safe to call any number of times.
   * Callers must call this explicitly before destroying the object (stack,
   * member, or heap): Clear() calls the virtual OnClear(), and a call made
   * from within ~GOOrganController() would only ever reach
   * GOOrganController::OnClear(), never a subclass override, since C++
   * virtual dispatch during base-class destruction is restricted to the
   * base class. The destructor only asserts that Clear() already ran. */
  void Clear();
  /**
   * Exports organ combinations in the yaml file
   * @param fileName - the path to the yaml file to export
   * @return an empty string if succeeded otherwise the error message
   */
  wxString ExportCombination(const wxString &fileName);
  void LoadCombination(const wxString &cmb);
  /**
   * Writes the organ's core data (and, for GUI-aware subclasses, GUI data
   * via OnSave()) to a config file.
   * @param path the file to write to; empty (the default) means the path
   *   this organ was loaded from (m_LoadedOrganInfo.settingsFilePath) - a
   *   default member expression can't be used here since default arguments
   *   can't reference `this`, so the sentinel is resolved in the body.
   *   An explicit non-empty path is treated as an export to a copy and does
   *   not reset the modified flag.
   * @return true if the file was written successfully
   */
  bool Save(const wxString &path = wxEmptyString);

  /** @see GOOrganModel::SaveOrganSettings() */
  bool SaveOrganSettings() override { return Save(); }

  bool CachePresent() const {
    return wxFileExists(m_LoadedOrganInfo.cacheFilePath);
  }
  bool IsCacheable() const { return m_Cacheable; }
  bool UpdateCache(bool compress, GOProgressMonitor &monitor);
  void DeleteCache();
  void DeleteSettings();
  void PrepareRecording();

  /** Returns true if the organ sound engine is currently running. */
  bool IsOrganStarted() const { return m_SoundEngine.IsWorking(); }

  /**
   * Starts the organ sound engine: builds audio tasks, connects to the sound
   * system, and begins MIDI and audio playback.
   */
  void StartOrgan(GOSoundSystem &soundSystem, GOMidiSystem &midi);

  /**
   * Stops the organ sound engine: aborts playback, disconnects from the sound
   * system, and tears down audio tasks.
   */
  void StopOrgan(GOSoundSystem &soundSystem);

  /**
   * Quiesces the sound engine for a live reconfiguration that needs it held
   * still - currently EnsureSoundRoutingFor(), which needs the scheduler and
   * the GOSoundGroupTask input lists to stay put while pipes keep sounding
   * (see GOSoundOrganEngine::CommitSoundRoutingFor()):
   * drains in-flight audio callbacks, then stops the engine. Sounding notes
   * are preserved - only the engine's own processing pauses. Must be paired
   * with ResumeOrgan(); may only be called while the organ is started (see
   * p_SoundSystem).
   */
  void SuspendOrgan();

  /** Undoes SuspendOrgan(): restarts the engine and reconnects audio
   * callbacks. */
  void ResumeOrgan();

  GOSoundOrganEngine &GetSoundEngine() { return m_SoundEngine; }

  /**
   * @see GOOrganModel::AssertSoundRoutingFor(). No-op while the sound engine
   * does not exist yet (p_SoundSystem null, e.g. during initial
   * PreparePlayback() at organ-load time) - there is nothing to check
   * against.
   */
  void AssertSoundRoutingFor(
    unsigned windchestN, unsigned audioGroupId) const override;

  /** @see GOOrganModel::EnsureSoundRoutingFor(). */
  void EnsureSoundRoutingFor(
    const std::set<std::pair<unsigned, unsigned>> &pairs) override;

  /**
   * @see GOOrganModel::RebuildTremulantWaveForms(). Suspends and resumes the
   * organ once; does nothing while the sound engine does not exist yet
   * (p_SoundSystem null) or the set is empty.
   */
  void RebuildTremulantWaveForms(
    const std::set<unsigned> &tremulantIndices) override;

  void Update();
  void Reset();
  void ProcessMidi(const GOMidiEvent &event);
  void AllNotesOff();
  // GODocument *GetDocument();

  /* Access to internal ODF objects */
  GOSetter *GetSetter() const { return m_setter; }
  GOMemoryPool &GetMemoryPool() { return m_pool; }
  GOConfig &GetSettings() { return m_config; }
  void SetTemperament(const wxString &name);
  const wxString &GetTemperament() const { return m_Temperament; }

  GOLabelControl *GetPitchLabel() { return &m_PitchLabel; }
  GOLabelControl *GetTemperamentLabel() { return &m_TemperamentLabel; }

  /** @return the virtual coupler configuration for this organ, used by
   * GOGUICouplerPanel when building the coupler panel. */
  const GOVirtualCouplerController &GetVirtualCouplers() const {
    return m_VirtualCouplers;
  }

  /**
   * Loads a MIDI file for playback via the MIDI player.
   * @param filename the MIDI file to load
   * @param chooseMapping see GOMidiPlayer::LoadFile()
   */
  void LoadMIDIFile(
    const wxString &filename,
    const GOConfig::MidiChannelMappingChooser &chooseMapping);

  /** The lowest master gain in dB accepted by SetGain() */
  static constexpr int MIN_GAIN_DB = -120;
  /** The highest master gain in dB accepted by SetGain() */
  static constexpr int MAX_GAIN_DB = 20;

  /** @return the current master gain in dB */
  int GetGain() const { return m_SoundEngine.GetGain(); }
  /**
   * Sets the master gain clamped to MIN_GAIN_DB..MAX_GAIN_DB, forwards it to
   * the sound engine, refreshes the setter's volume label and calls
   * OnGainChanged(). Does nothing if the gain is not changed, so the GUI
   * notifications, including the clip-indicator reset, follow real changes
   * only.
   * @param gain the requested gain in dB, may be out of the range
   */
  void SetGain(int gain);

  /** Returns true if the sound engine is running. */
  bool IsStarted() const { return m_SoundEngine.IsWorking(); }

  /** Sets the polyphony hard limit in the sound engine. */
  void SetHardPolyphony(unsigned polyphony) {
    m_SoundEngine.SetHardPolyphony(polyphony);
  }

  /**
   * Returns meter info from the sound engine.
   */
  std::vector<float> GetMeterInfo() { return m_SoundEngine.GetMeterInfo(); }

  unsigned GetReleaseTail() {
    return GetRootPipeConfigNode().GetEffectiveReleaseTail();
  }
  void SetReleaseTail(unsigned releaseTail) {
    GetRootPipeConfigNode().GetPipeConfig().SetReleaseTail(releaseTail);
  }

  GOEnclosure *GetEnclosure(const wxString &name, bool is_panel = false);
  GOLabelControl *GetLabel(const wxString &name, bool is_panel = false);
  GOButtonControl *GetButtonControl(
    const wxString &name, bool is_panel = false);

  /* TODO: can somebody figure out what this thing is */
  bool IsCustomized() const { return m_LoadedOrganInfo.isCustomized; }

  /* Filename of the organ definition used to load */
  const wxString &GetODFFilename() const {
    return m_ConfiguredOrgan.GetODFPath();
  }
  const wxString GetOrganPathInfo();
  GOOrgan GetOrganInfo();
  const wxString &GetSettingFilename() const {
    return m_LoadedOrganInfo.settingsFilePath;
  }
  const wxString &GetCacheFilename() const {
    return m_LoadedOrganInfo.cacheFilePath;
  }
  wxString GetCombinationsDir() const;

  /* Organ and Building general information */
  const wxString &GetChurchAddress() const { return m_ChurchAddress; }
  const wxString &GetOrganBuilder() const { return m_OrganBuilder; }
  const wxString &GetOrganBuildDate() const { return m_OrganBuildDate; }
  const wxString &GetOrganComments() const { return m_OrganComments; }
  const wxString &GetRecordingDetails() const { return m_RecordingDetails; }
  const wxString &GetInfoFilename() const { return m_InfoFilename; }

  GOMidiSystem *GetMidi() { return m_midi; }

  /**
   * Return the Timer Manager for Metronome, Midi recorder, ...
   */
  GOTimer *GetTimer() const { return m_timer; }
};

#endif
