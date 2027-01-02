/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2027 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOPIPEVOICING_H
#define GOPIPEVOICING_H

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <ranges>
#include <vector>

class GOPipeConfig;
class GOPipeConfigNode;

/**
 * Live voicing of the pipes in some subtrees of the pipe config tree (ranks,
 * windchests or the whole organ).
 *
 * Every change is applied to the pipes at once, so a playing note follows it
 * without any Apply. The settings of the pipes at SetVoicedNodes() are saved,
 * so that RevertVoicedPipeSettings() can restore them.
 *
 * The values are the own settings of the pipes as they are stored in their
 * configs. The voicing works on top of the values inherited from the rank,
 * the windchest and the organ: the gain and the tunings of a pipe are added
 * to the inherited ones, and a non-zero tone balance replaces the inherited
 * one. The inherited values themselves are never modified.
 *
 * Every voiced pipe has a voiced value of every setting: a pair of a base and
 * an offset. The base comes from the note of the pipe: it is taken from the
 * value of the pipe when the voicing starts, when the note is set directly or
 * when the pipe is changed outside. The offset comes from the group handles: it
 * is the offset of all voiced pipes (the "All pipes" handle) plus the ramp of
 * the octave of the note (the two handles of the octave). The ramp goes from
 * the left handle at the first voiced note of the octave to the right handle at
 * the last one. The only note of an octave gets the sum of both handles. The
 * pipe gets
 *   value = base + offset
 * clamped and, for the tone balance, rounded, and the base is taken back as
 *   base = value - offset
 * The base is never clamped, so changing an offset and back restores the pipes
 * exactly, even if they were clamped meanwhile. Every setting has its own
 * bases and offsets, so switching the setting loses nothing: the model has no
 * selected setting, and every method that works with the bases or the offsets
 * takes the setting as a parameter.
 *
 * The voicing keeps references to the voiced config nodes, so it must not
 * outlive them: its owner must destroy it before the organ is unloaded.
 *
 * The voicing is not thread-safe: all its methods must be called from the
 * main thread, like the setters of GOPipeConfig that it calls.
 */
class GOPipeVoicing {
public:
  /** Selects which pipe setting the voicing reads or changes */
  enum ChangedSettingSelector {
    SETTING_GAIN,                   // dB
    SETTING_MANUAL_TUNING,          // cents
    SETTING_AUTO_TUNING_CORRECTION, // cents
    SETTING_TONE_BALANCE            // -100..100, 0 means inherited
  };

  /** The number of the settings in ChangedSettingSelector */
  static constexpr unsigned N_SETTINGS = SETTING_TONE_BALANCE + 1;

  /** The offsets of the first and the last voiced notes of an octave */
  struct OctaveRamp {
    /** The offset of the first voiced note of the octave */
    float firstNoteOffset;

    /** The offset of the last voiced note of the octave */
    float lastNoteOffset;
  };

  /**
   * Calculates the octave of a midi note
   * @param midiNote the midi note number
   * @return the octave number: 0 for the notes 0..11, 1 for 12..23 and so on
   */
  static unsigned calcOctaveOfNote(unsigned midiNote);

private:
  /** The settings of a pipe that the voicing changes */
  struct PipeSettings {
    /** The gain of the pipe in dB */
    float gain;
    /** The manual tuning of the pipe in cents */
    float manualTuning;
    /** The auto-tuning correction of the pipe in cents */
    float autoTuningCorrection;
    /** The own tone balance of the pipe, -100..100; 0 means inherited */
    int8_t toneBalance;

    bool operator==(const PipeSettings &) const = default;
  };

  /**
   * A reference to a voiced pipe with its settings saved at SetVoicedNodes()
   */
  struct VoicedPipeRef {
    /** The config node of the pipe */
    GOPipeConfigNode &pipeNode;

    /** The settings of the pipe at SetVoicedNodes() */
    PipeSettings savedSettings;

    /**
     * The bases of the pipe by ChangedSettingSelector. Neither clamped nor
     * rounded
     */
    std::array<float, N_SETTINGS> basesBySetting;
  };

  /** The voiced notes of one octave, common to all settings */
  struct OctaveNotes {
    /** The lowest voiced note of the octave */
    unsigned firstMidiNote;

    /** The highest voiced note of the octave */
    unsigned lastMidiNote;
  };

  /** The offsets of the notes for one setting */
  struct SettingOffsets {
    /** The offset of all voiced pipes */
    float allPipesOffset = 0.0f;

    /**
     * The octave number (see calcOctaveOfNote()) -> its ramp. An octave that is
     * not here has the ramp 0
     */
    std::map<unsigned, OctaveRamp> octaveRampsByOctave;
  };

  /**
   * The references to all voiced pipes passed to SetVoicedNodes(), each pipe
   * once, in no particular order
   */
  std::vector<VoicedPipeRef> m_VoicedPipeRefs;

  /**
   * The midi note number -> the indices in m_VoicedPipeRefs of the voiced pipes
   * with this note, in ascending order. Filled together with m_VoicedPipeRefs
   * by SetVoicedNodes(), so every index is valid
   */
  std::map<unsigned, std::vector<unsigned>> m_VoicedPipeRefIndicesByMidiNote;

  /** The octave number (see calcOctaveOfNote()) -> its voiced notes */
  std::map<unsigned, OctaveNotes> m_OctaveNotesByOctave;

  /** The offsets of the notes by ChangedSettingSelector */
  std::array<SettingOffsets, N_SETTINGS> m_OffsetsBySetting;

public:
  /** @return true if at least one pipe is voiced */
  bool HasVoicedPipes() const { return !m_VoicedPipeRefs.empty(); }

  /** @return the midi note numbers of the voiced pipes in ascending order */
  std::vector<unsigned> GetVoicedMidiNotes() const;

  /**
   * @param selector the setting
   * @return the offset of all voiced pipes for the setting
   */
  float GetAllPipesOffset(ChangedSettingSelector selector) const {
    return m_OffsetsBySetting[selector].allPipesOffset;
  }

  /**
   * Gives the ramp of an octave of a setting
   * @param selector the setting
   * @param octave the octave number (see calcOctaveOfNote()) of one of the
   *   voiced notes
   * @return the offsets of the first and the last voiced notes of the octave,
   *   both 0 while its handles have not been moved
   */
  OctaveRamp GetOctaveRamp(
    ChangedSettingSelector selector, unsigned octave) const;

private:
  /**
   * Appends the config nodes of the pipes in a subtree, including its root, in
   * the depth-first order. Does not clear the vector
   * @param subtreeRoot the root of the subtree: a pipe, a rank, a windchest or
   *   the organ root
   * @param ioMpPipeNodes the vector to append the pipe nodes to
   */
  static void appendSubtreePipeNodes(
    GOPipeConfigNode &subtreeRoot,
    std::vector<GOPipeConfigNode *> &ioMpPipeNodes);

  /**
   * Takes the current values of the pipe settings that the voicing changes
   * @param pipeConfig the config of a pipe
   * @return the values as they are stored in the config
   */
  static PipeSettings takePipeSettings(const GOPipeConfig &pipeConfig);

  /**
   * Takes one value of every voiced pipe with the midi note and compares them
   * @param midiNote the midi note number, one of GetVoicedMidiNotes()
   * @param fTakePipeValue takes the value from the config node of a pipe
   * @return the value if all voiced pipes with the note have the same one,
   *   empty otherwise
   */
  template <typename T, typename F>
  std::optional<T> TakeCommonValueFromMidiNote(
    unsigned midiNote, F fTakePipeValue) const;

  /**
   * Takes the value of one pipe setting
   * @param pipeConfig the config of a pipe
   * @param selector the setting to take
   * @return the value of the setting
   */
  static float takeSettingValue(
    const GOPipeConfig &pipeConfig, ChangedSettingSelector selector);

  /**
   * Clamps a value of a setting to its allowed range
   * @param selector the setting
   * @param value the value to clamp
   * @return the value clamped to the allowed range of the setting
   */
  static float clampSettingValue(ChangedSettingSelector selector, float value);

  /**
   * Calculates the value that a pipe is stored with: clamped to the allowed
   * range and, for the tone balance, rounded
   * @param selector the setting
   * @param value the value to store
   * @return the stored value
   */
  static float calcStoredValue(ChangedSettingSelector selector, float value);

  /**
   * Applies the value of one pipe setting, clamped to the allowed range. Does
   * nothing if the setting already has this value, so that an unchanged
   * setting neither notifies the sound nor marks the organ modified
   * @param selector the setting to apply
   * @param value the new value of the setting
   * @param ioPipeConfig the config of a pipe to apply the value to
   */
  static void applySettingValue(
    ChangedSettingSelector selector, float value, GOPipeConfig &ioPipeConfig);

  /**
   * Applies the values of the pipe settings that differ from the current ones,
   * so that the unchanged settings neither notify the sound nor mark the organ
   * modified
   * @param settings the values to apply
   * @param ioPipeConfig the config of a pipe to apply the values to
   */
  static void applyPipeSettings(
    const PipeSettings &settings, GOPipeConfig &ioPipeConfig);

  /**
   * Calculates the offset of the pipes of a note
   * @param selector the setting
   * @param midiNote the midi note number, one of GetVoicedMidiNotes()
   * @return the offset of all voiced pipes plus the ramp of the octave
   */
  float CalcNoteOffset(
    ChangedSettingSelector selector, unsigned midiNote) const;

  /** A part of m_VoicedPipeRefIndicesByMidiNote, in ascending note order */
  using PipeRefIndicesByMidiNoteSubmap = std::ranges::subrange<
    std::map<unsigned, std::vector<unsigned>>::const_iterator>;

  /**
   * Takes the voiced values of a setting from the current values of the pipes
   * of the notes:
   *   base = value - offset
   * The offsets and the pipes do not change
   * @param selector the setting
   * @param submap the notes
   * @param isOnlyChanged take only the pipes whose values differ from the ones
   *   that ApplyVoicedValuesToPipeConfigs() would store, so a clamped pipe
   *   keeps its base. Otherwise all pipes are taken
   */
  void TakeVoicedValuesFromPipeConfigs(
    ChangedSettingSelector selector,
    PipeRefIndicesByMidiNoteSubmap submap,
    bool isOnlyChanged);

  /**
   * Applies the voiced values of a setting to the pipes of the notes:
   *   value = base + offset
   * The value is stored clamped and, for the tone balance, rounded
   * (calcStoredValue()). The bases and the offsets do not change. Only the
   * pipes whose values differ are written
   * @param selector the setting
   * @param submap the notes
   * @return the notes that have any pipe changed, in ascending order
   */
  std::vector<unsigned> ApplyVoicedValuesToPipeConfigs(
    ChangedSettingSelector selector,
    PipeRefIndicesByMidiNoteSubmap submap) const;

  /**
   * Sets all offsets of all settings to 0 and takes the bases from the current
   * values of the pipes, so the pipes do not change
   */
  void ResetOffsetsAndTakeBases();

public:
  /**
   * Replaces the voiced pipes with the pipes in the subtrees of the nodes and
   * saves their current settings for IsAnyVoicedPipeModified() and
   * RevertVoicedPipeSettings(). A pipe in several of the subtrees is voiced
   * once. The previously voiced pipes are not reverted: their changes stay,
   * and RevertVoicedPipeSettings() can no longer restore them
   * @param mpSubtreeRoots the roots of the subtrees, not nullptr
   */
  void SetVoicedNodes(const std::vector<GOPipeConfigNode *> &mpSubtreeRoots);

  /**
   * @return true if the settings of any voiced pipe differ from the ones saved
   *   at SetVoicedNodes()
   */
  bool IsAnyVoicedPipeModified() const;

  /**
   * Takes the value of a setting of the voiced pipes with the midi note
   * @param midiNote the midi note number, one of GetVoicedMidiNotes()
   * @param selector the setting to take
   * @return the value if all voiced pipes with the note have the same one,
   *   empty otherwise
   */
  std::optional<float> TakeSettingValueFromMidiNote(
    unsigned midiNote, ChangedSettingSelector selector) const;

  /**
   * Takes the effective tone balance of the voiced pipes with the midi note:
   * the own tone balance of a pipe or, if it is 0, the one inherited from its
   * rank, windchest or the organ
   * @param midiNote the midi note number, one of GetVoicedMidiNotes()
   * @return the value if all voiced pipes with the note have the same one,
   *   empty otherwise
   */
  std::optional<int> TakeEffectiveToneBalanceFromMidiNote(
    unsigned midiNote) const;

  /**
   * Applies the value of a setting to every voiced pipe with the midi note. The
   * bases of the pipes for this setting are taken so that they keep this value
   * with the current offsets: the note stays where it is set when a handle
   * moves
   * @param midiNote the midi note number, one of GetVoicedMidiNotes()
   * @param selector the setting to apply
   * @param value the new value, clamped to the allowed range
   */
  void ApplySettingValueToMidiNote(
    unsigned midiNote, ChangedSettingSelector selector, float value);

  /**
   * Merges the offsets of a setting into the bases of the pipes and returns all
   * handles of the setting to 0 without changing the pipes:
   *   base = base + offset
   * The bases stay neither clamped nor rounded, so a pipe clamped with the old
   * offsets stays at the limit until a handle moves it back by more than its
   * excess. The other settings are not touched
   * @param selector the setting
   */
  void MergeOffsetsIntoBases(ChangedSettingSelector selector);

  /**
   * Changes the offset of all voiced pipes for a setting. They get their bases
   * plus the new offsets of their notes, clamped to the allowed range
   * @param selector the setting
   * @param offset the new offset of all voiced pipes
   * @return the notes that have any pipe changed, in ascending order
   */
  std::vector<unsigned> ApplyAllPipesOffsetToPipeConfigs(
    ChangedSettingSelector selector, float offset);

  /**
   * Changes the ramp of an octave for a setting. The offset of a voiced note of
   * the octave changes linearly from firstNoteOffset at its first voiced note
   * to lastNoteOffset at its last one. The only voiced note of an octave gets
   * the sum of both
   * @param selector the setting
   * @param octave the octave number (see calcOctaveOfNote()) of one of the
   *   voiced notes
   * @param octaveRamp the new ramp of the octave
   * @return the notes that have any pipe changed, in ascending order
   */
  std::vector<unsigned> ApplyOctaveRampToPipeConfigs(
    ChangedSettingSelector selector,
    unsigned octave,
    const OctaveRamp &octaveRamp);

  /**
   * Takes the voiced values of all settings from the pipe configs of the notes
   * changed outside of the voicing (Apply or Default in the Pipes tab, another
   * voicing). Only the changed pipes are taken, so a clamped pipe keeps its
   * base
   * @param midiNotes the notes. The notes that are not voiced are ignored
   */
  void TakeChangedVoicedValuesFromPipeConfigs(
    const std::vector<unsigned> &midiNotes);

  /** Like TakeChangedVoicedValuesFromPipeConfigs(), for all voiced notes */
  void TakeAllChangedVoicedValuesFromPipeConfigs();

  /**
   * Reverts the settings of the voiced pipes to the ones saved at
   * SetVoicedNodes(). Only the differing settings are applied, so that the
   * unchanged ones neither notify the sound nor mark the organ modified. The
   * handles of all settings return to 0 and the bases are taken from the
   * restored values
   */
  void RevertVoicedPipeSettings();
};

#endif /* GOPIPEVOICING_H */
