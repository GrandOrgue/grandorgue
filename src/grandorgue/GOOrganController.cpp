/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOOrganController.h"

#include <algorithm>
#include <cassert>

#include <wx/filename.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/txtstrm.h>
#include <wx/wfstream.h>

#include "archive/GOArchive.h"
#include "archive/GOArchiveFile.h"
#include "combinations/GODivisionalSetter.h"
#include "combinations/GOSetter.h"
#include "combinations/control/GOGeneralButtonControl.h"
#include "config/GOConfig.h"
#include "config/GOConfigFileReader.h"
#include "config/GOConfigFileWriter.h"
#include "config/GOConfigReader.h"
#include "config/GOConfigReaderDB.h"
#include "config/GOConfigWriter.h"
#include "control/GOElementCreator.h"
#include "files/GOOpenedFile.h"
#include "gui/dialogs/go-message-boxes.h"
#include "loader/GOLoadThread.h"
#include "loader/GOLoaderFilename.h"
#include "loader/GOOrganReader.h"
#include "loader/GOProgressMonitor.h"
#include "loader/cache/GOCache.h"
#include "loader/cache/GOCacheWriter.h"
#include "midi/GOMidiPlayer.h"
#include "midi/GOMidiRecorder.h"
#include "midi/GOMidiSystem.h"
#include "midi/events/GOMidiEvent.h"
#include "midi/objects/GOMidiObjectContext.h"
#include "model/GODivisionalCoupler.h"
#include "model/GOEnclosure.h"
#include "model/GOManual.h"
#include "model/GORank.h"
#include "model/GOSoundingPipe.h"
#include "model/GOSwitch.h"
#include "model/GOTremulant.h"
#include "model/GOWindchest.h"
#include "sound/GOSoundSystem.h"
#include "sound/playing/GOSoundReleaseAlignTable.h"
#include "temperaments/GOTemperament.h"
#include "temperaments/GOTemperamentFollower.h"
#include "yaml/GOYamlModel.h"

#include "go_clear_in_reverse.h"
#include "go_defs.h"

#include "GOAudioRecorder.h"
#include "GOBuffer.h"
#include "GOEvent.h"
#include "GOHash.h"
#include "GOMetronome.h"
#include "GOOrgan.h"
#include "GOTimer.h"
#include "go_path.h"

static const GOMidiObjectContext MIDI_CONTEXT_VOLUMES(
  wxT("volumes"), _("volumes"));
static const GOMidiObjectContext MIDI_CONTEXT_INTERNAL_TREMULANTS(
  wxT("tremulants-internal"), _("internal tremulants"));

/**
 * @return the hard name of the MIDI objects that belong to a windchest: its
 *   own hard name if it is set, otherwise Windchest<windchestN>
 */
static wxString get_windchest_midi_name(
  const GOWindchest &windchest, unsigned windchestN) {
  const wxString &hardName = windchest.GetHardName();

  return hardName.IsEmpty() ? wxString::Format(wxT("Windchest%03u"), windchestN)
                            : hardName;
}

// The value of m_CurrentPitch that forces updating the pitch label the next
// time
static const float PITCH_UNKNOWN = 999999.0;
static const wxString WX_ORGAN = wxT("Organ");
static const wxString WX_GRANDORGUE_VERSION = wxT("GrandOrgueVersion");

GOOrganController::GOOrganController(GOConfig &config)
  : GOEventDistributor(this),
    GOOrganModel(config),
    m_config(config),
    m_ConfiguredOrgan(wxEmptyString),
    m_FileStore(config),
    m_Cacheable(false),
    m_IsOrganCoreDataLoaded(false),
    m_IsObjectsLoaded(false),
    m_setter(0),
    m_AudioRecorder(NULL),
    m_MidiPlayer(NULL),
    m_MidiRecorder(NULL),
    m_timer(NULL),
    p_OnStateButton(nullptr),
    m_CurrentPitch(PITCH_UNKNOWN),
    m_OrganModified(false),
    m_midi(0),
    m_SampleSetId1(0),
    m_SampleSetId2(0),
    m_SoundEngine(*this, m_pool),
    m_PitchLabel(*this),
    m_TemperamentLabel(*this) {
  // GOTimer needs no live wx event loop to construct (only to fire), so it
  // is created unconditionally: GOAudioRecorder/GOMidiPlayer/GOMidiRecorder/
  // GOMetronome (created by LoadOrganCoreData()) all assume GetTimer() is
  // non-null.
  m_timer = new GOTimer();
  o_TemperamentFollower
    = std::make_unique<GOTemperamentFollower>(*m_timer, *this);
  GOOrganModel::AddModelModificationListener(this);
  m_setter = new GOSetter(this);
  // Register m_setter for ownership immediately: m_elementcreators.clear()
  // in the destructor is what frees it, and Load() (which used to be the
  // only place registering it) may never run (e.g. in tests, or if loading
  // fails before reaching that point), which would otherwise leak it.
  m_elementcreators.push_back(m_setter);
  // ClearOrganCoreData() keeps the creators made here, and deletes the rest
  m_NConstructorCreators = m_elementcreators.size();
  p_OnStateButton = GetButtonControl(GOSetter::KEY_ON_STATE);
  assert(p_OnStateButton);
  // The On indicator must not send its MIDI events together with the others
  // (issue #1762): they are sent separately at the end by SendOnStateMidi()
  p_OnStateButton->SetLifecycleSendingEnabled(false);
  m_pool.SetMemoryLimit(m_config.MemoryLimit() * 1024 * 1024);
}

GOOrganController::~GOOrganController() {
  // Callers must call Clear() explicitly before destroying this object (see
  // its doc-comment): OnClear() is virtual, and a call made from here would
  // never reach a subclass override, since by now the object's dynamic
  // type has already unwound to GOOrganController.
  //
  // ClearObjects() must run before OnClear() (Clear()'s own order), so by
  // the time we get here it is already too late to call it - OnClear() is
  // expected to have already run (by the caller) with ClearObjects()
  // having already preceded it. We only assert that it did.
  //
  // The GUI-loaded flag (formerly m_IsOrganGuiLoaded here) now lives in
  // GOGuiOrgan, which owns the GUI data it guards - this base class can no
  // longer assert on it.
  assert(!m_IsObjectsLoaded);
  assert(!m_IsOrganCoreDataLoaded);
  // Free what the constructor created (ClearOrganCoreData() keeps it). The
  // creators (the setter) must be freed before m_timer is deleted below:
  // their destructors use GetTimer()
  GOOrganModel::RemoveModelModificationListener(this);
  m_elementcreators.clear();
  m_setter = nullptr;
  m_FileStore.CloseArchives();
  // the counterpart of the constructor: the follower dies before its timer
  o_TemperamentFollower.reset();
  if (m_timer)
    delete m_timer;
}

GOEnclosure *GOOrganController::GetInternalEnclosure(
  unsigned windchestI) const {
  assert(windchestI < mp_InternalEnclosures.size());
  return mp_InternalEnclosures[windchestI];
}

wxString GOOrganController::getInternalTremulantName(unsigned windchestN) {
  return wxString::Format(wxT("InternalTremulant%03u"), windchestN);
}

void GOOrganController::ClearObjects() {
  if (m_IsObjectsLoaded) {
    m_Cacheable = false;
    m_IsObjectsLoaded = false;
  }
}

void GOOrganController::ClearOrganCoreData() {
  if (m_IsOrganCoreDataLoaded) {
    // the element creators in the reverse order of loading
    const auto creatorsBegin = m_elementcreators.begin();

    for (auto creatorIt = m_elementcreators.end();
         creatorIt != creatorsBegin;) {
      GOElementCreator &creator = **--creatorIt;

      creator.ClearLoaded();
      creator.ResetButtonShortcuts();
    }
    // delete the creators made by LoadOrganCoreData() from the last one, keep
    // the constructor's
    go_clear_in_reverse(m_elementcreators, m_NConstructorCreators);
    m_DivisionalSetter = nullptr;
    m_AudioRecorder = nullptr;
    m_MidiRecorder = nullptr;
    m_MidiPlayer = nullptr;

    GOOrganModel::CleanupCmbButtons();
    m_VirtualCouplers.Cleanup();
    ClearInternalTremulants();
    ClearInternalEnclosures();
    if (p_MetronomeWindchest) {
      RemoveWindchest(p_MetronomeWindchest);
      p_MetronomeWindchest = nullptr;
    }
    // Just to be sure, that the sound providers are freed before the pool
    GOOrganModel::Cleanup();
    GOOrganModel::SetCombinationController(nullptr);
    m_CurrentPitch = PITCH_UNKNOWN;

    m_IsOrganCoreDataLoaded = false;
  }
}

void GOOrganController::Clear() {
  // the mirror of Load(), which selects the temperament last
  ClearTemperament();
  // OnClear() destroys the GUI objects, they unregister themselves
  SetFrozen(false);
  ClearObjects();
  OnClear();
  ClearOrganCoreData();
  // Releases the memory of the removed registrations
  CompactRegistries();
}

void GOOrganController::SetOrganModified(bool modified) {
  if (modified != m_OrganModified) {
    m_OrganModified = modified;
    m_setter->UpdateModified(modified);
  }
  GOModificationProxy::OnIsModifiedChanged(modified);
}

void GOOrganController::OnIsModifiedChanged(bool modified) {
  if (modified) {
    // Update the pitch label if it has been changed
    const float newPitch
      = GetRootPipeConfigNode().GetPipeConfig().GetManualTuning();

    if (newPitch != m_CurrentPitch) {
      m_PitchLabel.SetContent(wxString::Format(_("%0.1f cent"), newPitch));
      m_CurrentPitch = newPitch;
    }
    // If the organ model is modified then the organ is also modified
    SetOrganModified(true);
  }
  // else nothing because the organ may be modified without the model
}

void GOOrganController::ResetOrganModified() {
  // if the whole organ becomes not modified then the model also becomes
  // not modified
  ResetOrganModelModified();
  SetOrganModified(false);
}

GOHashType GOOrganController::GenerateCacheHash() {
  GOHash hash;

  UpdateHash(hash);
  hash.Update(sizeof(GOSoundAudioSection));
  hash.Update(sizeof(GOSoundingPipe));
  hash.Update(sizeof(GOSoundReleaseAlignTable));
  hash.Update(BLOCK_HISTORY);
  hash.Update(GOSoundAudioSection::getMaxReadAhead());
  hash.Update(GOSoundAudioSection::PROLOGUE_LENGTH);
  hash.Update(SHORT_LOOP_LENGTH);
  GOSoundProvider::UpdateCacheHash(hash);
  hash.Update(sizeof(GOSoundAudioSection::StartSegment));
  hash.Update(sizeof(GOSoundAudioSection::EndSegment));
  // The decoded samples of a section change without changing sizeof()
  hash.Update(GOSoundAudioSection::CACHE_VERSION);
  return hash.getHash();
}

void GOOrganController::InitInternalEnclosures(GOConfigReader &cfg) {
  assert(!p_MasterEnclosure && mp_InternalEnclosures.empty());

  const unsigned nWindchests = GetWindchestCount();
  std::unique_ptr<GOEnclosure> oMaster = std::make_unique<GOEnclosure>(*this);
  GOEnclosure *const pMaster = oMaster.get();

  oMaster->SetContext(&MIDI_CONTEXT_VOLUMES);
  oMaster->Init(cfg, wxT("SetterMasterVolume"), _("Master"), 127);
  AddEnclosure(std::move(oMaster));
  // Remember every added object at once, so that ClearInternalEnclosures()
  // knows about it even if the next step throws
  p_MasterEnclosure = pMaster;
  pMaster->SetElementId(GetRecorderElementID(wxT("SM")));

  mp_InternalEnclosures.reserve(nWindchests);
  for (unsigned windchestI = 0; windchestI < nWindchests; ++windchestI) {
    GOWindchest *pWindchest = GetWindchest(windchestI);
    std::unique_ptr<GOEnclosure> oEnc = std::make_unique<GOEnclosure>(*this);
    GOEnclosure *const pEnc = oEnc.get();

    oEnc->SetContext(&MIDI_CONTEXT_VOLUMES);
    oEnc->SetHardName(get_windchest_midi_name(*pWindchest, windchestI + 1));
    oEnc->Init(
      cfg,
      wxString::Format(wxT("SetterMaster%03d"), windchestI + 1),
      pWindchest->GetName(),
      127);
    /* The enclosure is initialized before it touches the model or the
       windchest, so a failed Init() leaves nothing to undo. Then it is added
       to the model and remembered at once, before it is attached to the
       windchest, so that ClearInternalEnclosures() knows about it even if the
       next step throws */
    AddEnclosure(std::move(oEnc));
    mp_InternalEnclosures.push_back(pEnc);
    pWindchest->AddEnclosure(pMaster);
    pWindchest->AddEnclosure(pEnc);
    pEnc->SetElementId(
      GetRecorderElementID(wxString::Format(wxT("SM%d"), windchestI)));
  }
}

void GOOrganController::ClearInternalEnclosures() {
  /* the enclosures that are added to the model, from the last one. If loading
     failed in the middle, a windchest that is in mp_InternalEnclosures may
     have neither the master nor its own enclosure, or only the master */
  for (unsigned windchestI = mp_InternalEnclosures.size(); windchestI > 0;) {
    GOEnclosure *const pEnc = mp_InternalEnclosures[--windchestI];
    GOWindchest *const pWindchest = GetWindchest(windchestI);
    const std::vector<GOEnclosure *> &windchestEncs
      = pWindchest->GetEnclosures();

    if (windchestEncs.size() && windchestEncs.back() == pEnc)
      pWindchest->RemoveEnclosure(pEnc);
    if (windchestEncs.size() && windchestEncs.back() == p_MasterEnclosure)
      pWindchest->RemoveEnclosure(p_MasterEnclosure);
    RemoveEnclosure(pEnc);
  }
  mp_InternalEnclosures.clear();
  if (p_MasterEnclosure) {
    RemoveEnclosure(p_MasterEnclosure);
    p_MasterEnclosure = nullptr;
  }
}

void GOOrganController::InitInternalTremulants(GOConfigReader &cfg) {
  assert(mp_InternalTremulants.empty());

  const unsigned nWindchests = GetWindchestCount();

  mp_InternalTremulants.reserve(nWindchests);
  for (unsigned windchestI = 0; windchestI < nWindchests; ++windchestI) {
    const unsigned windchestN = windchestI + 1;
    GOWindchest *pWindchest = GetWindchest(windchestI);
    std::unique_ptr<GOTremulant> oTremulant
      = std::make_unique<GOTremulant>(*this);
    GOTremulant *const pTremulant = oTremulant.get();

    oTremulant->SetContext(&MIDI_CONTEXT_INTERNAL_TREMULANTS);
    oTremulant->SetHardName(get_windchest_midi_name(*pWindchest, windchestN));
    oTremulant->Init(
      cfg,
      getInternalTremulantName(windchestN),
      wxString::Format(_("%s tremulant"), pWindchest->GetName()));
    /* The tremulant is initialized before it touches the model or the
       windchest, so a failed Init() leaves nothing to undo. Then it is added
       to the model and remembered at once, before it is attached to the
       windchest, so that ClearInternalTremulants() knows about it even if the
       next step throws */
    const unsigned tremulantI = AddTremulant(std::move(oTremulant));

    mp_InternalTremulants.push_back(pTremulant);
    pWindchest->AddTremulant(tremulantI);
    pTremulant->SetElementId(
      GetRecorderElementID(wxString::Format(wxT("ST%u"), windchestI)));
  }
}

void GOOrganController::ClearInternalTremulants() {
  /* the tremulants that are added to the model, from the last one. If loading
     failed in the middle, the windchest of the last one may not have it
     attached yet */
  for (unsigned windchestI = mp_InternalTremulants.size(); windchestI > 0;) {
    GOTremulant *const pTremulant = mp_InternalTremulants[--windchestI];
    GOWindchest *const pWindchest = GetWindchest(windchestI);
    const unsigned nWindchestTremulants = pWindchest->GetTremulantCount();
    const unsigned tremulantI = GetTremulantCount() - 1;

    assert(GetTremulant(tremulantI) == pTremulant);
    if (
      nWindchestTremulants
      && pWindchest->GetTremulantId(nWindchestTremulants - 1) == tremulantI)
      pWindchest->RemoveTremulant(tremulantI);
    RemoveTremulant(pTremulant);
  }
  mp_InternalTremulants.clear();
}

void GOOrganController::LoadOrganCoreData(GOConfigReader &cfg) {
  // A repeated loading requires ClearOrganCoreData() in between
  assert(!m_IsOrganCoreDataLoaded);
  m_IsOrganCoreDataLoaded = true;

  /* load church info */
  cfg.ReadString(
    ODFSetting, WX_ORGAN, wxT("HauptwerkOrganFileFormatVersion"), false);
  m_ChurchAddress = cfg.ReadString(ODFSetting, WX_ORGAN, wxT("ChurchAddress"));
  m_OrganBuilder
    = cfg.ReadString(ODFSetting, WX_ORGAN, wxT("OrganBuilder"), false);
  m_OrganBuildDate
    = cfg.ReadString(ODFSetting, WX_ORGAN, wxT("OrganBuildDate"), false);
  m_OrganComments
    = cfg.ReadString(ODFSetting, WX_ORGAN, wxT("OrganComments"), false);
  m_RecordingDetails
    = cfg.ReadString(ODFSetting, WX_ORGAN, wxT("RecordingDetails"), false);
  wxString info_filename
    = cfg.ReadFileName(ODFSetting, WX_ORGAN, wxT("InfoFilename"), false);
  wxFileName fn;
  m_InfoFilename = wxEmptyString;
  if (info_filename.IsEmpty()) {
    /* Resolve organ file path */
    fn = GetODFFilename();
    fn.SetExt(wxT("html"));
    if (fn.FileExists() && !m_FileStore.AreArchivesUsed())
      m_InfoFilename = fn.GetFullPath();
  } else {
    if (!m_FileStore.AreArchivesUsed()) {
      fn = GOLoaderFilename::generateFullPath(
        info_filename, wxFileName(GetODFFilename()).GetPath());
      if (
        fn.FileExists()
        && (fn.GetExt() == wxT("html") || fn.GetExt() == wxT("htm")))
        m_InfoFilename = fn.GetFullPath();
      else if (m_config.ODFCheck())
        wxLogWarning(
          _("InfoFilename %s either does not exist or is not a html file"),
          fn.GetFullPath());
    }
  }

  /* load basic organ information */
  cfg.ReadString(CMBSetting, WX_ORGAN, WX_GRANDORGUE_VERSION, false);

  // up to 100 for the volume in percent stored before switching to dB
  int volume = cfg.ReadInteger(
    CMBSetting,
    WX_ORGAN,
    wxT("Volume"),
    MIN_GAIN_DB,
    100,
    false,
    m_config.Volume());

  m_SoundEngine.SetGain(volume > MAX_GAIN_DB ? 0 : volume);
  m_Temperament
    = cfg.ReadString(CMBSetting, WX_ORGAN, wxT("Temperament"), false);

  // It must be created before GOOrganModel::Load because lots of objects
  // reference to it
  GOOrganModel::SetCombinationController(m_setter);

  GOOrganModel::Load(cfg);

  // The metronome's windchest, the internal enclosures and the internal
  // tremulants must exist before LoadCmbButtons(); the GOMetronome itself is
  // created below
  std::unique_ptr<GOWindchest> oMetronomeWindchest
    = GOMetronome::createWindchest(cfg, *this);
  GOWindchest *const pMetronomeWindchest = oMetronomeWindchest.get();
  const unsigned metronomeWindchestN
    = AddWindchest(std::move(oMetronomeWindchest));

  p_MetronomeWindchest = pMetronomeWindchest;

  InitInternalEnclosures(cfg);
  InitInternalTremulants(cfg);

  m_VirtualCouplers.Load(*this, cfg);

  GOOrganModel::LoadCmbButtons(cfg);

  m_DivisionalSetter = new GODivisionalSetter(this, m_setter->GetState());
  m_elementcreators.push_back(m_DivisionalSetter);
  m_AudioRecorder = new GOAudioRecorder(this);
  m_MidiRecorder = new GOMidiRecorder(this);
  m_MidiPlayer = new GOMidiPlayer(this);
  m_elementcreators.push_back(m_AudioRecorder);
  m_elementcreators.push_back(m_MidiPlayer);
  m_elementcreators.push_back(m_MidiRecorder);
  m_elementcreators.push_back(new GOMetronome(this, metronomeWindchestN));

  for (unsigned i = 0; i < m_elementcreators.size(); i++)
    m_elementcreators[i]->Load(cfg);

  // Load dialog sizes
  if (GODialogSizeSet::isPresentInCfg(cfg, CMBSetting))
    m_config.m_DialogSizes.Load(cfg, CMBSetting);

  const wxString &organName = GetOrganName();

  GetRootPipeConfigNode().SetName(organName);
  OnIsModifiedChanged(true);

  GOHash hash;
  const auto organNameUtf8 = organName.utf8_str();

  hash.Update(organNameUtf8, strlen(organNameUtf8));
  GOHashType result = hash.getHash();
  m_SampleSetId1 = ((result.hash[0] & 0x7F) << 24)
    | ((result.hash[1] & 0x7F) << 16) | ((result.hash[2] & 0x7F) << 8)
    | (result.hash[3] & 0x7F);
  m_SampleSetId2 = ((result.hash[4] & 0x7F) << 24)
    | ((result.hash[5] & 0x7F) << 16) | ((result.hash[6] & 0x7F) << 8)
    | (result.hash[7] & 0x7F);
}

class GOLoadAborted : public std::exception {};

void GOOrganController::LoadObjects(GOProgressMonitor &monitor) {
  m_IsObjectsLoaded = true;

  GOBuffer<char> dummy;

  try {
    bool cache_ok = false;

    dummy.resize(1024 * 1024 * 50);
    ResolveReferences();

    /* Figure out list of pipes to load */
    GOCacheObjectDistributor objectDistributor(GetCacheObjects());

    monitor.Reset(objectDistributor.GetNObjects());

    GOCacheObject *obj = nullptr;

    /* Load pipes */
    if (wxFileExists(m_LoadedOrganInfo.cacheFilePath)) {
      wxFile cache_file(m_LoadedOrganInfo.cacheFilePath);
      GOCache reader(cache_file, m_pool);
      cache_ok = cache_file.IsOpened();

      if (cache_ok) {
        GOHashType hash1, hash2;
        if (!reader.ReadHeader()) {
          cache_ok = false;
          wxLogWarning(_("Cache file had bad magic bypassing cache."));
        }
        hash1 = GenerateCacheHash();
        if (
          !reader.Read(&hash2, sizeof(hash2))
          || memcmp(&hash1, &hash2, sizeof(hash1))) {
          cache_ok = false;
          reader.FreeCacheFile();
          wxLogWarning(_("Cache file had diffent hash bypassing cache."));
        }
      }

      GOCacheObject *obj = nullptr;

      if (cache_ok) {
        while ((obj = objectDistributor.FetchNext())) {
          if (!obj->LoadFromCacheWithoutExc(m_pool, reader)) {
            wxLogWarning(_("Cache load failure: %s"), obj->GetLoadError());
            break;
          }
          if (!monitor.Update(objectDistributor.GetPos(), obj->GetLoadTitle()))
            throw GOLoadAborted(); // Skip the rest of the loading code
        }
        if (!obj)
          m_Cacheable = true;
        else
          // obj points to an object with a load error. We will try to load
          // it from the file later
          cache_ok = false;
      }

      if (!cache_ok && !m_config.ManageCache())
        wxLogWarning(_("The cache for this organ is outdated. Please update "
                       "or delete it."));

      reader.Close();
    }

    if (!cache_ok) {
      GOLoadWorker thisWorker(m_FileStore, m_pool, objectDistributor);
      ptr_vector<GOLoadThread> threads;

      // Create and run additional worker threads
      for (unsigned i = 0; i < m_config.LoadConcurrency(); i++)
        threads.push_back(
          new GOLoadThread(m_FileStore, m_pool, objectDistributor));
      for (unsigned i = 0; i < threads.size(); i++)
        threads[i]->Run();

      // try to load the object that we could not load from cache
      if (obj)
        thisWorker.LoadObjectNoExc(obj);

      while (thisWorker.LoadNextObject(obj))
        // show the progress and process possible Cancel
        if (!monitor.Update(objectDistributor.GetPos(), obj->GetLoadTitle()))
          throw GOLoadAborted(); // skip the rest of loading code
      // rethrow exception if any occurred in thisWorker.LoadNextObject
      bool wereExceptions = thisWorker.WereExceptions();

      for (unsigned i = 0; i < threads.size(); i++)
        wereExceptions |= threads[i]->CheckExceptions();
      if (wereExceptions) {
        for (auto obj : GetCacheObjects()) {
          if (!obj->IsReady())
            wxLogError(obj->GetLoadError());
        }
        GOMessageBox(
          _("There are errors while loading the organ. See Log Messages."),
          _("Load error"),
          wxOK | wxICON_ERROR,
          NULL);
      } else {
        if (objectDistributor.IsComplete())
          m_Cacheable = true;
        if (m_config.ManageCache() && m_Cacheable)
          UpdateCache(m_config.CompressCache(), monitor);
      }

      // Despite a possible exception automatic calling ~GOLoadThread from
      // ~ptr_vector stops all additional worker threads
    }
  } catch (const GOOutOfMemory &e) {
    GOMessageBox(
      _("Out of memory - only parts of the organ are loaded. Please "
        "reduce memory footprint via the sample loading settings."),
      _("Load error"),
      wxOK | wxICON_ERROR,
      NULL);
  } catch (const GOLoadAborted &) {
    GOMessageBox(
      _("Load aborted by the user - only parts of the organ are loaded."),
      _("Load error"),
      wxOK | wxICON_ERROR,
      NULL);
  }
}

wxString GOOrganController::Load(
  const GOOrgan &organ,
  const wxString &file2,
  bool isGuiOnly,
  GOProgressMonitor &monitor) {
  wxString errMsg;

  try {
    GOOrganReader organReader(m_config, organ, file2, m_FileStore, monitor);

    m_ConfiguredOrgan = organ;
    m_LoadedOrganInfo = organReader.GetLoadedOrganInfo();
    m_Cacheable = false;

    GOConfigReader &cfg = organReader.GetConfigReader();

    LoadOrganCoreData(cfg);
    OnLoad(cfg);
    // The core data and the GUI are loaded: the registries are only read from
    // now on
    SetFrozen(true);
    ReadCombinations(cfg);
    m_setter->OnCombinationsLoaded(GetCombinationsDir(), wxEmptyString);
    ResetOrganModified();
    // after reading the combinations, otherwise they are reported as unused
    organReader.ReportUnused();

    if (!isGuiOnly)
      LoadObjects(monitor);
  } catch (const wxString &error_) {
    errMsg = error_;
  } catch (const std::exception &e) {
    errMsg = e.what();
  } catch (...) { // We must not allow unhandled exceptions here
    errMsg.Printf("Unknown exception");
  }
  m_FileStore.CloseArchives();
  if (errMsg.IsEmpty())
    SetTemperament(m_Temperament);
  return errMsg;
}

// const wxString &WX_CMB = wxT(".cmb");
const wxString &WX_YAML = wxT("yaml");
const wxString WX_GRANDORGUE_COMBINATIONS = "GrandOrgue Combinations";

wxString GOOrganController::ExportCombination(const wxString &fileName) {
  GOYamlModel::Out yamlOut(GetOrganName(), WX_GRANDORGUE_COMBINATIONS);

  yamlOut << *m_setter;
  yamlOut << *m_DivisionalSetter;

  const wxString errMsg = yamlOut.writeTo(fileName);

  m_setter->OnCombinationsSaved(fileName);
  return errMsg;
}

void GOOrganController::LoadCombination(const wxString &file) {
  wxString errMsg;
  const wxFileName fileName(file);

  try {
    const wxString fileExt = fileName.GetExt();

    if (fileExt == WX_YAML) {
      GOYamlModel::In inYaml(GetOrganName(), file, WX_GRANDORGUE_COMBINATIONS);

      if (is_to_import_to_this_organ(
            GetOrganName(),
            WX_GRANDORGUE_COMBINATIONS,
            file,
            inYaml.GetFileOrganName())) {
        inYaml >> *m_setter;
        inYaml >> *m_DivisionalSetter;
        m_setter->OnCombinationsLoaded(fileName.GetPath(), file);
      }
    } else {
      GOConfigFileReader odf_ini_file;

      if (!odf_ini_file.Read(file))
        throw wxString::Format(_("Unable to read '%s'"), file.c_str());

      GOConfigReaderDB ini;
      ini.ReadData(odf_ini_file, CMBSetting, false);
      GOConfigReader cfg(ini);
      wxString fileOrganName
        = cfg.ReadString(CMBSetting, WX_ORGAN, wxT("ChurchName"));

      if (is_to_import_to_this_organ(
            GetOrganName(), wxT("Organ Settings"), file, fileOrganName)) {
        wxString hash = odf_ini_file.getEntry(WX_ORGAN, wxT("ODFHash"));
        if (hash != wxEmptyString)
          if (hash != m_LoadedOrganInfo.odfHash) {
            wxLogWarning(_(
              "The combination file does not exactly match the current ODF."));
          }
        /* skip informational items */
        cfg.ReadString(CMBSetting, WX_ORGAN, wxT("ChurchAddress"), false);
        cfg.ReadString(CMBSetting, WX_ORGAN, wxT("ODFPath"), false);

        ReadCombinations(cfg);
        m_setter->OnCombinationsLoaded(GetCombinationsDir(), wxEmptyString);
      }
    }
    SetOrganModified();
  } catch (const wxString &error) {
    errMsg = error;
  } catch (const std::exception &e) {
    errMsg = e.what();
  } catch (...) { // We must not allow unhandled exceptions here
    errMsg.Printf("Unknown exception");
  }
  if (!errMsg.IsEmpty()) {
    wxLogError(errMsg);
    GOMessageBox(errMsg, _("Load error"), wxOK | wxICON_ERROR, NULL);
  }
}

bool GOOrganController::UpdateCache(bool compress, GOProgressMonitor &monitor) {
  bool isOk = false;

  DeleteCache();

  /* Figure out the list of pipes to save */
  GOCacheObjectDistributor objectDistributor(GetCacheObjects());

  monitor.Setup(objectDistributor.GetNObjects(), _("Creating sample cache"));

  wxFileOutputStream file(m_LoadedOrganInfo.cacheFilePath);

  if (file.IsOk()) {
    GOCacheWriter writer(file, compress);

    /* Save pipes to cache */
    isOk = writer.WriteHeader();

    GOHashType hash = GenerateCacheHash();
    if (!writer.Write(&hash, sizeof(hash)))
      isOk = false;

    while (isOk) {
      GOCacheObject *obj = objectDistributor.FetchNext();

      if (!obj)
        break;
      if (!obj->SaveCache(writer)) {
        isOk = false;
        wxLogError(
          _("Save of %s to the cache failed"), obj->GetLoadTitle().c_str());
      }
      if (!monitor.Update(objectDistributor.GetPos(), obj->GetLoadTitle())) {
        writer.Close();
        DeleteCache();
        isOk = false;
      }
    }
    writer.Close();
    if (!isOk)
      DeleteCache();
  } else
    wxLogError(
      _("Opening the cache file %s failed"), m_LoadedOrganInfo.cacheFilePath);
  return isOk;
}

void GOOrganController::DeleteCache() {
  if (CachePresent())
    wxRemoveFile(m_LoadedOrganInfo.cacheFilePath);
}

void GOOrganController::DeleteSettings() {
  wxRemoveFile(m_LoadedOrganInfo.settingsFilePath);
}

void GOOrganController::SetGain(int gain) {
  const int newGain = std::clamp(gain, MIN_GAIN_DB, MAX_GAIN_DB);

  if (newGain != m_SoundEngine.GetGain()) {
    m_SoundEngine.SetGain(newGain);
    m_setter->UpdateGain();
    OnGainChanged(newGain);
  }
}

void GOOrganController::SaveOrganCoreData(GOConfigWriter &cfg) {
  m_LoadedOrganInfo.isCustomized = true;
  cfg.WriteString(WX_ORGAN, wxT("ODFHash"), m_LoadedOrganInfo.odfHash);
  cfg.WriteString(WX_ORGAN, wxT("ChurchName"), GetOrganName());
  cfg.WriteString(WX_ORGAN, wxT("ChurchAddress"), m_ChurchAddress);
  cfg.WriteString(WX_ORGAN, wxT("ODFPath"), GetODFFilename());
  if (m_ConfiguredOrgan.GetArchiveID() != wxEmptyString)
    cfg.WriteString(
      WX_ORGAN, wxT("ArchiveID"), m_ConfiguredOrgan.GetArchiveID());
  cfg.WriteString(WX_ORGAN, WX_GRANDORGUE_VERSION, wxT(APP_VERSION));
  cfg.WriteInteger(WX_ORGAN, wxT("Volume"), m_SoundEngine.GetGain());
  cfg.WriteString(WX_ORGAN, wxT("Temperament"), m_Temperament);

  GOEventDistributor::Save(cfg);
  GetDialogSizeSet().Save(cfg);
  m_VirtualCouplers.Save(cfg);
}

/**
 * Writes cfgFile to path via a temp-file-then-rename, so a failed write
 * leaves the previous file intact instead of a truncated one.
 * @param cfgFile the already-populated config file data to write out
 * @param path the destination file path
 * @return true if the file was written and renamed into place successfully
 */
static bool write_config_file(
  GOConfigFileWriter &cfgFile, const wxString &path) {
  wxString tmpName = path + wxT(".new");
  bool isOk = !::wxFileExists(tmpName) || ::wxRemoveFile(tmpName);

  if (!isOk)
    wxLogError(_("Could not write to '%s'"), tmpName);
  else {
    isOk = cfgFile.Save(tmpName);
    if (!isOk)
      wxLogError(_("Could not write to '%s'"), tmpName);
    else
      isOk = go_rename_file(tmpName, path);
  }
  return isOk;
}

bool GOOrganController::Save(const wxString &path) {
  BeforeSave();

  GOConfigFileWriter cfgFile;
  GOConfigWriter cfg(cfgFile, false);
  SaveOrganCoreData(cfg);
  OnSave(cfg);

  bool isOk = write_config_file(
    cfgFile, path.IsEmpty() ? m_LoadedOrganInfo.settingsFilePath : path);
  if (isOk && path.IsEmpty()) // only the default ("real" save) resets
    ResetOrganModified();     // modified; exporting a copy elsewhere
  return isOk;                // shouldn't mark the organ as saved
}

GOEnclosure *GOOrganController::GetEnclosure(
  const wxString &name, bool is_panel) {
  for (unsigned i = 0; i < m_elementcreators.size(); i++) {
    GOEnclosure *c = m_elementcreators[i]->GetEnclosure(name, is_panel);
    if (c)
      return c;
  }
  return NULL;
}

GOLabelControl *GOOrganController::GetLabel(
  const wxString &name, bool is_panel) {
  for (unsigned i = 0; i < m_elementcreators.size(); i++) {
    GOLabelControl *c = m_elementcreators[i]->GetLabelControl(name, is_panel);
    if (c)
      return c;
  }
  return NULL;
}

GOButtonControl *GOOrganController::GetButtonControl(
  const wxString &name, bool is_panel) {
  for (unsigned i = 0; i < m_elementcreators.size(); i++) {
    GOButtonControl *c = m_elementcreators[i]->GetButtonControl(name, is_panel);
    if (c)
      return c;
  }
  return NULL;
}

const wxString GOOrganController::GetOrganPathInfo() {
  const wxString &archiveID = m_ConfiguredOrgan.GetArchiveID();

  if (archiveID == wxEmptyString)
    return GetODFFilename();
  const GOArchiveFile *archive = m_config.GetArchiveByID(archiveID);
  wxString name = GetODFFilename();
  if (archive)
    name += wxString::Format(
      _(" from '%s' (%s)"), archive->GetName().c_str(), archiveID.c_str());
  else
    name += wxString::Format(_(" from %s"), archiveID.c_str());
  return name;
}

GOOrgan GOOrganController::GetOrganInfo() {
  return GOOrgan(
    GetODFFilename(),
    m_ConfiguredOrgan.GetArchiveID(),
    m_ConfiguredOrgan.GetArchivePath(),
    GetOrganName(),
    GetOrganBuilder(),
    GetRecordingDetails());
}

wxString GOOrganController::GetCombinationsDir() const {
  return wxFileName(m_config.OrganCombinationsPath(), GetOrganName())
    .GetFullPath();
}

void GOOrganController::LoadMIDIFile(
  wxString const &filename,
  const GOConfig::MidiChannelMappingChooser &chooseMapping) {
  const bool hasPedal = GetFirstManualIndex() == 0;
  std::vector<int> midiInputNumbers;

  for (unsigned n = GetODFManualCount(), i = GetFirstManualIndex(); i < n; i++)
    midiInputNumbers.push_back(GetManual(i)->GetMidiInputNumber());

  m_MidiPlayer->LoadFile(filename, hasPedal, midiInputNumbers, chooseMapping);
}

void GOOrganController::PreconfigRecorder() {
  for (unsigned i = GetFirstManualIndex(); i <= GetManualAndPedalCount(); i++) {
    wxString id = wxString::Format(wxT("M%d"), i);
    m_MidiRecorder->PreconfigureMapping(id, false);
  }
}

void GOOrganController::SuspendOrgan() {
  assert(p_SoundSystem);
  p_SoundSystem->DisconnectFromEngine(m_SoundEngine);
  m_SoundEngine.StopEngine();
}

void GOOrganController::ResumeOrgan() {
  assert(p_SoundSystem);
  m_SoundEngine.StartEngine();
  p_SoundSystem->ConnectToEngine(m_SoundEngine);
}

void GOOrganController::AssertSoundRoutingFor(
  unsigned windchestN, unsigned audioGroupId) const {
  if (p_SoundSystem)
    assert(m_SoundEngine.HasSoundRoutingFor(windchestN, audioGroupId));
}

void GOOrganController::EnsureSoundRoutingFor(
  const std::set<std::pair<unsigned, unsigned>> &pairs) {
  if (p_SoundSystem) {
    GOSoundOrganEngine::AudioGroupRoutingChange change
      = m_SoundEngine.PrepareSoundRoutingFor(pairs);

    if (!change.IsEmpty()) {
      SuspendOrgan();
      m_SoundEngine.CommitSoundRoutingFor(std::move(change));
      ResumeOrgan();
    }
  }
}

void GOOrganController::RebuildTremulantWaveForms(
  const std::set<unsigned> &tremulantIndices) {
  if (p_SoundSystem && !tremulantIndices.empty()) {
    GOSoundOrganEngine::TremulantWaveFormChange change
      = m_SoundEngine.PrepareTremulantWaveForms(tremulantIndices);

    SuspendOrgan();
    m_SoundEngine.CommitTremulantWaveForms(change);
    ResumeOrgan();
    // change is destroyed here: the old forms are freed while the sound plays
  }
}

void GOOrganController::SendOnStateMidi(bool isOn) {
  p_OnStateButton->SetLifecycleSendingEnabled(true);
  if (isOn) {
    p_OnStateButton->PreparePlayback();
    p_OnStateButton->StartPlayback();
    p_OnStateButton->PrepareRecording();
  } else
    p_OnStateButton->AbortPlayback();
  p_OnStateButton->SetLifecycleSendingEnabled(false);
}

void GOOrganController::StartOrgan(
  GOSoundSystem &soundSystem, GOMidiSystem &midi) {
  const std::vector<GOSoundOrganEngine::AudioOutputConfig> audioOutputConfigs
    = GOSoundOrganEngine::createAudioOutputConfigs(
      m_config, m_config.GetAudioGroups().size());

  m_SoundEngine.SetFromConfig(m_config);
  m_SoundEngine.BuildEngine(
    audioOutputConfigs,
    soundSystem.GetSamplesPerBuffer(),
    soundSystem.GetSampleRate());
  p_SoundSystem = &soundSystem;
  ResumeOrgan();

  m_midi = &midi;
  m_MidiRecorder->SetOutputDevice(m_config.MidiRecorderOutputDevice());
  m_AudioRecorder->SetAudioRecorder(&m_SoundEngine.GetRecorderTask());

  m_MidiRecorder->Clear();
  PreconfigRecorder();
  m_MidiRecorder->SetSamplesetId(m_SampleSetId1, m_SampleSetId2);
  PreconfigRecorder();

  m_MidiSamplesetMatch.clear();
  GOOrganModel::SetMidi(&midi, m_MidiRecorder);
  GOOrganModel::GOSoundSamplerPlayerProxy::Connect(
    &m_SoundEngine.GetSamplerPlayer());
  GOEventDistributor::PreparePlayback();

  m_setter->UpdateModified(m_OrganModified);

  GOEventDistributor::StartPlayback();
  GOEventDistributor::PrepareRecording();
  m_MidiPlayer->Setup(&midi);

  // Light the OnState button
  SendOnStateMidi(true);
}

void GOOrganController::StopOrgan(GOSoundSystem &soundSystem) {
  GOEventDistributor::AbortPlayback();

  m_MidiPlayer->Cleanup();
  m_MidiRecorder->StopRecording();
  m_AudioRecorder->StopRecording();
  m_AudioRecorder->SetAudioRecorder(NULL);
  SendOnStateMidi(false);
  GOOrganModel::GOSoundSamplerPlayerProxy::Disconnect();
  GOOrganModel::SetMidi(nullptr, nullptr);
  m_midi = NULL;

  assert(p_SoundSystem == &soundSystem);
  SuspendOrgan();
  p_SoundSystem = nullptr;
  m_SoundEngine.DestroyEngine();
}

void GOOrganController::PrepareRecording() {
  m_MidiRecorder->Clear();
  PreconfigRecorder();
  m_MidiRecorder->SetSamplesetId(m_SampleSetId1, m_SampleSetId2);
  PreconfigRecorder();

  // The broadcasted PrepareRecording() below makes every MIDI-sending object
  // resend its current value so that the new recording starts from a known
  // state and can later be played back correctly. SetToSendMidi(false)
  // keeps that resend from reaching external MIDI outputs (physical panels,
  // LCDs, SysEx-driven consoles), which did not actually change and should
  // not be refreshed just because recording started. SetToRecordMidi(true)
  // ensures the resent values are still written into the recording itself.
  GOMidiSendProxy::StateRestorer midiSendStateRestorer(*this);

  SetToSendMidi(false);
  SetToRecordMidi(true);
  GOEventDistributor::PrepareRecording();
}

void GOOrganController::Update() {
  for (unsigned i = 0; i < m_switches.size(); i++)
    m_switches[i]->Update();

  for (unsigned i = m_FirstManual; i < m_manuals.size(); i++)
    m_manuals[i]->Update();

  for (unsigned i = 0; i < m_tremulants.size(); i++)
    m_tremulants[i]->Update();

  for (unsigned i = 0; i < m_DivisionalCoupler.size(); i++)
    m_DivisionalCoupler[i]->Update();

  m_setter->Update();
}

void GOOrganController::ProcessMidi(const GOMidiEvent &event) {
  if (event.GetMidiType() == GOMidiEvent::MIDI_RESET) {
    Reset();
    return;
  }
  while (m_MidiSamplesetMatch.size() < event.GetDevice())
    m_MidiSamplesetMatch.push_back(true);

  if (event.GetMidiType() == GOMidiEvent::MIDI_SYSEX_GO_CLEAR)
    m_MidiSamplesetMatch[event.GetDevice()] = true;
  else if (event.GetMidiType() == GOMidiEvent::MIDI_SYSEX_GO_SAMPLESET) {
    if (
      event.GetKey() == m_SampleSetId1 && event.GetValue() == m_SampleSetId2) {
      m_MidiSamplesetMatch[event.GetDevice()] = true;
    } else {
      m_MidiSamplesetMatch[event.GetDevice()] = false;
      return;
    }
  } else if (event.GetMidiType() == GOMidiEvent::MIDI_SYSEX_GO_SETUP) {
    if (!m_MidiSamplesetMatch[event.GetDevice()])
      return;
  }

  GOEventDistributor::SendMidi(event);
}

void GOOrganController::Reset() {
  for (unsigned l = 0; l < GetSwitchCount(); l++)
    GetSwitch(l)->Reset();
  for (unsigned k = GetFirstManualIndex(); k <= GetManualAndPedalCount(); k++)
    GetManual(k)->Reset();
  for (unsigned l = 0; l < GetTremulantCount(); l++)
    GetTremulant(l)->Reset();
  for (unsigned j = 0; j < GetDivisionalCouplerCount(); j++)
    GetDivisionalCoupler(j)->Reset();
  for (unsigned k = 0; k < GetGeneralCount(); k++)
    GetGeneral(k)->Display(false);
  m_setter->ResetCmbButtons();
}

void GOOrganController::UpdateTemperamentLabel(
  const GOTemperament &temperament) {
  const wxString title = temperament.GetTitle();
  const wxString status = temperament.GetStatus();

  m_TemperamentLabel.SetContent(
    status.IsEmpty() ? title : title + wxT(": ") + status);
}

void GOOrganController::ApplyTemperamentToRanks(
  const GOTemperament &temperament) {
  for (auto *pRank : m_ranks)
    pRank->SetTemperament(temperament);
}

void GOOrganController::SetTemperament(const GOTemperament &temperament) {
  // the follower reads the offsets and the status first (unless it follows
  // this temperament already), so a change of them after the reading is
  // applied by the next timer tick
  o_TemperamentFollower->SetTemperament(temperament);
  UpdateTemperamentLabel(temperament);
  ApplyTemperamentToRanks(temperament);
}

void GOOrganController::ClearTemperament() {
  o_TemperamentFollower->ClearTemperament();
}

void GOOrganController::OnTemperamentOffsetsChanged(
  const GOTemperament &temperament) {
  ApplyTemperamentToRanks(temperament);
}

void GOOrganController::OnTemperamentStatusChanged(
  const GOTemperament &temperament) {
  UpdateTemperamentLabel(temperament);
}

void GOOrganController::SetTemperament(const wxString &name) {
  const GOTemperament &temperament
    = m_config.GetTemperaments().GetTemperament(name);
  m_Temperament = temperament.GetName();
  SetTemperament(temperament);
}

void GOOrganController::AllNotesOff() {
  for (unsigned k = GetFirstManualIndex(); k <= GetManualAndPedalCount(); k++)
    GetManual(k)->AllNotesOff();
}
