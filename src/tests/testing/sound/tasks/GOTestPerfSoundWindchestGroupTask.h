/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDWINDCHESTGROUPTASK_H
#define GOTESTPERFSOUNDWINDCHESTGROUPTASK_H

#include "../buffer/GOTestPerfSoundBufferBase.h"

#include <string>

/**
 * Measures GOSoundWindchestGroupTask::Run() throughput with 30 real looped
 * samplers over GOSoundWindchestGroupTestFixture. An item is one item of a
 * sampler's stereo output: frames * 2 channels per sampler, i.e. 30 * 2
 * items per frame.
 */
class GOTestPerfSoundWindchestGroupTask : public GOTestPerfSoundBufferBase {
private:
  static const std::string TEST_NAME;

  /** Fewer frames than the base class default: each round processes 30
   * samplers, so the default would make the measurement much longer. */
  unsigned GetNFrames() const override { return 500000; }

  /** One round of mixing 30 looped samplers and running the task chain. */
  void TestPerfRun();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  void run() override;
  bool tearDown() override;
};

#endif /* GOTESTPERFSOUNDWINDCHESTGROUPTASK_H */
