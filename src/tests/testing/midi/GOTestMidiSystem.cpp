/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestMidiSystem.h"

#include <memory>

#include <wx/app.h>
#include <wx/apptrait.h>
#include <wx/evtloop.h>
#include <wx/timer.h>

#include "midi/GOMidiSystem.h"
#include "midi/ports/GOMidiInPort.h"
#include "midi/ports/GOMidiOutPort.h"

#include "GOTestScope.h"

// Uses simulated ports and a headless wxWidgets event loop, so it needs
// no MIDI hardware. It verifies that configured input and output ports
// which appear after startup open with their saved mappings, that failed
// opens are retried if their address changes, and that discovery stops
// after success.

namespace {

constexpr int CHANNEL_SHIFT = 2;
constexpr const char *KEYBOARD = "Keyboard";
constexpr const char *CONSOLE = "Console";
constexpr const char *KEYBOARD_REGEX = "^Input:[0-9]+$";
constexpr const char *CONSOLE_REGEX = "^Output:[0-9]+$";
constexpr const char *PORT_NAME = "Test";
constexpr const char *API_NAME = "test";
constexpr const char *INPUT_28 = "Input:28";
constexpr const char *OUTPUT_28 = "Output:28";
constexpr const char *INPUT_32 = "Input:32";
constexpr const char *OUTPUT_32 = "Output:32";

// Shared state of the simulated input and output ports. The base classes
// declare different Open() signatures (the input takes a channel shift),
// so each concrete class keeps its own override.
template <class Base> class TestMidiPort : public Base {
protected:
  const bool m_IsAvailable;

public:
  TestMidiPort(
    GOMidiSystem &midi, const wxString &name, bool isAvailable = true)
    : Base(&midi, PORT_NAME, API_NAME, name, name),
      m_IsAvailable(isAvailable) {}

  bool BeginOpen() {
    this->m_IsActive = m_IsAvailable;
    return m_IsAvailable;
  }
};

class TestMidiInput : public TestMidiPort<GOMidiInPort> {
public:
  using TestMidiPort<GOMidiInPort>::TestMidiPort;

  bool Open(unsigned id, int channelShift) override {
    return BeginOpen() && GOMidiInPort::Open(id, channelShift);
  }

  int GetChannelShift() const { return m_ChannelShift; }
};

class TestMidiOutput : public TestMidiPort<GOMidiOutPort> {
public:
  using TestMidiPort<GOMidiOutPort>::TestMidiPort;

  bool Open(unsigned id) override {
    return BeginOpen() && GOMidiOutPort::Open(id);
  }

  void SendData(std::vector<unsigned char> &msg) override {}
};

void configure_test_ports(GOConfig &config) {
  GOPortsConfig ports;

  ports.SetConfigEnabled("Rt", false);
  config.SetMidiPortsConfig(ports);
}

} // namespace

GOMidiDeviceConfig *GOTestMidiSystem::appendTestDevices(GOConfig &config) {
  GOMidiDeviceConfig *pInput = config.m_MidiIn.Append(
    KEYBOARD, KEYBOARD_REGEX, PORT_NAME, API_NAME, true);

  config.m_MidiOut.Append(CONSOLE, CONSOLE_REGEX, PORT_NAME, API_NAME, true);
  return pInput;
}

void GOTestMidiSystem::addTestPorts(
  GOMidiSystem &midi, GOMidiPort *oIn, GOMidiPort *oOut) {
  midi.m_midi_in_devices.push_back(oIn);
  midi.m_midi_out_devices.push_back(oOut);
}

void GOTestMidiSystem::AssertDiscoveryState(
  const GOMidiSystem &midi, bool isRunning, const char *message) {
  GOAssert(midi.HasPendingDevices() == isRunning, message);
  GOAssert(midi.o_DiscoveryTimer->IsRunning() == isRunning, message);
}

void GOTestMidiSystem::TestLateDiscovery() {
  GOConfig config(GetName(), "");

  configure_test_ports(config);

  GOMidiSystem midi(config);
  GOMidiDeviceConfig *pInput = appendTestDevices(config);

  pInput->m_ChannelShift = CHANNEL_SHIFT;
  midi.Open();
  AssertDiscoveryState(
    midi,
    true,
    "Absent configured ports must keep discovery pending and running");

  TestMidiInput *pIn = new TestMidiInput(midi, INPUT_28);
  TestMidiOutput *pOut = new TestMidiOutput(midi, OUTPUT_28);

  addTestPorts(midi, pIn, pOut);

  wxTimerEvent event;

  midi.OnDiscoveryTimer(event);
  GOAssert(pIn->IsActive(), "A late input must open without a restart");
  GOAssert(pOut->IsActive(), "A late output must open without a restart");
  GOAssert(
    pIn->GetID() == midi.GetMidiMap().GetDeviceIdByLogicalName(KEYBOARD),
    "A late input must retain its logical ID");
  GOAssert(
    pIn->GetChannelShift() == CHANNEL_SHIFT,
    "A late input must retain its channel shift");
  GOAssert(
    pOut->GetID() == midi.GetMidiMap().GetDeviceIdByLogicalName(CONSOLE),
    "A late output must retain its logical ID");
  AssertDiscoveryState(
    midi, false, "Discovery must stop after all configured ports connect");
}

void GOTestMidiSystem::TestFailedOpen() {
  GOConfig config(GetName(), "");

  configure_test_ports(config);

  GOMidiSystem midi(config);

  appendTestDevices(config);

  TestMidiInput *pUnavailableIn = new TestMidiInput(midi, INPUT_28, false);
  TestMidiOutput *pUnavailableOut = new TestMidiOutput(midi, OUTPUT_28, false);

  addTestPorts(midi, pUnavailableIn, pUnavailableOut);
  midi.Open();
  AssertDiscoveryState(
    midi, true, "Failed opens must keep discovery pending and running");

  TestMidiInput *pReadyIn = new TestMidiInput(midi, INPUT_32);
  TestMidiOutput *pReadyOut = new TestMidiOutput(midi, OUTPUT_32);

  addTestPorts(midi, pReadyIn, pReadyOut);

  wxTimerEvent event;

  midi.OnDiscoveryTimer(event);
  GOAssert(
    pReadyIn->IsActive(), "Discovery must retry an input at a new address");
  GOAssert(
    pReadyOut->IsActive(), "Discovery must retry an output at a new address");
  GOAssert(
    pReadyIn->GetID() == midi.GetMidiMap().GetDeviceIdByLogicalName(KEYBOARD),
    "A retried input must keep its saved logical mapping");
  GOAssert(
    pReadyOut->GetID() == midi.GetMidiMap().GetDeviceIdByLogicalName(CONSOLE),
    "A retried output must keep its saved logical mapping");
  AssertDiscoveryState(
    midi, false, "Discovery must stop after successful retries");
}

void GOTestMidiSystem::run() {
  wxAppConsole app;
  std::unique_ptr<wxEventLoopBase> oLoop(app.GetTraits()->CreateEventLoop());
  wxEventLoopActivator activeLoop(oLoop.get());

  GO_RUN_TEST(TestLateDiscovery())
  GO_RUN_TEST(TestFailedOpen())
}
