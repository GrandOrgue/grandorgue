/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDTONEBALANCEFILTER_H
#define GOTESTPERFSOUNDTONEBALANCEFILTER_H

#include "../buffer/GOTestPerfSoundBufferBase.h"

#include <string>

/**
 * Measures GOSoundToneBalanceFilter::State::ProcessBuffer() throughput on
 * interleaved stereo with an active low-pass filter.
 */
class GOTestPerfSoundToneBalanceFilter : public GOTestPerfSoundBufferBase {
private:
  static const std::string TEST_NAME;

  /** Fewer frames than the base class default to keep the measurement
   * short. */
  unsigned GetNFrames() const override { return 20000000; }

  /** Active LPF (value -50): per-channel one-pole filtering of a stereo
   * buffer. */
  void TestPerfProcessBuffer();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  void run() override;
  bool tearDown() override;
};

#endif /* GOTESTPERFSOUNDTONEBALANCEFILTER_H */
