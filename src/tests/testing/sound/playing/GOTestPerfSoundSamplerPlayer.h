/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDSAMPLERPLAYER_H
#define GOTESTPERFSOUNDSAMPLERPLAYER_H

#include "../buffer/GOTestPerfSoundBufferBase.h"

#include <string>

/**
 * Measures GOSoundSamplerPlayer::ProcessSampler() throughput for one
 * sampler playing a looped mono sine section, mixed into an interleaved
 * stereo output buffer. An item is one output buffer item (frames * 2).
 */
class GOTestPerfSoundSamplerPlayer : public GOTestPerfSoundBufferBase {
private:
  static const std::string TEST_NAME;

  /** Fewer frames than the base class default to keep the measurement
   * short. */
  unsigned GetNFrames() const override { return 20000000; }

  /** ProcessSampler() with one sampler: resampling, fader and mixing into
   * the stereo buffer (the buffer is cleared before each call). */
  void TestPerfProcessSampler();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  void run() override;
  bool tearDown() override;
};

#endif /* GOTESTPERFSOUNDSAMPLERPLAYER_H */
