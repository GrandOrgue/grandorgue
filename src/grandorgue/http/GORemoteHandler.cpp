/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#include "GORemoteHandler.h"

#include <string>

#include <nlohmann/json.hpp>

#include "control/GOButtonControl.h"
#include "gui/GOGuiOrgan.h"
#include "gui/panels/GOGUIControl.h"
#include "gui/panels/GOGUIPanel.h"

static const char *const HTML_STYLE = R"CSS(
<style>
:root{color-scheme:light dark;--bg:#f3f4f6;--card:#fff;--text:#111827;
--muted:#6b7280;--line:#d1d5db;--accent:#166534;--accent-soft:#dcfce7;
--on:#22c55e;--on-text:#052e16;--danger:#dc2626;
--shadow:0 1px 2px rgba(0,0,0,.06),0 4px 12px rgba(0,0,0,.04)}
@media (prefers-color-scheme:dark){:root{--bg:#111827;--card:#1f2937;
--text:#f9fafb;--muted:#9ca3af;--line:#374151;--accent:#86efac;
--accent-soft:#14532d;--on:#22c55e;--on-text:#052e16;--danger:#f87171;
--shadow:none}}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",sans-serif;
background:var(--bg);color:var(--text);-webkit-font-smoothing:antialiased}
header{position:sticky;top:0;z-index:10;display:flex;align-items:center;
gap:.75rem;min-height:3.5rem;padding:.75rem 1rem;background:var(--card);
border-bottom:1px solid var(--line)}
header h1{margin:0;font-size:1.15rem;font-weight:650;flex:1;overflow:hidden;
text-overflow:ellipsis;white-space:nowrap}
a{color:var(--accent);text-decoration:none}
a:hover{text-decoration:underline}
main{max-width:64rem;margin:0 auto;padding:1rem}
.organ{margin:0 0 1.25rem;padding:1rem;background:var(--card);
border:1px solid var(--line);border-radius:.75rem;box-shadow:var(--shadow)}
.organ .label{margin:0 0 .25rem;font-size:.75rem;text-transform:uppercase;
letter-spacing:.06em;color:var(--muted)}
.organ .name{margin:0;font-size:1.1rem;font-weight:600}
.muted{color:var(--muted)}
h2{margin:1.25rem 0 .75rem;font-size:1rem;font-weight:600;color:var(--muted)}
.panels{display:grid;grid-template-columns:repeat(auto-fill,minmax(12rem,1fr));
gap:.75rem}
.panel-link{display:flex;align-items:center;justify-content:space-between;
gap:.5rem;padding:1rem;background:var(--card);border:1px solid var(--line);
border-radius:.75rem;box-shadow:var(--shadow);color:var(--text);
font-weight:550}
.panel-link:hover{border-color:var(--accent);text-decoration:none}
.pill{display:inline-flex;align-items:center;gap:.35rem;padding:.25rem .55rem;
border-radius:999px;font-size:.75rem;font-weight:600;background:var(--accent-soft);
color:var(--accent);white-space:nowrap}
.pill::before{content:"";width:.45rem;height:.45rem;border-radius:50%;
background:currentColor}
.pill.offline{background:#fee2e2;color:var(--danger)}
@media (prefers-color-scheme:dark){.pill.offline{background:#450a0a}}
.back{display:inline-flex;align-items:center;gap:.35rem;padding:.35rem .55rem;
border-radius:.5rem;color:var(--text);background:var(--bg);
border:1px solid var(--line);font-size:.85rem;white-space:nowrap}
.back:hover{text-decoration:none;border-color:var(--accent)}
.buttons{display:grid;grid-template-columns:repeat(auto-fill,minmax(9rem,1fr));
gap:.6rem}
.btn{min-height:3.2rem;padding:.7rem .75rem;font:inherit;font-size:.95rem;
font-weight:550;color:var(--text);background:var(--card);
border:1px solid var(--line);border-radius:.6rem;box-shadow:var(--shadow);
cursor:pointer;transition:background .15s,border-color .15s,transform .05s;
overflow-wrap:anywhere}
.btn:hover:not(:disabled){border-color:var(--accent)}
.btn:active:not(:disabled){transform:translateY(1px)}
.btn.on{background:var(--on);border-color:var(--on);color:var(--on-text)}
.btn:disabled{opacity:.55;cursor:not-allowed}
.btn.busy{opacity:.7;cursor:progress}
.empty{color:var(--muted);font-size:.95rem}
</style>
)CSS";

static const char *const PANEL_SCRIPT = R"JS(
<script>
(() => {
  const buttons = [...document.querySelectorAll('.btn')];
  const status = document.getElementById('status');
  const setOnline = (isOnline) => {
    if (!status) return;
    status.textContent = isOnline ? 'Online' : 'Offline';
    status.classList.toggle('offline', !isOnline);
  };
  const setState = (btn, state) => {
    btn.classList.toggle('on', !!state.isEngaged);
    btn.disabled = !!state.isReadOnly;
  };
  const refresh = async (btn) => {
    const r = await fetch(btn.dataset.path, {cache: 'no-store'});
    if (!r.ok) throw new Error('HTTP ' + r.status);
    setState(btn, await r.json());
  };
  let isPolling = false;
  const poll = async () => {
    if (isPolling) return;
    isPolling = true;
    try {
      await Promise.all(buttons.map(refresh));
      setOnline(true);
    } catch (e) {
      setOnline(false);
    } finally {
      isPolling = false;
    }
  };
  buttons.forEach((btn) => {
    btn.addEventListener('click', async () => {
      if (btn.disabled || btn.classList.contains('busy')) return;
      btn.classList.add('busy');
      try {
        let want = true;
        if (btn.dataset.pushbutton !== '1') {
          const r0 = await fetch(btn.dataset.path, {cache: 'no-store'});
          if (!r0.ok) throw new Error('HTTP ' + r0.status);
          const j0 = await r0.json();
          want = !j0.isEngaged;
        }
        const r = await fetch(btn.dataset.path, {
          method: 'PUT',
          headers: {'Content-Type': 'application/json'},
          body: JSON.stringify({isEngaged: want})
        });
        if (!r.ok) throw new Error('HTTP ' + r.status);
        setState(btn, await r.json());
        setOnline(true);
      } catch (e) {
        setOnline(false);
      } finally {
        btn.classList.remove('busy');
      }
    });
  });
  if (buttons.length) {
    poll();
    setInterval(poll, 1000);
  } else {
    setOnline(true);
  }
})();
</script>
)JS";

static std::string toUtf8(const wxString &str) {
  return std::string(str.utf8_str().data());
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
  std::string html = "<!doctype html><html lang=\"en\"><head>"
                     "<meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" "
                     "content=\"width=device-width,initial-scale=1\">"
                     "<title>GrandOrgue Remote</title>";

  html += HTML_STYLE;
  html += "</head><body><header><h1>GrandOrgue Remote</h1>"
          "<span class=\"pill\">Online</span></header><main>"
          "<section class=\"organ\"><p class=\"label\">Organ</p>";
  if (pController)
    html += "<p class=\"name\">" + escapeHtml(organName) + "</p>";
  else
    html += "<p class=\"name muted\">No organ is loaded.</p>";
  html += "</section>";
  const unsigned nPanels = p_GuiOrgan ? p_GuiOrgan->GetPanelCount() : 0;

  if (nPanels) {
    html += "<h2>Panels</h2><nav class=\"panels\">";
    for (unsigned panelI = 0; panelI < nPanels; panelI++) {
      const GOGUIPanel *pPanel = p_GuiOrgan->GetPanel(panelI);
      const std::string name = toUtf8(pPanel->GetName());

      html += "<a class=\"panel-link\" href=\"/ui/panels/"
        + encodeUrlPath(name, false) + "\">" + escapeHtml(name) + "</a>";
    }
    html += "</nav>";
  } else
    html += "<p class=\"empty\">No panels are available.</p>";
  html += "</main></body></html>";
  response.SetBody(html, "text/html; charset=utf-8");
}

void GORemoteHandler::servePanelPage(
  const GOGUIPanel &panel, GOHttpResponse &response) {
  const std::string panelName = toUtf8(panel.GetName());
  std::string html = "<!doctype html><html lang=\"en\"><head>"
                     "<meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" "
                     "content=\"width=device-width,initial-scale=1\">"
                     "<title>"
    + escapeHtml(panelName) + " - GrandOrgue Remote</title>";

  html += HTML_STYLE;
  html += "</head><body><header><a class=\"back\" href=\"/\">&larr; Panels"
          "</a><h1>"
    + escapeHtml(panelName)
    + "</h1><span id=\"status\" class=\"pill\">Connecting...</span>"
      "</header><main>";
  std::string buttons;
  bool hasButtons = false;

  for (const GOGUIControl *pGuiControl : panel.GetControls()) {
    const GOButtonControl *pButton
      = dynamic_cast<const GOButtonControl *>(pGuiControl->GetControl());

    if (pButton) {
      const std::string path = toUtf8(pButton->GetPath());
      const std::string name = toUtf8(pButton->GetName());
      const std::string apiPath = "/api/" + encodeUrlPath(path, true);

      buttons += "<button class=\"btn\" data-path=\"" + escapeHtml(apiPath)
        + "\" data-pushbutton=\"" + (pButton->IsPushbutton() ? "1" : "0")
        + "\"";
      if (pButton->IsReadOnly())
        buttons += " disabled";
      buttons += ">" + escapeHtml(name) + "</button>";
      hasButtons = true;
    }
  }
  if (hasButtons)
    html += "<div class=\"buttons\">" + buttons + "</div>";
  else
    html += "<p class=\"empty\">This panel has no buttons.</p>";
  html += "</main>";
  html += PANEL_SCRIPT;
  html += "</body></html>";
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
