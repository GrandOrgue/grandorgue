/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GODIALOGCLOSER_H
#define GODIALOGCLOSER_H

#include <wx/dialog.h>
#include <wx/event.h>

/*
 * A class that can do additional actions on hiding a dialog window
 * - Automatically EndModal()
 * - Automatically destroy
 */

class GODialogCloser {
private:
  wxDialog *p_dialog;

  bool m_AutoDestroyable = false;
  virtual void OnShow(wxShowEvent &event);

protected:
  /**
   * If the dialog is called modally then calls EndModal with the retcode
   * specified Otherwise simple closes the dialog window. It may cause
   * destroying the dialog
   */
  void CloseAdvanced(int retCode = wxID_CANCEL);

  virtual void OnCloseWindow(wxCloseEvent &event);
  virtual void OnShow();
  virtual void OnHide();

public:
  GODialogCloser(wxDialog *pDlg);

  /**
   * Shows the dialog non-modally and raises it. If the dialog is already
   * shown, only raises it: wxDialog::Show(true) would send wxInitDialogEvent
   * again and so reload the dialog's data, discarding unapplied changes.
   *
   * A dialog that is shown modally (ShowModalAdvanced()) must not be shown
   * with ShowAdvanced() while it is still modal.
   * @param isAutoDestroyable if the dialog should be destroyed on hiding
   * @return true if the dialog has been shown by this call, false if it was
   *   already shown
   */
  virtual bool ShowAdvanced(bool isAutoDestroyable = true);

  virtual int ShowModalAdvanced(bool isAutoDestroyable = false);
};

#endif /* GODIALOGCLOSER_H */
