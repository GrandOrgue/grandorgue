/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOVOICINGDIALOG_H
#define GOVOICINGDIALOG_H

#include <functional>
#include <vector>

#include <wx/dialog.h>

#include "model/pipe-config/GOPipeVoicing.h"

class wxButton;
class wxChoice;
class wxCloseEvent;
class wxPanel;
class wxSlider;
class wxSpinCtrlDouble;
class wxStaticText;
class wxWindow;

class GOPipeConfigNode;

/**
 * A modeless voicing window for the pipes below the selected ranks,
 * windchests or organ. Every control change is written to the pipes at once
 * (see GOPipeVoicing), so held notes are heard changing while a slider moves.
 * There is no Apply: Reset restores the values at the opening of the window,
 * Save writes the settings file and closes the window.
 *
 * The window shows and changes the own settings of the pipes. They work on top
 * of the values set on the rank, the windchest and the organ in the Pipes tab
 * of the Organ settings: the gain and the tunings of a pipe are added to the
 * inherited ones. A tone balance of 0 means that the pipe inherits it, so the
 * window shows the inherited value and marks it as inherited until the pipe
 * gets an own tone balance.
 */
class GOVoicingDialog : public wxDialog {
private:
  /** What the controls of a note show */
  struct NoteDisplay {
    /** The pipes of the note have different values, so no value is shown */
    bool isMixed;
    /** The shown tone balance is inherited by the pipes of the note */
    bool isInherited;
    /** The value that the slider and the spin control show */
    double value;

    bool operator==(const NoteDisplay &) const = default;
  };

  /** The controls of one note */
  struct NoteControls {
    unsigned midiNoteNumber;
    unsigned octaveI;
    wxSlider *p_Slider;
    wxSpinCtrlDouble *p_Spin;
    wxStaticText *p_InheritedLabel;
    /** What the controls show now. Any change forces an update */
    NoteDisplay shownDisplay;
    /** Is shownDisplay valid? Not valid forces an update */
    bool isShownDisplayValid;
  };

  /**
   * The quick ramp controls of the octave that is made of
   * m_NoteControls[firstNoteControlI .. firstNoteControlI + nNoteControls)
   */
  struct OctaveControls {
    unsigned firstNoteControlI;
    unsigned nNoteControls;
    wxSlider *p_LeftQuick;
    wxSlider *p_RightQuick;
  };

  GOPipeVoicing m_Voicing;
  std::function<bool()> f_SaveSettings;
  GOPipeVoicing::ChangedSettingSelector m_Setting;
  /**
   * True while the controls are being updated from the pipes, so that they do
   * not write back
   */
  bool m_IsRefreshing;

  wxChoice *p_SettingChoice;
  wxSlider *p_MasterSlider;
  wxSpinCtrlDouble *p_MasterSpin;
  wxButton *p_ResetButton;
  wxButton *p_SaveButton;
  std::vector<NoteControls> m_NoteControls;
  std::vector<OctaveControls> m_OctaveControls;

  /**
   * Creates the setting choice and the MSTR controls
   * @param pPanel the parent of the controls
   */
  void CreateTopRow(wxPanel *pPanel);
  /**
   * Creates the slider, spin control and label for every voiced note, and the
   * quick ramp sliders for every octave
   * @param pParent the scrolled window that gets the controls
   */
  void CreateNoteControls(wxWindow *pParent);

  /**
   * @param midiNote one of the voiced notes
   * @return what the controls of the note should show now
   */
  NoteDisplay TakeNoteDisplay(unsigned midiNote) const;

  /** Sets the ranges of all sliders and spin controls for m_Setting */
  void ApplySettingLimits();
  /** Reads all the controls from the pipes */
  void RefreshAll();
  /**
   * Updates the controls of the note if they show another value than the
   * pipes have
   * @param noteControlI the index in m_NoteControls
   * @param pSource the control that the user is using now. It is not touched.
   *   nullptr if none
   */
  void RefreshNote(unsigned noteControlI, const wxWindow *pSource = nullptr);
  /**
   * Moves the quick ramp sliders of the octave to the values of its first and
   * last notes
   * @param octaveI the index in m_OctaveControls
   */
  void RefreshQuick(unsigned octaveI);

  /** Another setting is chosen: changes the ranges and shows its values */
  void OnSettingChanged();
  /** Sets all voiced pipes to one value */
  void OnMasterChanged(double value);
  /**
   * Sets the pipes of one note
   * @param noteControlI the index in m_NoteControls
   * @param value the new value
   * @param pSource the control that the user has changed
   */
  void OnNoteChanged(
    unsigned noteControlI, double value, const wxWindow *pSource);
  /** Sets the notes of the octave to a linear ramp between the two sliders */
  void OnQuickChanged(unsigned octaveI);
  /** Restores the values of the pipes from the opening of the window */
  void OnReset();
  /** Saves the settings file and closes the window */
  void OnSave();
  /** Asks what to do with unsaved changes, then closes or vetoes */
  void OnCloseWindow(wxCloseEvent &event);

public:
  /**
   * @param pParent the parent window. The dialog is destroyed with it
   * @param mpNodes the selected config nodes. The first one names the window
   * @param fSaveSettings writes the settings file; returns true on success
   */
  GOVoicingDialog(
    wxWindow *pParent,
    const std::vector<GOPipeConfigNode *> &mpNodes,
    const std::function<bool()> &fSaveSettings);
};

#endif /* GOVOICINGDIALOG_H */
