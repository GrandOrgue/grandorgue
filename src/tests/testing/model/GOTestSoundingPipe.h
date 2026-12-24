/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDINGPIPE_H
#define GOTESTSOUNDINGPIPE_H

#include "GOTest.h"

class GOTestSoundingPipe : public GOCommonControllerTest {

private:
  std::string name = "GOTestSoundingPipe";

  /* GetEffectiveAudioGroupId() reflects live config right away, with no
   * need for PreparePlayback()/UpdateAudioGroup() to have run first. */
  void TestAudioGroup();

#if defined(GO_USE_MTS_ESP)
  /* A temperament gets the pipe's full MIDI note number, so pipes of the same
   * pitch class in different octaves may get different offsets; a pipe that
   * is not retuned keeps its tuning under any temperament. */
  void TestTemperamentByNoteNumber();

  /* Under a temperament that sets the pitch of the whole organ itself
   * (MTS-ESP) the windchest pitch corrections, which include the organ-wide
   * ones, do not apply, the rank and pipe ones do; other temperaments keep
   * all of them. */
  void TestTemperamentWithoutWindchestPitch();
#endif // GO_USE_MTS_ESP

public:
  GOTestSoundingPipe() { name = "GOTestSoundingPipe"; }
  virtual ~GOTestSoundingPipe();
  virtual void run();
  std::string GetName();
};

#endif
