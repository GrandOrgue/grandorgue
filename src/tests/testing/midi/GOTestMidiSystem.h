/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTMIDISYSTEM_H
#define GOTESTMIDISYSTEM_H

#include "GOTest.h"

class GOConfig;
class GOMidiDeviceConfig;
class GOMidiPort;
class GOMidiSystem;

class GOTestMidiSystem : public GOTest {
private:
  /**
   * Checks that configured ports appearing after Open() are opened by
   * discovery with their saved settings
   */
  void TestLateDiscovery();

  /**
   * Checks that discovery retries configured ports whose first open failed
   * when they appear at a new native address
   */
  void TestFailedOpen();

  /**
   * Disables the real MIDI ports and appends the input and output device
   * configs used by the tests
   *
   * @param config the configuration to set up
   * @return the appended input device config
   */
  static GOMidiDeviceConfig *configureTestDevices(GOConfig &config);

  /**
   * Delivers one discovery timer tick without waiting for the real timer
   * @param midi the system to deliver the tick to
   */
  static void fireDiscoveryTimer(GOMidiSystem &midi);

  /**
   * Registers the simulated ports with the system, taking ownership
   *
   * @param midi the system to register the ports with
   * @param oIn the simulated input port
   * @param oOut the simulated output port
   */
  static void addTestPorts(
    GOMidiSystem &midi, GOMidiPort *oIn, GOMidiPort *oOut);

  /**
   * Asserts that a simulated port is active and bound to the device of its
   * saved logical name
   *
   * @param midi the system owning the port
   * @param port the port to inspect
   * @param logicalName the logical name of the expected device config
   * @param message the assertion message
   */
  void AssertPortConnected(
    const GOMidiSystem &midi,
    const GOMidiPort &port,
    const char *logicalName,
    const char *message);

  /**
   * Asserts that the pending state and the discovery timer agree
   *
   * @param midi the system to inspect
   * @param isRunning whether discovery is expected to be running
   * @param message the assertion message
   */
  void AssertDiscoveryState(
    const GOMidiSystem &midi, bool isRunning, const char *message);

public:
  std::string GetName() override { return "GOTestMidiSystem"; }
  void run() override;
};

#endif /* GOTESTMIDISYSTEM_H */
