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
class wxCheckBox;
class wxChoice;
class wxContextMenuEvent;
class wxScrolledWindow;
class wxSizer;
class wxSlider;
class wxSpinCtrlDouble;
class wxStaticText;
class wxWindow;

class GOAdditionalSizeKeeper;
class GODialogSizeSet;
class GOPipeConfigNode;

/**
 * A modeless voicing window for the pipes below the selected ranks,
 * windchests or organ. Every control change is written to the pipes at once
 * (see GOPipeVoicing), so held notes are heard changing while a slider moves.
 * There is no Apply: Revert restores the values at the opening of the window.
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
 *
 * The "All pipes" slider and the two quick sliders of every octave are
 * handles. A pipe sounds at its base plus the offset of its note, clamped to
 * the allowed range (see GOPipeVoicing). The offset of a note is the "All
 * pipes" handle plus the quick handles of its octave: the left one weighs the
 * first note the most and the last one not at all, the right one the other way
 * round, so they tilt the octave around the opposite end. A handle returned to
 * 0 restores the pipes exactly, even if they were clamped meanwhile. A note set
 * directly with its slider or spin control keeps the set value and moves from
 * it with the handles. Handles ticked with the check boxes under them are moved
 * together with the neighbouring ticked handles, so that an octave or a whole
 * register can be moved at once. The handles never follow the notes.
 *
 * Every setting has its own handles: choosing another setting shows its
 * handles and loses the handles of the previous one. "Center handles" merges
 * the handles of the shown setting into the pipes' bases and returns them to 0
 * without changing the pipes.
 *
 * This window only maps the slider steps to the values and keeps the shown
 * setting, the layout and the links: the handles, the bases and the pipes are
 * kept by GOPipeVoicing.
 *
 * The octaves are stacked vertically or placed side by side. The right-click
 * menu of the note area switches them, and the choice is kept together with
 * the size of the window.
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
    /** The octave number as in GOPipeVoicing */
    unsigned octave;
    /** The handle that weighs the first note the most */
    wxSlider *pLeftQuick;
    /** The handle that weighs the last note the most */
    wxSlider *pRightQuick;
    /** Link the handle with the neighbouring ticked handles */
    wxCheckBox *pLeftLink;
    wxCheckBox *pRightLink;
  };

  GOPipeVoicing m_Voicing;
  /** The setting that the window shows and changes */
  GOPipeVoicing::ChangedSettingSelector m_Setting;
  /** Called when the window is closed, before it is destroyed */
  std::function<void(GOVoicingDialog &)> f_OnHidden;
  /**
   * Called after the user has changed the pipes in this window, so that the
   * other voicing windows can show the new values
   */
  std::function<void(GOVoicingDialog &, const std::vector<unsigned> &)>
    f_OnPipesChanged;
  /**
   * True while the controls are being updated from the pipes, so that they do
   * not write back
   */
  bool m_IsRefreshing;

  wxChoice *p_SettingChoice;
  wxSlider *p_MasterSlider;
  wxSpinCtrlDouble *p_MasterSpin;
  wxButton *p_RevertButton;
  /** The scrolled window with the notes and the octave handles */
  wxScrolledWindow *p_NoteScroll;
  /** Are the octaves side by side? Otherwise they are stacked vertically */
  bool m_IsHorizontalLayout;
  std::vector<NoteControls> m_NoteControls;
  /** The midi note number -> the index in m_NoteControls */
  std::map<unsigned, unsigned> m_NoteControlIndicesByMidiNote;
  std::vector<OctaveControls> m_OctaveControls;

  /**
   * Creates the setting choice and the controls of the "All pipes" handle
   * @return the sizer with the controls
   */
  wxSizer *CreateTopRow();
  /**
   * Creates the slider, spin control and label for every voiced note, and the
   * quick ramp sliders for every octave. They are placed as
   * m_IsHorizontalLayout says
   * @param pParent the scrolled window that gets the controls
   */
  void CreateNoteControls(wxWindow *pParent);
  /**
   * Recreates the note controls with another layout. The handles, the links
   * and the shown notes are kept
   * @param isHorizontal place the octaves side by side
   */
  void SetHorizontalLayout(bool isHorizontal);
  /** Shows the menu that switches the layout of the octaves */
  void OnLayoutContextMenu(wxContextMenuEvent &event);

  /**
   * @param midiNote one of the voiced notes
   * @return what the controls of the note should show now
   */
  NoteDisplay TakeNoteDisplay(unsigned midiNote) const;

  /** Sets the ranges of all sliders and spin controls for m_Setting */
  void ApplySettingLimits();
  /** Enables Revert only if some voiced pipe differs from the opening */
  void UpdateRevertButton();
  /**
   * Shows the display on the controls of the note. Only the controls that
   * show something else are written
   * @param noteControlI the index in m_NoteControls
   * @param display what to show
   * @param pSource the control that the user is using now. It is not touched.
   *   nullptr if none
   */
  void ShowNoteDisplay(
    unsigned noteControlI,
    const NoteDisplay &display,
    const wxWindow *pSource = nullptr);
  /**
   * Updates the controls of the note if they show another value than the
   * pipes have
   * @param noteControlI the index in m_NoteControls
   * @param pSource the control that the user is using now. It is not touched.
   *   nullptr if none
   */
  void RefreshNote(unsigned noteControlI, const wxWindow *pSource = nullptr);
  /**
   * Shows the notes of all controls as the pipes have them now. The pipes are
   * not taken as new bases, unlike RefreshAll()
   */
  void ShowAllNotes();
  /**
   * Shows the notes as the pipes have them now. The pipes are not taken as new
   * bases, unlike RefreshMidiNotes()
   * @param midiNotes the notes to show. The notes that are not voiced here are
   *   ignored
   */
  void ShowMidiNotes(const std::vector<unsigned> &midiNotes);
  /** Shows the values of the handles of GOPipeVoicing on the controls */
  void ShowHandles();

  /**
   * Tells the other voicing windows that the pipes with the midi notes have
   * been changed here
   * @param midiNotes the changed notes
   */
  void NotifyPipesChanged(const std::vector<unsigned> &midiNotes);

  /** Another setting is chosen: changes the ranges and shows its values */
  void OnSettingChanged();
  /** Returns the handles of the shown setting to 0 without changing the pipes
   */
  void OnCenterHandles();
  /** Moves the master handle */
  void OnMasterChanged(double value);
  /**
   * Sets the pipes of one note
   * @param noteControlI the index in m_NoteControls
   * @param value the new value
   * @param pSource the control that the user has changed
   */
  void OnNoteChanged(
    unsigned noteControlI, double value, const wxWindow *pSource);
  /**
   * Moves a quick handle and the linked handles by the same number of slider
   * steps
   * @param octaveI the index in m_OctaveControls
   * @param isRight the right handle has been moved
   */
  void OnQuickChanged(unsigned octaveI, bool isRight);
  /**
   * Restores the values of the pipes from the opening of the window and returns
   * the handles of all settings to 0
   */
  void OnRevert();

protected:
  void OnHide() override;
  void ApplyAdditionalSizes(const GOAdditionalSizeKeeper &sizeKeeper) override;
  void CaptureAdditionalSizes(
    GOAdditionalSizeKeeper &sizeKeeper) const override;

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

  /**
   * Shows all the notes after the pipes have been changed elsewhere: the
   * pipes that are not where the handles put them get new bases
   */
  void RefreshAll();

  /**
   * Shows the notes after the pipes have been changed elsewhere like
   * RefreshAll(). The notes that are not voiced here are ignored
   * @param midiNotes the changed notes
   */
  void RefreshMidiNotes(const std::vector<unsigned> &midiNotes);
};

#endif /* GOVOICINGDIALOG_H */
