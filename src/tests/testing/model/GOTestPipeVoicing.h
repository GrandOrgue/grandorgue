/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPIPEVOICING_H
#define GOTESTPIPEVOICING_H

#include "GOTest.h"

class GOTestPipeVoicing : public GOCommonControllerTest {
private:
  std::string name = "GOTestPipeVoicing";

  /* A change is written to all pipes with the note at once. An untouched
   * pipe reads as it is stored, an inheriting tone balance reads as 0 */
  void TestApplyWritesThroughImmediately();

  /* The values that are already set are not applied again, so the sound is
   * not notified */
  void TestUnchangedValuesAreNotApplied();

  /* The value of a note is empty if the voiced pipes of the note differ */
  void TestValueIsEmptyWhenPipesDiffer();

  /* Revert restores the settings at SetVoicedNodes(), applying only the
   * differing ones, and IsAnyVoicedPipeModified follows */
  void TestRevertRestoresSavedSettings();

  /* ApplySettingValueToAllPipes and ApplySettingRampToMidiNotes */
  void TestAllAndRamp();

  /* The "All pipes" handle moves every pipe from its base: the differences
   * stay and moving back to 0 restores the pipes exactly */
  void TestMasterHandleKeepsDifferences();

  /* The octave handles tilt the notes of the octave */
  void TestOctaveHandlesTilt();

  /* A note set directly keeps its value and moves from it with the handles */
  void TestSettingNoteDirectlyMovesBase();

  /* A pipe clamped by a handle returns to its value when the handle returns */
  void TestClampedPipeReturnsFromBase();

  /* Centering merges the handles of a setting into the bases without changing
   * the pipes */
  void TestCenterHandlesKeepsPipes();

  /* The pipes changed outside the voicing are adopted with the handles */
  void TestPipesChangedOutsideAreAdopted();

  /* Revert returns the handles of all settings to 0 and restores the pipes */
  void TestRevertZeroesHandlesOfAllSettings();

  /* Every setting keeps its own handles and bases: moving one loses nothing
   * of the others */
  void TestEachSettingKeepsItsOwnHandles();

  /* Centering touches the shown setting only */
  void TestCenterHandlesOfOneSettingOnly();

  /* The merged base is not clamped */
  void TestCenterHandlesKeepsClampedBase();

  /* A note set directly updates the base of its own setting only */
  void TestNoteSetDirectlyUpdatesBaseOfAnySetting();

  /* The tone balance handle rounds, clamps and returns to inherited */
  void TestToneBalanceHandleKeepsInherited();

  /* Values out of the range are clamped */
  void TestValuesAreClamped();

  /* A pipe value is added to the values set on the upper levels, which stay
   * untouched */
  void TestVoicingWorksOnTopOfUpperLevels();

  /* The effective tone balance of a note includes the inherited one and is
   * empty if the pipes of the note differ */
  void TestEffectiveToneBalanceFromMidiNote();

  /* A pipe reachable from several voiced subtrees is voiced once */
  void TestPipeIsVoicedOnce();

public:
  GOTestPipeVoicing() { name = "GOTestPipeVoicing"; }
  virtual ~GOTestPipeVoicing();
  virtual void run();
  std::string GetName();
};

#endif
