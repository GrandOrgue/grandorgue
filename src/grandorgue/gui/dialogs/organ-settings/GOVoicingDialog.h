/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOVOICINGDIALOG_H
#define GOVOICINGDIALOG_H

#include <functional>
#include <map>
#include <set>
#include <vector>

#include "gui/dialogs/common/GOSimpleDialog.h"
#include "model/pipe-config/GOPipeVoicing.h"

class wxButton;
class wxChoice;
class wxSizer;
class wxSlider;
class wxSpinCtrlDouble;
class wxStaticText;
class wxWindow;

class GODialogSizeSet;
class GOPipeConfigNode;

/**
 * A modeless voicing window for the pipes below the selected ranks,
 * windchests or organ. Every control change is written to the pipes at once
 * (see GOPipeVoicing), so held notes are heard changing while a slider moves.
 * There is no Apply: Reset restores the values at the opening of the window.
 * The changes stay in the organ model when the window is closed. They are
 * written to the settings file together with the other organ settings, by the
 * Save button of the Organ settings dialog.
 *
 * The window shows and changes the own settings of the pipes. They work on top
 * of the values set on the rank, the windchest and the organ in the Pipes tab
 * of the Organ settings: the gain and the tunings of a pipe are added to the
 * inherited ones. A tone balance of 0 means that the pipe inherits it, so the
 * window shows the inherited value and marks it as inherited until the pipe
 * gets an own tone balance.
 */
class GOVoicingDialog : public GOSimpleDialog {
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
    wxSlider *pSlider;
    wxSpinCtrlDouble *pSpin;
    wxStaticText *pInheritedLabel;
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
    wxSlider *pLeftQuick;
    wxSlider *pRightQuick;
  };

  GOPipeVoicing m_Voicing;
  /** Called when the window is closed, before it is destroyed */
  std::function<void(GOVoicingDialog &)> f_OnHidden;
  /**
   * Called after the user has changed the pipes in this window, so that the
   * other voicing windows can show the new values
   */
  std::function<void(GOVoicingDialog &, const std::vector<unsigned> &)>
    f_OnPipesChanged;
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
  std::vector<NoteControls> m_NoteControls;
  /** The midi note number -> the index in m_NoteControls */
  std::map<unsigned, unsigned> m_NoteControlIndicesByMidiNote;
  std::vector<OctaveControls> m_OctaveControls;

  /**
   * Creates the setting choice and the MSTR controls
   * @return the sizer with the controls
   */
  wxSizer *CreateTopRow();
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
  /** Enables Reset only if some voiced pipe differs from the opening */
  void UpdateResetButton();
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

  /**
   * Tells the other voicing windows that the pipes with the midi notes have
   * been changed here
   * @param midiNotes the changed notes
   */
  void NotifyPipesChanged(const std::vector<unsigned> &midiNotes);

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

protected:
  void OnHide() override;

public:
  /**
   * @param pParent the parent window. The dialog is destroyed with it
   * @param dialogSizes keeps the size of the window between sessions. Every
   *   selection keeps its own size
   * @param mpNodes the voiced config nodes. They name the window
   * @param fOnHidden called when the window is closed, before it is destroyed
   * @param fOnPipesChanged called after the user has changed the pipes here
   */
  GOVoicingDialog(
    wxWindow *pParent,
    GODialogSizeSet &dialogSizes,
    const std::set<GOPipeConfigNode *> &mpNodes,
    const std::function<void(GOVoicingDialog &)> &fOnHidden,
    const std::function<void(GOVoicingDialog &, const std::vector<unsigned> &)>
      &fOnPipesChanged);

  /** Reads all the controls from the pipes */
  void RefreshAll();

  /**
   * Updates the controls of the notes after the pipes have been changed
   * elsewhere. The notes that are not voiced here are ignored
   * @param midiNotes the changed notes
   */
  void RefreshMidiNotes(const std::vector<unsigned> &midiNotes);
};

#endif /* GOVOICINGDIALOG_H */
