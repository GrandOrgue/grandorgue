/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundingPipe.h"

#include <cmath>

#include "model/GORank.h"
#include "model/GOSoundingPipe.h"
#include "model/GOWindchest.h"
#include "temperaments/GOTemperamentCent.h"
#if defined(GO_USE_MTS_ESP)
#include "temperaments/GOTemperamentMtsEsp.h"
#endif // GO_USE_MTS_ESP

#if defined(GO_USE_MTS_ESP)
#include "GOTestMtsEspSource.h"
#endif // GO_USE_MTS_ESP
#include "GOTestScope.h"

GOTestSoundingPipe::~GOTestSoundingPipe() {}

void GOTestSoundingPipe::TestAudioGroup() {
  this->controller->GetConfig().SetAudioGroups({"Group A", "Group B"});

  GORank rank(*this->controller);
  GOSoundingPipe pipe(this->controller, &rank, 1, 60, 8, 100, 100, false);

  this->GOAssert(
    pipe.GetEffectiveAudioGroupId() == 0,
    "A pipe whose rank has no audio group set resolves to an empty audio "
    "group name, which GOConfig::GetAudioGroupId() falls back to id 0 for "
    "(same as an unmatched name), not because id 0 is 'the first group'");

  rank.GetPipeConfig().GetPipeConfig().SetAudioGroup("Group B");

  this->GOAssert(
    pipe.GetEffectiveAudioGroupId() == 1,
    "GetEffectiveAudioGroupId() should reflect the rank's new audio group "
    "immediately, with no need for PreparePlayback()/UpdateAudioGroup() to "
    "have run first");
}

#if defined(GO_USE_MTS_ESP)
void GOTestSoundingPipe::TestTemperamentByNoteNumber() {
  // a fake master: every note is retuned by its note number in cents
  auto oSource = std::make_unique<GOTestMtsEspSource>();

  oSource->f_GetRetuning
    = [](unsigned noteNumber) { return noteNumber / 100.0; };

  const GOTemperamentMtsEsp temperament(std::move(oSource));
  GORank rank(*this->controller);

  // the parent of a rank is its windchest node, here the organ
  rank.GetPipeConfig().SetParent(&this->controller->GetRootPipeConfigNode());

  GOSoundingPipe pipe61(this->controller, &rank, 1, 61, 8, 100, 100, true);
  GOSoundingPipe pipe73(this->controller, &rank, 1, 73, 8, 100, 100, true);
  GOSoundingPipe pipeFixed(this->controller, &rank, 1, 73, 8, 100, 100, false);

  // as a rank does: through GOPipe, where SetTemperament() is public
  for (GOPipe *pPipe : {&pipe61, &pipe73, &pipeFixed})
    pPipe->SetTemperament(temperament);
  this->GOAssert(
    std::abs(pipe61.m_TemperamentOffset - 61) < 1e-3,
    "The pipe of note 61 should get the offset of note 61");
  this->GOAssert(
    std::abs(pipe73.m_TemperamentOffset - 73) < 1e-3,
    "The pipe of note 73 should get the offset of note 73, not of its pitch "
    "class");
  this->GOAssert(
    pipeFixed.m_TemperamentOffset == 0,
    "A pipe that is not retuned should get no temperament offset");
}

void GOTestSoundingPipe::TestAbsolutePitchTemperament() {
  // the MTS-ESP temperament over a fake master that stays in the equal
  // temperament
  const GOTemperamentMtsEsp absoluteTemperament(
    std::make_unique<GOTestMtsEspSource>());
  const GOTemperamentCent equalTemperament(
    wxT("Equal"), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
  GOPipeConfigNode &organNode = this->controller->GetRootPipeConfigNode();
  GOWindchest windchest(*this->controller);
  GORank rank(*this->controller);

  // the organ-wide and windchest corrections set the pitch of the whole organ
  // or division, the rank and pipe ones voice the rank and the pipe
  rank.GetPipeConfig().SetParent(&windchest.GetPipeConfig());
  organNode.GetPipeConfig().SetAutoTuningCorrection(50);
  windchest.GetPipeConfig().GetPipeConfig().SetAutoTuningCorrection(30);
  rank.GetPipeConfig().GetPipeConfig().SetAutoTuningCorrection(15);

  GOSoundingPipe pipe(this->controller, &rank, 1, 69, 8, 100, 100, true);

  pipe.m_PipeConfigNode.GetPipeConfig().SetAutoTuningCorrection(5);

  GOPipe &asPipe = pipe;
  const auto fGetCents
    = [&pipe]() { return 1200 * std::log2(pipe.m_SoundProvider.GetTuning()); };

  asPipe.SetTemperament(equalTemperament);
  this->GOAssert(
    std::abs(fGetCents() - 100) < 1e-2,
    "In the equal temperament the corrections of all four levels should "
    "apply");
  asPipe.SetTemperament(absoluteTemperament);
  this->GOAssert(
    std::abs(fGetCents() - 20) < 1e-2,
    "Under a temperament of absolute pitch only the rank and pipe corrections "
    "should apply, so the pipe sounds at the master's pitch");
  asPipe.SetTemperament(equalTemperament);
  this->GOAssert(
    std::abs(fGetCents() - 100) < 1e-2,
    "Leaving the temperament of absolute pitch should restore the organ-wide "
    "and windchest corrections");
  organNode.GetPipeConfig().SetAutoTuningCorrection(0);
}
#endif // GO_USE_MTS_ESP

void GOTestSoundingPipe::run() {
  GO_RUN_TEST(TestAudioGroup())
#if defined(GO_USE_MTS_ESP)
  GO_RUN_TEST(TestTemperamentByNoteNumber())
  GO_RUN_TEST(TestAbsolutePitchTemperament())
#endif // GO_USE_MTS_ESP
}

std::string GOTestSoundingPipe::GetName() { return name; }
