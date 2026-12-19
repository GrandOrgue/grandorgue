/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDOUTPUTTASK_H
#define GOTESTPERFSOUNDOUTPUTTASK_H

#include "../buffer/GOTestPerfSoundBufferBase.h"

#include <string>

/**
 * Measures GOSoundOutputTask::Run() throughput with one stereo stub input
 * whose values are out of [-1, 1], identity scale factors and no reverb, so
 * the silence fill, mixing, clamping and level metering loops all run. An
 * item is one output buffer item (frames * 2 channels).
 */
class GOTestPerfSoundOutputTask : public GOTestPerfSoundBufferBase {
private:
  static const std::string TEST_NAME;

  /** Fewer frames than the base class default to keep the measurement
   * short. */
  unsigned GetNFrames() const override { return 20000000; }

  /** One output round: silence, mixing, clamping and metering. */
  void TestPerfRun();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  void run() override;
  bool tearDown() override;
};

#endif /* GOTESTPERFSOUNDOUTPUTTASK_H */
