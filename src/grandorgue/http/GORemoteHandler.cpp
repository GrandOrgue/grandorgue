/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#include "GORemoteHandler.h"

#include <string>

#include <nlohmann/json.hpp>
#include <wx/strconv.h>

#include "control/GOButtonControl.h"
#include "gui/GOGuiOrgan.h"
#include "gui/panels/GOGUIControl.h"
#include "gui/panels/GOGUIPanel.h"

static const char *const HTML_STYLE
  = "<style>"
    "body{font-family:sans-serif;margin:1rem;background:#f5f5f5;color:#222}"
    "h1{font-size:1.4rem}"
    "a{color:#14532d}"
    ".buttons{display:grid;grid-template-columns:repeat(auto-fill,"
    "minmax(8rem,1fr));gap:.5rem}"
    "button{padding:.75rem;font-size:1rem;border:1px solid #888;"
    "border-radius:.4rem;background:#fff;cursor:pointer}"
    "button.on{background:#4ade80;color:#052e16}"
    "button:disabled{opacity:.5;cursor:default}"
    "</style>";

static std::string toUtf8(const wxString &str) {
  return std::string(str.ToStdString(wxConvUTF8));
}

static std::string escapeHtml(const std::string &str) {
  std::string res;

  for (char c : str) {
    switch (c) {
    case '&':
      res += "&amp;";
      break;
    case '<':
      res += "&lt;";
      break;
    case '>':
      res += "&gt;";
      break;
    case '"':
      res += "&quot;";
      break;
    case '\'':
      res += "&#39;";
      break;
    default:
      res += c;
    }
  }
  return res;
}

static std::string encodeUrlPath(const std::string &str, bool isKeepSlash) {
  static const char *const HEX = "0123456789ABCDEF";
  std::string res;

  for (unsigned char c : str) {
    const bool isUnreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
      || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~'
      || (isKeepSlash && c == '/');

    if (isUnreserved)
      res += (char)c;
    else {
      res += '%';
      res += HEX[c >> 4];
      res += HEX[c & 0x0F];
    }
  }
  return res;
}

static void setHttpError(
  GOHttpResponse &response,
  int status,
  const std::string &code,
  const std::string &message) {
  nlohmann::json json;

  json["error"]["code"] = code;
  json["error"]["message"] = message;
  response.SetStatus(status);
  response.SetBody(json.dump());
}

GORemoteHandler::GORemoteHandler() {}

void GORemoteHandler::serveHomePage(GOHttpResponse &response) {
  const GOOrganController *pController
    = p_GuiOrgan ? p_GuiOrgan->GetOrganController() : nullptr;
  const std::string organName
    = pController ? toUtf8(pController->GetOrganName()) : "";
  std::string html = "<!doctype html><html><head><meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" "
                     "content=\"width=device-width,initial-scale=1\">"
                     "<title>GrandOrgue Remote</title>";
  const char *const CSS = HTML_STYLE;

  html += CSS;
  html += "</head><body><h1>GrandOrgue Remote</h1>";
  if (pController)
    html += "<p>Organ: <strong>" + escapeHtml(organName) + "</strong></p>";
  else
    html += "<p>No organ is loaded.</p>";
  const unsigned nPanels = p_GuiOrgan ? p_GuiOrgan->GetPanelCount() : 0;

  if (nPanels) {
    html += "<h2>Panels</h2><ul>";
    for (unsigned panelI = 0; panelI < nPanels; panelI++) {
      const GOGUIPanel *pPanel = p_GuiOrgan->GetPanel(panelI);
      const std::string name = toUtf8(pPanel->GetName());

      html += "<li><a href=\"/ui/panels/" + encodeUrlPath(name, false) + "\">"
        + escapeHtml(name) + "</a></li>";
    }
    html += "</ul>";
  }
  html += "</body></html>";
  response.SetBody(html, "text/html; charset=utf-8");
}

void GORemoteHandler::servePanelPage(
  const GOGUIPanel &panel, GOHttpResponse &response) {
  const std::string panelName = toUtf8(panel.GetName());
  std::string html = "<!doctype html><html><head><meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" "
                     "content=\"width=device-width,initial-scale=1\">"
                     "<title>"
    + escapeHtml(panelName) + " - GrandOrgue Remote</title>";
  const char *const CSS = HTML_STYLE;

  html += CSS;
  html += "</head><body><p><a href=\"/\">&larr; Home</a></p><h1>"
    + escapeHtml(panelName) + "</h1><div class=\"buttons\">";
  for (const GOGUIControl *pGuiControl : panel.GetControls()) {
    const GOButtonControl *pButton
      = dynamic_cast<const GOButtonControl *>(pGuiControl->GetControl());

    if (pButton) {
      const std::string path = toUtf8(pButton->GetPath());
      const std::string name = toUtf8(pButton->GetName());
      const std::string apiPath = "/api/" + encodeUrlPath(path, true);

      html += "<button class=\"btn\" data-path=\"" + escapeHtml(apiPath)
        + "\" data-pushbutton=\"" + (pButton->IsPushbutton() ? "1" : "0")
        + "\"";
      if (pButton->IsReadOnly())
        html += " disabled";
      html += ">" + escapeHtml(name) + "</button>";
    }
  }
  html += "</div><script>"
          "const btns = [...document.querySelectorAll('.btn')];"
          "const refresh = async (btn) => {"
          "  try {"
          "    const r = await fetch(btn.dataset.path);"
          "    if (!r.ok) return;"
          "    const j = await r.json();"
          "    btn.classList.toggle('on', !!j.isEngaged);"
          "  } catch (e) {}"
          "};"
          "btns.forEach(btn => {"
          "  refresh(btn);"
          "  btn.addEventListener('click', async () => {"
          "    if (btn.disabled) return;"
          "    try {"
          "      const r0 = await fetch(btn.dataset.path);"
          "      const j0 = r0.ok ? await r0.json() : {};"
          "      const want = btn.dataset.pushbutton === '1'"
          "        ? true : !j0.isEngaged;"
          "      await fetch(btn.dataset.path, {"
          "        method: 'PUT',"
          "        headers: {'Content-Type': 'application/json'},"
          "        body: JSON.stringify({isEngaged: want})"
          "      });"
          "      refresh(btn);"
          "    } catch (e) {}"
          "  });"
          "});"
          "if (btns.length)"
          "  setInterval(() => btns.forEach(refresh), 1000);"
          "</script></body></html>";
  response.SetBody(html, "text/html; charset=utf-8");
}

bool GORemoteHandler::HandleHttpRequest(
  const GOHttpRequest &request, GOHttpResponse &response) {
  const std::string &method = request.GetMethod();
  const std::string &path = request.GetPath();
  bool isHandled = true;

  if (method != "GET") {
    setHttpError(
      response, 405, "METHOD_NOT_ALLOWED", "Only GET is allowed here");
  } else if (path == "/" || path == "/ui" || path == "/ui/") {
    serveHomePage(response);
  } else if (path == "/ui/panels" || path == "/ui/panels/") {
    serveHomePage(response);
  } else if (path.rfind("/ui/panels/", 0) == 0) {
    const std::string name = path.substr(11);
    const unsigned nPanels = p_GuiOrgan ? p_GuiOrgan->GetPanelCount() : 0;
    bool isFound = false;

    for (unsigned panelI = 0; panelI < nPanels; panelI++) {
      const GOGUIPanel *pPanel = p_GuiOrgan->GetPanel(panelI);

      if (toUtf8(pPanel->GetName()) == name && !isFound) {
        servePanelPage(*pPanel, response);
        isFound = true;
      }
    }
    if (!isFound)
      setHttpError(response, 404, "NOT_FOUND", "Panel not found");
  } else
    isHandled = false;
  return isHandled;
}
