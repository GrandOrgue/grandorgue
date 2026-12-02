/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDAMPMODULATION_H
#define GOTESTSOUNDAMPMODULATION_H

#include <string>

#include "GOTest.h"

/**
 * Tests GOSoundAmpModulation: the unit UNIT_AMP and applyGains().
 */
class GOTestSoundAmpModulation : public GOTest {
private:
  static const std::string TEST_NAME;

  /**
   * UNIT_AMP is a power of two (the division by it is exact) and the gain
   * UNIT_AMP gives the bit-identical signal, for 1 to 3 channels.
   */
  void TestUnitGain();

  /**
   * Every channel is multiplied by gain / UNIT_AMP of its frame: values for 1
   * to 3 channels and a frame count that is not a multiple of a vector width.
   */
  void TestApplyGains();

  /** The gain 0 silences, the largest gain UINT16_MAX is just under 4.0. */
  void TestExtremeGains();

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTSOUNDAMPMODULATION_H */
