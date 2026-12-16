/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOButtonControl.h"

#include <string>

#include <nlohmann/json.hpp>
#include <wx/intl.h>
#include <wx/strconv.h>

#include "config/GOConfigReader.h"
#include "gui/GOGuiOrgan.h"
#include "model/GOOrganModel.h"

GOButtonControl::GOButtonControl(
  GOOrganModel &organModel,
  ObjectType objectType,
  GOMidiReceiverType midiType,
  bool pushbutton,
  bool isPiston)
  : GOMidiObjectWithShortcut(
    organModel, objectType, MIDI_SEND_BUTTON, midiType, KEY_RECV_BUTTON),
    m_Pushbutton(pushbutton),
    m_Displayed(false),
    m_IsEngaged(false),
    m_DisplayInInvertedState(false),
    m_ReadOnly(false),
    m_IsPiston(isPiston) {}

void GOButtonControl::Init(
  GOConfigReader &cfg, const wxString &group, const wxString &name) {
  GOMidiObjectWithShortcut::Init(cfg, group, name);
  m_Displayed = false;
  m_DisplayInInvertedState = false;
}

void GOButtonControl::Load(GOConfigReader &cfg, const wxString &group) {
  GOMidiObjectWithShortcut::Load(
    cfg,
    group,
    cfg.ReadStringNotEmpty(ODFSetting, group, wxT("Name"), true),
    false);
  m_Displayed
    = cfg.ReadBoolean(ODFSetting, group, wxT("Displayed"), false, false);
  m_DisplayInInvertedState = cfg.ReadBoolean(
    ODFSetting, group, wxT("DisplayInInvertedState"), false, false);
}

void GOButtonControl::OnShortcutKeyReceived(
  GOMidiShortcutReceiver::MatchType matchType, int key) {
  switch (matchType) {
  case GOMidiShortcutReceiver::KEY_MATCH:
    Push();
    break;

  default:
    break;
  }
}

void GOButtonControl::Push() {
  if (m_ReadOnly)
    return;
  SetButtonState(!m_IsEngaged);
}

void GOButtonControl::OnMidiReceived(
  const GOMidiEvent &event, GOMidiMatchType matchType, int key, int value) {
  switch (matchType) {
  case MIDI_MATCH_CHANGE:
    Push();
    break;

  case MIDI_MATCH_ON:
    if (m_Pushbutton)
      Push();
    else
      SetButtonState(true);
    break;

  case MIDI_MATCH_OFF:
    if (!m_Pushbutton)
      SetButtonState(false);
    break;

  default:
    break;
  }
}

void GOButtonControl::Display(bool onoff) {
  if (m_IsEngaged == onoff)
    return;
  m_IsEngaged = onoff;
  SendCurrentMidiValue();
  r_OrganModel.SendControlChanged(this);
}

wxString GOButtonControl::GetElementStatus() {
  return m_IsEngaged ? _("ON") : _("OFF");
}

std::vector<wxString> GOButtonControl::GetElementActions() {
  std::vector<wxString> actions;
  actions.push_back(_("trigger"));
  return actions;
}

void GOButtonControl::TriggerElementActions(unsigned no) {
  if (no == 0)
    Push();
}

static nlohmann::json buttonToJson(const GOButtonControl &button) {
  nlohmann::json json;

  json["path"] = std::string(button.GetPath().ToStdString(wxConvUTF8));
  json["name"] = std::string(button.GetName().ToStdString(wxConvUTF8));
  json["type"]
    = std::string(button.GetMidiTypeCode().ToStdString(wxConvUTF8));
  json["isPushbutton"] = button.IsPushbutton();
  json["isEngaged"] = button.IsEngaged();
  json["isReadOnly"] = button.IsReadOnly();
  return json;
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

bool GOButtonControl::HandleHttpRequest(
  const GOHttpRequest &request, GOHttpResponse &response) {
  const std::string &method = request.GetMethod();

  if (method == "GET")
    response.SetBody(buttonToJson(*this).dump());
  else if (method == "PUT") {
    const nlohmann::json json
      = nlohmann::json::parse(request.GetBody(), nullptr, false);
    const bool hasIsEngaged
      = !json.is_discarded() && json.is_object() && json.contains("isEngaged")
      && json["isEngaged"].is_boolean();

    if (!hasIsEngaged)
      setHttpError(
        response,
        400,
        "BAD_REQUEST",
        "Expected a JSON object with boolean isEngaged");
    else if (IsReadOnly())
      setHttpError(response, 403, "READ_ONLY", "This button is read-only");
    else {
      const bool isEngaged = json["isEngaged"].get<bool>();

      if (IsPushbutton()) {
        if (isEngaged)
          Push();
      } else
        SetButtonState(isEngaged);
      response.SetBody(buttonToJson(*this).dump());
    }
  } else
    setHttpError(
      response, 405, "METHOD_NOT_ALLOWED", "Only GET and PUT are allowed");
  return true;
}