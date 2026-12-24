/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTTEMPERAMENT_H
#define GOTESTTEMPERAMENT_H

#include "GOTest.h"

/**
 * Tests GOTemperament::GetOffset() of the built-in temperaments for full MIDI
 * note numbers, and of the MTS-ESP temperament with a fake master
 */
class GOTestTemperament : public GOTest {

private:
  static const std::string TEST_NAME;

  /** The first temperament is the original one, giving no offset to any note */
  void TestOriginalHasNoOffset();
  /**
   * Every temperament that is not live gives the notes an octave apart the same
   * offset; most of the built-in ones have non-zero offsets
   */
  void TestNotLiveOffsetsRepeatEveryOctave();
  /**
   * A cent temperament gives a note the offset of its pitch class, also >127
   */
  void TestCentOffsetsByPitchClass();
#if defined(GO_USE_MTS_ESP)
  /** The list contains MTS-ESP, which is live and not original-based */
  void TestMtsEspIsListedAndLive();
  /**
   * A note 0-127 gets the master's retuning in cents; a higher one is folded
   * by octaves to the highest note 0-127 of its pitch class
   */
  void TestMtsEspOffsetsByNoteNumber();
  /** The status: no master, the scale name (shortened), or connected */
  void TestMtsEspStatus();
  /** A word longer than MAX_WORD_LENGTH is cut to it with "..."; spaces kept */
  void TestMtsEspShortenLongWords();
#endif // GO_USE_MTS_ESP

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTTEMPERAMENT_H */
