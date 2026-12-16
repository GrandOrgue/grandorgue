/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#ifndef GOTESTHTTPSERVER_H
#define GOTESTHTTPSERVER_H

#include "GOTest.h"

#include <string>

class GOTestHttpServer : public GOTest {
private:
  static const std::string TEST_NAME;

  void TestRoutesAndLongestPrefix();
  void TestUnregisterAndNotFound();
  void TestStartStopAndBusyPort();
  void TestButtonApi();
  void TestStopDrainsMainThreadTasks();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  bool tearDown() override;
  void run() override;
};

#endif
