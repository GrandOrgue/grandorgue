/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDSTREAM_H
#define GOTESTPERFSOUNDSTREAM_H

#include "../buffer/GOTestPerfSoundBufferBase.h"

#include <string>

/**
 * Measures GOSoundStream::ReadBlock() throughput on looped sections:
 * mono/stereo, 16/24-bit raw and compressed (GOInt16/GOInt24), and the three
 * interpolation types. The sections are read at 1.25 of the unity rate, so
 * that every case interpolates. The output buffer is always interleaved
 * stereo; an item is one output buffer item (frames * 2 channels).
 */
class GOTestPerfSoundStream : public GOTestPerfSoundBufferBase {
private:
  static const std::string TEST_NAME;

  /** Fewer frames than the base class default: this suite covers 24
   * variants x 4 buffer sizes, so the default would make the slow variants
   * the slowest test in GOTestExe. */
  unsigned GetNFrames() const override { return 1000000; }

  /** Shorter per-case window than the base class default: 96 cases would
   * otherwise take about three times as long in GOTestExe. */
  double GetMinMeasurementSeconds() const override { return 0.1; }

  /** Runs every test-case/buffer-size combination: 24 * 4 cases. */
  void TestPerfReadBlock();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  void run() override;
  bool tearDown() override;
};

#endif /* GOTESTPERFSOUNDSTREAM_H */
