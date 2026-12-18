/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOGUIPANELVIEW_H
#define GOGUIPANELVIEW_H

#include <wx/scrolwin.h>

#include "gui/document-base/GODocumentView.h"

class wxTopLevelWindow;

class GOGUIControl;
class GOGUIPanel;
class GOGUIPanelWidget;

class GOGUIPanelView : public wxScrolledWindow, public GODocumentView {
private:
  GOGUIPanelWidget *m_panelwidget;
  GOGUIPanel *m_panel;
  wxTopLevelWindow *m_TopWindow;
  // true if the view is placed inside the main window instead of its own frame
  bool m_IsEmbedded;
  // the panel size at 100% scaling
  wxSize m_NaturalSize;
  wxSize m_Scroll;

  /**
   * Initializes the members only. The public constructor and createEmbedded()
   * finish the initialization
   * @param isEmbedded whether the view is placed inside the main window
   */
  GOGUIPanelView(
    GODocumentBase *doc,
    GOGUIPanel *panel,
    wxTopLevelWindow *topWindow,
    bool isEmbedded);
  /** Sets up a view placed inside the main window */
  void InitEmbedded();

  void OnSize(wxSizeEvent &event);
  void OnCharHook(wxKeyEvent &e);

public:
  GOGUIPanelView(
    GODocumentBase *doc, GOGUIPanel *panel, wxTopLevelWindow *parent);
  ~GOGUIPanelView();

  // creates a PanelView as a child of the main window (no own frame).
  // The main window is responsible for placing it into its layout
  static GOGUIPanelView *createEmbedded(
    GODocumentBase *doc, GOGUIPanel *panel, wxTopLevelWindow *mainWindow);

  bool IsEmbedded() const { return m_IsEmbedded; }
  // the size of the panel at 100% scaling
  const wxSize &GetNaturalSize() const { return m_NaturalSize; }

  void AddEvent(GOGUIControl *control);

  // creates a PanelView and a wxFrame filled with this PanelView
  static GOGUIPanelView *createWithFrame(
    GODocumentBase *doc, GOGUIPanel *panel);
  void SyncState();

  void Raise();
  bool Destroy();
  void RemoveView();

  DECLARE_EVENT_TABLE()
};

#endif
