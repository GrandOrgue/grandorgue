/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDTREMULANTAMPMAPPER_H
#define GOTESTSOUNDTREMULANTAMPMAPPER_H

#include <string>

#include "GOTest.h"

/**
 * Exercises GOSoundTremulantAmpMapper: the amplitude chunk of the tremulant
 * task reaches the amplitude processor in every round, with no last-value
 * cache. Friended by GOSoundTremulantAmpProcessor so that the cases can stomp
 * and read its p_AmpChunk directly: this tells "the mapper passed the chunk"
 * apart from "the processor happened to hold it already".
 */
class GOTestSoundTremulantAmpMapper : public GOTest {
private:
  static const std::string TEST_NAME;

  /** An engaged task with amplitude modulation: the processor gets exactly the
   * chunk of the task after the call, whatever it held before. */
  void TestPassesChunk();

  /** A disengaged task, and an engaged one whose wave form has no amplitude
   * modulation: the processor gets nullptr, whatever it held before. */
  void TestPassesBypassChunk();

  /** Two rounds in a row: after each call the processor holds that round's
   * chunk, so nothing is cached between the rounds. */
  void TestFollowsRounds();

  /** A constant signal through the task, the mapper and the processor: the
   * output follows the loop frame by frame, not round by round. */
  void TestEndToEnd();

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTSOUNDTREMULANTAMPMAPPER_H */
