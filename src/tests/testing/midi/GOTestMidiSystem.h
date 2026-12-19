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
  void TestLateDiscovery();
  void TestFailedOpen();

  /**
   * Appends the input and output device configs used by the tests
   *
   * @param config the configuration to append the devices to
   * @return the appended input device config
   */
  static GOMidiDeviceConfig *appendTestDevices(GOConfig &config);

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
