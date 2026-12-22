/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOPipeVoicing.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <ranges>
#include <set>

#include "sound/dsp-kernels/GOSoundConversions.h"

#include "GOPipeConfigNode.h"

static constexpr float MIN_GAIN_DB = GOSoundConversions::MIN_GAIN_DB;
static constexpr float MAX_GAIN_DB = GOSoundConversions::MAX_GAIN_DB;
static constexpr float MAX_TUNING_CENTS = GOPipeConfig::MAX_TUNING_CENTS;
static constexpr float MAX_TONE_BALANCE = (float)GOPipeConfig::MAX_TONE_BALANCE;

void GOPipeVoicing::appendSubtreePipeNodes(
  GOPipeConfigNode &subtreeRoot,
  std::vector<GOPipeConfigNode *> &ioMpPipeNodes) {
  if (subtreeRoot.GetMidiNoteNumber()) // a pipe node
    ioMpPipeNodes.push_back(&subtreeRoot);
  for (unsigned n = subtreeRoot.GetChildCount(), i = 0; i < n; i++)
    appendSubtreePipeNodes(*subtreeRoot.GetChild(i), ioMpPipeNodes);
}

GOPipeVoicing::PipeSettings GOPipeVoicing::takePipeSettings(
  const GOPipeConfig &pipeConfig) {
  return {
    pipeConfig.GetGain(),
    pipeConfig.GetManualTuning(),
    pipeConfig.GetAutoTuningCorrection(),
    pipeConfig.GetToneBalanceValue()};
}

float GOPipeVoicing::takeSettingValue(
  const GOPipeConfig &pipeConfig, ChangedSettingSelector selector) {
  float value = 0.0f;

  switch (selector) {
  case SETTING_GAIN:
    value = pipeConfig.GetGain();
    break;
  case SETTING_MANUAL_TUNING:
    value = pipeConfig.GetManualTuning();
    break;
  case SETTING_AUTO_TUNING_CORRECTION:
    value = pipeConfig.GetAutoTuningCorrection();
    break;
  case SETTING_TONE_BALANCE:
    value = (float)pipeConfig.GetToneBalanceValue();
    break;
  }
  return value;
}

float GOPipeVoicing::clampSettingValue(
  ChangedSettingSelector selector, float value) {
  float minValue = 0.0f;
  float maxValue = 0.0f;

  switch (selector) {
  case SETTING_GAIN:
    minValue = MIN_GAIN_DB;
    maxValue = MAX_GAIN_DB;
    break;
  case SETTING_MANUAL_TUNING:
  case SETTING_AUTO_TUNING_CORRECTION:
    minValue = -MAX_TUNING_CENTS;
    maxValue = MAX_TUNING_CENTS;
    break;
  case SETTING_TONE_BALANCE:
    minValue = -MAX_TONE_BALANCE;
    maxValue = MAX_TONE_BALANCE;
    break;
  }
  return std::clamp(value, minValue, maxValue);
}

float GOPipeVoicing::calculateStoredValue(
  ChangedSettingSelector selector, float value) {
  const float clampedValue = clampSettingValue(selector, value);

  return selector == SETTING_TONE_BALANCE ? (float)std::lround(clampedValue)
                                          : clampedValue;
}

void GOPipeVoicing::applySettingValue(
  ChangedSettingSelector selector, float value, GOPipeConfig &ioPipeConfig) {
  const float storedValue = calculateStoredValue(selector, value);

  switch (selector) {
  case SETTING_GAIN:
    if (storedValue != ioPipeConfig.GetGain())
      ioPipeConfig.SetGain(storedValue);
    break;
  case SETTING_MANUAL_TUNING:
    if (storedValue != ioPipeConfig.GetManualTuning())
      ioPipeConfig.SetManualTuning(storedValue);
    break;
  case SETTING_AUTO_TUNING_CORRECTION:
    if (storedValue != ioPipeConfig.GetAutoTuningCorrection())
      ioPipeConfig.SetAutoTuningCorrection(storedValue);
    break;
  case SETTING_TONE_BALANCE:
    if ((int8_t)storedValue != ioPipeConfig.GetToneBalanceValue())
      ioPipeConfig.SetToneBalanceValue((int8_t)storedValue);
    break;
  }
}

void GOPipeVoicing::applyPipeSettings(
  const PipeSettings &settings, GOPipeConfig &ioPipeConfig) {
  applySettingValue(SETTING_GAIN, settings.gain, ioPipeConfig);
  applySettingValue(SETTING_MANUAL_TUNING, settings.manualTuning, ioPipeConfig);
  applySettingValue(
    SETTING_AUTO_TUNING_CORRECTION,
    settings.autoTuningCorrection,
    ioPipeConfig);
  applySettingValue(
    SETTING_TONE_BALANCE, (float)settings.toneBalance, ioPipeConfig);
}

void GOPipeVoicing::SetVoicedNodes(
  const std::vector<GOPipeConfigNode *> &mpSubtreeRoots) {
  std::vector<GOPipeConfigNode *> mpPipeNodes;

  m_VoicedPipeRefs.clear();
  m_VoicedPipeRefIndicesByMidiNote.clear();
  m_OctaveNotesByOctave.clear();

  // Collect the pipe nodes of all subtrees, possibly with duplicates
  for (GOPipeConfigNode *pSubtreeRoot : mpSubtreeRoots) {
    assert(pSubtreeRoot);
    appendSubtreePipeNodes(*pSubtreeRoot, mpPipeNodes);
  }

  // Remove the duplicates
  const std::set<GOPipeConfigNode *> mpDistinctPipeNodes(
    mpPipeNodes.begin(), mpPipeNodes.end());

  // Save the settings of each distinct pipe and index it by its midi note
  for (GOPipeConfigNode *pPipeNode : mpDistinctPipeNodes) {
    const unsigned midiNote = *pPipeNode->GetMidiNoteNumber();

    // No other thread changes m_VoicedPipeRefs (see the class comment), so
    // its current size is the index of the pipe ref pushed back below
    m_VoicedPipeRefIndicesByMidiNote[midiNote].push_back(
      m_VoicedPipeRefs.size());
    m_VoicedPipeRefs.push_back(
      {*pPipeNode, takePipeSettings(pPipeNode->GetPipeConfig()), {}});
  }

  // The notes are in ascending order, so the last note of an octave is the
  // last one met
  for (const unsigned midiNote :
       std::views::keys(m_VoicedPipeRefIndicesByMidiNote)) {
    const unsigned octave = midiNote / NOTES_PER_OCTAVE;
    const auto it = m_OctaveNotesByOctave.find(octave);

    if (it == m_OctaveNotesByOctave.end())
      m_OctaveNotesByOctave[octave] = {midiNote, midiNote};
    else
      it->second.lastMidiNote = midiNote;
  }
  resetOffsetsAndBases();
}

void GOPipeVoicing::resetOffsetsAndBases() {
  for (SettingOffsets &settingOffsets : m_OffsetsBySetting)
    settingOffsets = SettingOffsets();
  for (VoicedPipeRef &voicedPipeRef : m_VoicedPipeRefs)
    for (unsigned settingI = 0; settingI < N_SETTINGS; settingI++)
      voicedPipeRef.basesBySetting[settingI] = takeSettingValue(
        voicedPipeRef.pipeNode.GetPipeConfig(),
        (ChangedSettingSelector)settingI);
}

float GOPipeVoicing::calculateNoteOffset(
  ChangedSettingSelector selector, unsigned midiNote) const {
  const SettingOffsets &settingOffsets = m_OffsetsBySetting[selector];
  const unsigned octave = midiNote / NOTES_PER_OCTAVE;
  const auto octaveNotesIt = m_OctaveNotesByOctave.find(octave);
  const auto octaveRampIt = settingOffsets.octaveRampsByOctave.find(octave);
  float noteOffset = settingOffsets.allPipesOffset;

  if (
    octaveNotesIt != m_OctaveNotesByOctave.end()
    && octaveRampIt != settingOffsets.octaveRampsByOctave.end()) {
    const OctaveNotes &octaveNotes = octaveNotesIt->second;
    const OctaveRamp &octaveRamp = octaveRampIt->second;
    const unsigned noteSpan
      = octaveNotes.lastMidiNote - octaveNotes.firstMidiNote;
    const float lastWeight = noteSpan > 0
      ? (float)(midiNote - octaveNotes.firstMidiNote) / (float)noteSpan
      : 0.0f;

    // The only note of an octave takes both handles in full
    noteOffset += noteSpan > 0
      ? octaveRamp.firstNoteOffset * (1.0f - lastWeight)
        + octaveRamp.lastNoteOffset * lastWeight
      : octaveRamp.firstNoteOffset + octaveRamp.lastNoteOffset;
  }
  return noteOffset;
}

std::vector<unsigned> GOPipeVoicing::applyOffsetsToMidiNotes(
  ChangedSettingSelector selector,
  unsigned firstMidiNote,
  unsigned lastMidiNote) {
  const auto pipeRefIndicesByMidiNoteSubmap = std::ranges::subrange(
    m_VoicedPipeRefIndicesByMidiNote.lower_bound(firstMidiNote),
    m_VoicedPipeRefIndicesByMidiNote.upper_bound(lastMidiNote));
  std::vector<unsigned> changedMidiNotes;

  for (const auto &[midiNote, pipeRefIndices] :
       pipeRefIndicesByMidiNoteSubmap) {
    const float noteOffset = calculateNoteOffset(selector, midiNote);
    bool isNoteChanged = false;

    for (unsigned pipeRefI : pipeRefIndices) {
      const VoicedPipeRef &voicedPipeRef = m_VoicedPipeRefs[pipeRefI];
      GOPipeConfig &pipeConfig = voicedPipeRef.pipeNode.GetPipeConfig();
      const float newValue = calculateStoredValue(
        selector, voicedPipeRef.basesBySetting[selector] + noteOffset);

      if (newValue != takeSettingValue(pipeConfig, selector)) {
        applySettingValue(selector, newValue, pipeConfig);
        isNoteChanged = true;
      }
    }
    if (isNoteChanged)
      changedMidiNotes.push_back(midiNote);
  }
  return changedMidiNotes;
}

void GOPipeVoicing::adoptPipeValues(
  ChangedSettingSelector selector,
  unsigned firstMidiNote,
  unsigned lastMidiNote,
  bool isOnlyChanged) {
  const auto pipeRefIndicesByMidiNoteSubmap = std::ranges::subrange(
    m_VoicedPipeRefIndicesByMidiNote.lower_bound(firstMidiNote),
    m_VoicedPipeRefIndicesByMidiNote.upper_bound(lastMidiNote));

  for (const auto &[midiNote, pipeRefIndices] :
       pipeRefIndicesByMidiNoteSubmap) {
    const float noteOffset = calculateNoteOffset(selector, midiNote);

    for (unsigned pipeRefI : pipeRefIndices) {
      VoicedPipeRef &voicedPipeRef = m_VoicedPipeRefs[pipeRefI];
      float &base = voicedPipeRef.basesBySetting[selector];
      const float pipeValue
        = takeSettingValue(voicedPipeRef.pipeNode.GetPipeConfig(), selector);

      if (
        !isOnlyChanged
        || calculateStoredValue(selector, base + noteOffset) != pipeValue)
        base = pipeValue - noteOffset;
    }
  }
}

void GOPipeVoicing::CenterHandles(ChangedSettingSelector selector) {
  for (const auto &[midiNote, pipeRefIndices] :
       m_VoicedPipeRefIndicesByMidiNote) {
    const float noteOffset = calculateNoteOffset(selector, midiNote);

    for (unsigned pipeRefI : pipeRefIndices)
      m_VoicedPipeRefs[pipeRefI].basesBySetting[selector] += noteOffset;
  }
  m_OffsetsBySetting[selector] = SettingOffsets();
}

void GOPipeVoicing::GetOctaveHandles(
  ChangedSettingSelector selector,
  unsigned octave,
  float &outLeft,
  float &outRight) const {
  const auto &octaveRampsByOctave
    = m_OffsetsBySetting[selector].octaveRampsByOctave;
  const auto it = octaveRampsByOctave.find(octave);

  // The octave must be one of the voiced ones (see the cdoc)
  assert(m_OctaveNotesByOctave.contains(octave));
  outLeft = it != octaveRampsByOctave.end() ? it->second.firstNoteOffset : 0.0f;
  outRight = it != octaveRampsByOctave.end() ? it->second.lastNoteOffset : 0.0f;
}

std::vector<unsigned> GOPipeVoicing::SetMasterHandle(
  ChangedSettingSelector selector, float value) {
  m_OffsetsBySetting[selector].allPipesOffset = value;
  return applyOffsetsToMidiNotes(
    selector, 0, std::numeric_limits<unsigned>::max());
}

std::vector<unsigned> GOPipeVoicing::SetOctaveHandles(
  ChangedSettingSelector selector, unsigned octave, float left, float right) {
  const auto it = m_OctaveNotesByOctave.find(octave);
  std::vector<unsigned> changedMidiNotes;

  // The octave must be one of the voiced ones (see the cdoc)
  assert(it != m_OctaveNotesByOctave.end());
  if (it != m_OctaveNotesByOctave.end()) {
    const OctaveNotes &octaveNotes = it->second;

    m_OffsetsBySetting[selector].octaveRampsByOctave[octave] = {left, right};
    changedMidiNotes = applyOffsetsToMidiNotes(
      selector, octaveNotes.firstMidiNote, octaveNotes.lastMidiNote);
  }
  return changedMidiNotes;
}

void GOPipeVoicing::AdoptPipeValuesOfMidiNotes(
  const std::vector<unsigned> &midiNotes) {
  for (unsigned midiNote : midiNotes)
    for (unsigned settingI = 0; settingI < N_SETTINGS; settingI++)
      adoptPipeValues(
        (ChangedSettingSelector)settingI, midiNote, midiNote, true);
}

void GOPipeVoicing::AdoptAllPipeValues() {
  for (unsigned settingI = 0; settingI < N_SETTINGS; settingI++)
    adoptPipeValues(
      (ChangedSettingSelector)settingI,
      0,
      std::numeric_limits<unsigned>::max(),
      true);
}

bool GOPipeVoicing::IsAnyVoicedPipeModified() const {
  return std::ranges::any_of(
    m_VoicedPipeRefs, [](const VoicedPipeRef &voicedPipeRef) {
      return takePipeSettings(voicedPipeRef.pipeNode.GetPipeConfig())
        != voicedPipeRef.savedSettings;
    });
}

std::vector<unsigned> GOPipeVoicing::GetVoicedMidiNotes() const {
  const auto midiNotes = std::views::keys(m_VoicedPipeRefIndicesByMidiNote);

  return std::vector<unsigned>(midiNotes.begin(), midiNotes.end());
}

template <typename T, typename F>
std::optional<T> GOPipeVoicing::TakeCommonValueFromMidiNote(
  unsigned midiNote, F fTakePipeValue) const {
  const auto it = m_VoicedPipeRefIndicesByMidiNote.find(midiNote);
  std::optional<T> value;

  // The note must be one of GetVoicedMidiNotes() (see the cdoc)
  assert(it != m_VoicedPipeRefIndicesByMidiNote.end());

  // Guards against a broken contract in a release build
  if (it != m_VoicedPipeRefIndicesByMidiNote.end()) {
    // Never empty: SetVoicedNodes() adds a note together with its first pipe
    const std::vector<unsigned> &pipeRefIndices = it->second;
    const T firstValue
      = fTakePipeValue(m_VoicedPipeRefs[pipeRefIndices.front()].pipeNode);

    // Compare the value of every pipe of the note with the first one
    const bool isSameForAllPipes = std::ranges::all_of(
      pipeRefIndices, [this, &fTakePipeValue, firstValue](unsigned pipeRefI) {
        return fTakePipeValue(m_VoicedPipeRefs[pipeRefI].pipeNode)
          == firstValue;
      });

    if (isSameForAllPipes)
      value = firstValue;
  }
  return value;
}

std::optional<float> GOPipeVoicing::TakeSettingValueFromMidiNote(
  unsigned midiNote, ChangedSettingSelector selector) const {
  return TakeCommonValueFromMidiNote<float>(
    midiNote, [selector](GOPipeConfigNode &pipeNode) {
      return takeSettingValue(pipeNode.GetPipeConfig(), selector);
    });
}

std::optional<int> GOPipeVoicing::TakeEffectiveToneBalanceFromMidiNote(
  unsigned midiNote) const {
  return TakeCommonValueFromMidiNote<int>(
    midiNote, [](GOPipeConfigNode &pipeNode) {
      return pipeNode.GetEffectiveToneBalanceValue();
    });
}

void GOPipeVoicing::ApplySettingValueToMidiNote(
  unsigned midiNote, ChangedSettingSelector selector, float value) {
  const auto it = m_VoicedPipeRefIndicesByMidiNote.find(midiNote);

  // The note must be one of GetVoicedMidiNotes() (see the cdoc)
  assert(it != m_VoicedPipeRefIndicesByMidiNote.end());

  // Guards against a broken contract in a release build
  if (it != m_VoicedPipeRefIndicesByMidiNote.end()) {
    for (unsigned pipeRefI : it->second)
      applySettingValue(
        selector, value, m_VoicedPipeRefs[pipeRefI].pipeNode.GetPipeConfig());
    adoptPipeValues(selector, midiNote, midiNote, false);
  }
}

void GOPipeVoicing::ApplySettingValueToAllPipes(
  ChangedSettingSelector selector, float value) {
  for (const VoicedPipeRef &voicedPipeRef : m_VoicedPipeRefs)
    applySettingValue(selector, value, voicedPipeRef.pipeNode.GetPipeConfig());
  adoptPipeValues(selector, 0, std::numeric_limits<unsigned>::max(), false);
}

void GOPipeVoicing::ApplySettingRampToMidiNotes(
  unsigned firstMidiNote,
  unsigned lastMidiNote,
  ChangedSettingSelector selector,
  float firstValue,
  float lastValue) {
  assert(firstMidiNote <= lastMidiNote);

  const float noteSpan = (float)(lastMidiNote - firstMidiNote);
  const auto pipeRefIndicesByMidiNoteSubmap = std::ranges::subrange(
    m_VoicedPipeRefIndicesByMidiNote.lower_bound(firstMidiNote),
    m_VoicedPipeRefIndicesByMidiNote.upper_bound(lastMidiNote));

  // The ramp goes between its endpoints clamped to the allowed range
  const float clampedFirstValue = clampSettingValue(selector, firstValue);
  const float valueSpan
    = clampSettingValue(selector, lastValue) - clampedFirstValue;

  // Only the voiced notes from firstMidiNote to lastMidiNote, both inclusive
  for (const auto &[midiNote, pipeRefIndices] :
       pipeRefIndicesByMidiNoteSubmap) {
    const float noteOffset = (float)(midiNote - firstMidiNote);

    // A single-note range has no span, its only note takes clampedFirstValue
    const float newValue = noteSpan > 0.0f
      ? clampedFirstValue + valueSpan * noteOffset / noteSpan
      : clampedFirstValue;

    ApplySettingValueToMidiNote(midiNote, selector, newValue);
  }
}

void GOPipeVoicing::RevertVoicedPipeSettings() {
  for (const VoicedPipeRef &voicedPipeRef : m_VoicedPipeRefs)
    applyPipeSettings(
      voicedPipeRef.savedSettings, voicedPipeRef.pipeNode.GetPipeConfig());
  resetOffsetsAndBases();
}
