/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDRECORDERTASK_H
#define GOTESTPERFSOUNDRECORDERTASK_H

#include "../buffer/GOTestPerfSoundBufferBase.h"

#include <string>

/**
 * Measures GOSoundRecorderTask::ConvertData<T>() throughput for one
 * interleaved stereo output stub in all four formats: 8, 16, 24 bit and
 * float. An item is one output buffer item (frames * 2 channels).
 */
class GOTestPerfSoundRecorderTask : public GOTestPerfSoundBufferBase {
private:
  static const std::string TEST_NAME;

  /** Fewer frames than the base class default: the suite covers four
   * formats. */
  unsigned GetNFrames() const override { return 10000000; }

  /** Runs ConvertData<T>() for the given format and its baseline table. */
  template <class SampleT>
  void TestPerfConvertDataFormat(
    const std::string &functionName,
    const GOTestPerfSoundBufferBaseline *pBaselines);

  /** Runs every format. */
  void TestPerfConvertData();

public:
  std::string GetName() override { return TEST_NAME; }
  bool setUp() override;
  void run() override;
  bool tearDown() override;
};

#endif /* GOTESTPERFSOUNDRECORDERTASK_H */
