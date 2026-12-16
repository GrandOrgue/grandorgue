/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#ifndef GOREMOTEHANDLER_H
#define GOREMOTEHANDLER_H

#include "GOHttpServer.h"

class GOGuiOrgan;
class GOGUIPanel;

/**
 * Serves the remote home page and the pages of the currently loaded organ
 * panels.
 */
class GORemoteHandler : public GOHttpHandler {
private:
  GOGuiOrgan *p_GuiOrgan = nullptr;

  void serveHomePage(GOHttpResponse &response);
  void servePanelPage(const GOGUIPanel &panel, GOHttpResponse &response);

public:
  GORemoteHandler();

  /**
   * Sets the organ whose panels are served
   * @param pGuiOrgan the currently loaded organ or nullptr
   */
  void SetGuiOrgan(GOGuiOrgan *pGuiOrgan) { p_GuiOrgan = pGuiOrgan; }

  bool HandleHttpRequest(
    const GOHttpRequest &request, GOHttpResponse &response) override;
};

#endif
