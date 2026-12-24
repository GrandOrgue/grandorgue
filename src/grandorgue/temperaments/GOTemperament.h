/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTEMPERAMENT_H
#define GOTEMPERAMENT_H

#include <wx/string.h>

class GOTemperament {
protected:
  wxString m_Group;
  wxString m_GroupTitle;
  wxString m_Name;
  wxString m_Title;

private:
  bool
    m_IsTemperamentOriginalBased; // Decides the base for GetOffset(): Original
                                  // temperament or Equal temperament

public:
  GOTemperament(
    wxString name, wxString group = wxEmptyString, bool isOriginalBased = true);
  GOTemperament(
    wxString name,
    wxString title,
    wxString group,
    wxString groupTitle,
    bool isOriginalBased = true);
  virtual ~GOTemperament();

  wxString GetName() const;
  wxString GetTitle() const;
  wxString GetGroup() const;
  wxString GetGroupTitle() const;
  bool IsTemperamentOriginalBased() const {
    return m_IsTemperamentOriginalBased;
  }

  /**
   * The number of the first note numbers whose offsets may change while the
   * temperament is selected (an external tuning source), so they have to be
   * re-read periodically. Any higher note number has the offset of one of
   * them
   * @return the number of the live notes, 0 if the offsets never change
   */
  virtual unsigned GetNLiveNotes() const { return 0; }

  /**
   * Whether the offsets may change while the temperament is selected
   * @return true if the temperament has live notes
   */
  bool IsLive() const { return GetNLiveNotes() > 0; }

  /**
   * Whether the pitch corrections of the organ and windchest levels apply
   * under the temperament. They do not if it sets the pitch of the whole
   * organ itself (an external tuning source); those of the rank and pipe
   * levels always apply. An original-based temperament always applies them
   * @return true if the organ and windchest pitch corrections apply
   */
  virtual bool ShouldApplyWindchestPitchCorrections() const { return true; }

  /**
   * A short text on the current state of the temperament, shown after its
   * title in the temperament label of the organ (e.g. whether an external
   * tuning source is running)
   * @return the status text, empty if the temperament has no state
   */
  virtual wxString GetStatus() const { return wxEmptyString; }

  /**
   * The offset of a pipe is its deviation from the original temperament for an
   * original-based temperament, otherwise from the equal temperament. It may
   * depend on the octave of the note, not only on its pitch class
   * @param noteNumber the MIDI note number of the pipe
   * @return the offset of the pipe in cents
   */
  virtual float GetOffset(unsigned noteNumber) const;
};

#endif
