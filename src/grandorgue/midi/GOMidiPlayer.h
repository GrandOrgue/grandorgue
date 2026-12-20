/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOMIDIPLAYER_H
#define GOMIDIPLAYER_H

#include <wx/string.h>
#include <wx/timer.h>

#include <optional>
#include <vector>

#include "config/GOConfig.h"
#include "control/GOElementCreator.h"
#include "control/GOLabelControl.h"
#include "midi/GOMidiPlayerContent.h"

#include "GOTime.h"
#include "GOTimerCallback.h"

class GOMidiSystem;
class GOMidiMap;
class GOMidiEvent;
class GOMidiFileReader;
class GOOrganController;
class GOTimer;

class GOMidiPlayer : public GOElementCreator, private GOTimerCallback {
private:
  GOConfig &r_Config;
  GOMidiMap &r_MidiMap;
  GOTimer &r_timer;
  GOMidiSystem *p_midi;
  GOMidiPlayerContent m_content;
  wxString m_FileName;
  GOLabelControl m_PlayingTime;
  GOTime m_Start;
  unsigned m_PlayingSeconds;
  float m_Speed;
  bool m_IsPlaying;
  bool m_Pause;
  unsigned m_DeviceID;

  void ButtonStateChanged(int id, bool newState) override;

  /**
   * Decides which MIDI channel mapping scheme to use for a MIDI file, asking
   * chooseMapping if the file lacks a native header and asking is enabled in
   * settings.
   * @param events the MIDI events read from the file, in time order
   * @param midiInputNumbers see GOMidiPlayerContent::computeManualChannels()
   * @param chooseMapping see LoadFile()
   * @return the mapping to use, or std::nullopt if the user cancelled
   */
  std::optional<GOConfig::MidiFileChannelMapping> DetermineMappingMode(
    const std::vector<GOMidiEvent> &events,
    const std::vector<int> &midiInputNumbers,
    const GOConfig::MidiChannelMappingChooser &chooseMapping);

  void UpdateDisplay();

  /**
   * Set the buttons and the display to the initial state
   */
  void ResetUI();
  /**
   * Send midi event to the organ
   * @param event the event to process
   */
  void PlayMidiEvent(const GOMidiEvent &e);
  void HandleTimer() override;

public:
  GOMidiPlayer(GOOrganController *organController);
  ~GOMidiPlayer();

  /**
   * Set up for playing any midi
   * @param pMidi - a pointer to the midi engine
   */
  void Setup(GOMidiSystem *pMidi) { p_midi = pMidi; }

  /**
   * Loads a MIDI file for playback.
   * @param filename the MIDI file to load
   * @param hasPedal see GOMidiPlayerContent::computeManualChannels()
   * @param midiInputNumbers see GOMidiPlayerContent::computeManualChannels()
   * @param chooseMapping asks which channel mapping scheme to use if
   *   filename lacks GrandOrgue's own setup header; not called if asking is
   *   disabled in settings
   */
  void LoadFile(
    const wxString &filename,
    bool hasPedal,
    const std::vector<int> &midiInputNumbers,
    const GOConfig::MidiChannelMappingChooser &chooseMapping);
  bool IsLoaded();

  void Play();
  void Pause();
  void StopPlaying();
  bool IsPlaying();
  bool IsPaused() const { return m_IsPlaying && m_Pause; }

  /** @return the path of the loaded MIDI file, or empty if none loaded */
  const wxString &GetFileName() const { return m_FileName; }
  /** @return the total playing time of the loaded file in milliseconds */
  GOTime GetLengthMs() const { return m_content.GetLengthMs(); }
  /** @return the current playing position in milliseconds */
  GOTime GetPositionMs() const;

  void Load(GOConfigReader &cfg) override;
  GOEnclosure *GetEnclosure(const wxString &name, bool is_panel) override;
  GOLabelControl *GetLabelControl(const wxString &name, bool is_panel) override;

  /**
   * Clean up. Playing will be impossible until Setup is called
   */
  void Cleanup();
};

#endif
