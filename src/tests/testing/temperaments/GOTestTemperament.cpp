/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestTemperament.h"

#include <cmath>
#include <format>
#include <limits>

#include <wx/intl.h>

#include "sound/dsp-kernels/GOSoundConversions.h"
#include "temperaments/GOTemperament.h"
#include "temperaments/GOTemperamentList.h"
#include "temperaments/GOTemperamentLive.h"
#if defined(GO_USE_MTS_ESP)
#include "temperaments/GOTemperamentMtsEsp.h"
#endif // GO_USE_MTS_ESP

#if defined(GO_USE_MTS_ESP)
#include "GOTestMtsEspSource.h"
#endif // GO_USE_MTS_ESP
#include "GOTestScope.h"

const std::string GOTestTemperament::TEST_NAME = "GOTestTemperament";

/* pipe note numbers of a rank may run up to 255 and beyond 127 */
static const unsigned N_NOTES = 256;

/* most of the 104 built-in cent temperaments differ from the equal one */
static const unsigned MIN_N_TEMPERAMENTS_WITH_OFFSETS = 100;

/* the number of the live notes of the snapshot tests, as of MTS-ESP */
static const unsigned N_LIVE_NOTES = 128;

namespace {
/**
 * A live temperament for the tests of its snapshot, which give the offsets to
 * the snapshot themselves
 */
class TestLiveTemperament : public GOTemperamentLive {
public:
  /** Creates the temperament based on the equal temperament */
  TestLiveTemperament()
    : GOTemperamentLive(wxT("Test live"), wxEmptyString, false) {}

  /**
   * Gives the equal temperament
   * @param outOffsets receives the zero offsets of the live notes
   */
  void FetchLiveOffsets(std::vector<float> &outOffsets) const override {
    outOffsets.assign(N_LIVE_NOTES, 0);
  }
};
} // namespace

void GOTestTemperament::TestOriginalHasNoOffset() {
  GOTemperamentList temperaments;

  temperaments.InitTemperaments();

  const GOTemperament &original = temperaments.GetTemperament(0u);

  GOAssert(
    original.IsTemperamentOriginalBased(),
    "The first temperament should be the original-based one");
  for (unsigned noteI = 0; noteI < N_NOTES; ++noteI)
    GOAssert(
      original.GetOffset(noteI) == 0,
      std::format(
        "The original temperament should have no offset for note {}", noteI));
}

void GOTestTemperament::TestNotLiveOffsetsRepeatEveryOctave() {
  GOTemperamentList temperaments;

  temperaments.InitTemperaments();

  const unsigned nTemperaments = temperaments.GetTemperamentCount();
  unsigned nWithOffsets = 0;

  for (unsigned temperamentI = 0; temperamentI < nTemperaments;
       ++temperamentI) {
    const GOTemperament &temperament
      = temperaments.GetTemperament(temperamentI);
    bool hasOffset = false;

    // a live temperament reads an external source (the MTS-ESP master of the
    // machine), so its offsets are not fixed
    if (!dynamic_cast<const GOTemperamentLive *>(&temperament)) {
      for (unsigned noteI = 0; noteI < N_NOTES; ++noteI) {
        const float offset = temperament.GetOffset(noteI);
        const unsigned pitchClass
          = noteI % GOSoundConversions::N_NOTES_PER_OCTAVE;

        GOAssert(
          offset == temperament.GetOffset(pitchClass),
          std::format(
            "{}: the offset of note {} should equal the one of note {}",
            temperament.GetName().ToStdString(),
            noteI,
            pitchClass));
        if (offset != 0)
          hasOffset = true;
      }
    }
    if (hasOffset)
      ++nWithOffsets;
  }
  // the loop above really compared non-zero offsets
  GOAssert(
    nWithOffsets >= MIN_N_TEMPERAMENTS_WITH_OFFSETS,
    std::format(
      "At least {} of {} temperaments should have offsets, got {}",
      MIN_N_TEMPERAMENTS_WITH_OFFSETS,
      nTemperaments,
      nWithOffsets));
}

void GOTestTemperament::TestCentOffsetsByPitchClass() {
  GOTemperamentList temperaments;

  temperaments.InitTemperaments();

  // the table of this temperament starts with C: C 10.26, C# -13.69,
  // D# 9.78, G# -17.11
  const GOTemperament &temperament
    = temperaments.GetTemperament(wxT("Mersenne's Improved Meantone 1"));
  const bool isC = std::abs(temperament.GetOffset(60) - 10.26f) < 1e-3;
  const bool isCSharp = std::abs(temperament.GetOffset(61) + 13.69f) < 1e-3;
  const bool isDSharp = std::abs(temperament.GetOffset(255) - 9.78f) < 1e-3;
  const bool isGSharp = std::abs(temperament.GetOffset(128) + 17.11f) < 1e-3;

  GOAssert(
    isC && isCSharp && isDSharp && isGSharp,
    "A cent temperament should give each note the offset of its pitch class "
    "from the table");
}

void GOTestTemperament::TestSnapshotFoldsHighNotes() {
  const TestLiveTemperament description;
  GOTemperamentLive::Snapshot snapshot(description);
  std::vector<float> liveOffsets(N_LIVE_NOTES);

  // the offset of a live note is its note number
  for (unsigned noteI = 0; noteI < N_LIVE_NOTES; ++noteI)
    liveOffsets[noteI] = noteI;
  snapshot.UpdateSnapshot(liveOffsets);

  for (unsigned noteI = 0; noteI < N_LIVE_NOTES; ++noteI)
    GOAssert(
      snapshot.GetOffset(noteI) == noteI,
      std::format("Note {} should have its own offset", noteI));
  GOAssert(
    snapshot.GetOffset(128) == 116 && snapshot.GetOffset(139) == 127
      && snapshot.GetOffset(140) == 116 && snapshot.GetOffset(255) == 123,
    "A note above the live ones should be folded down by octaves into the "
    "last live octave");
}

void GOTestTemperament::TestSnapshotDetectsChanges() {
  const TestLiveTemperament description;
  GOTemperamentLive::Snapshot snapshot(description);
  std::vector<float> liveOffsets(N_LIVE_NOTES, 0);

  GOAssert(
    snapshot.GetName() == description.GetName()
      && !snapshot.IsTemperamentOriginalBased(),
    "A snapshot should take the name and the base of its description");
  GOAssert(
    snapshot.UpdateSnapshot(liveOffsets),
    "The first offsets should change the empty snapshot");

  // the swap has left the empty vector of the snapshot here
  liveOffsets.assign(N_LIVE_NOTES, 0);
  GOAssert(
    !snapshot.UpdateSnapshot(liveOffsets),
    "The same offsets should not change the snapshot");

  liveOffsets[61] = 25;
  GOAssert(
    snapshot.UpdateSnapshot(liveOffsets) && snapshot.GetOffset(61) == 25,
    "A changed offset should be taken");
  GOAssert(
    liveOffsets.size() == N_LIVE_NOTES && liveOffsets[61] == 0,
    "The old offsets should be given back for reuse");
}

#if defined(GO_USE_MTS_ESP)
void GOTestTemperament::TestMtsEspIsListedAndLive() {
  GOTemperamentList temperaments;

  temperaments.InitTemperaments();

  const GOTemperament &temperament
    = temperaments.GetTemperament(wxT("MTS-ESP"));

  GOAssert(
    temperament.GetName() == wxT("MTS-ESP")
      && dynamic_cast<const GOTemperamentLive *>(&temperament),
    "The temperament list should contain the live MTS-ESP temperament");
  GOAssert(
    !temperament.IsTemperamentOriginalBased(),
    "The MTS-ESP temperament should be based on the equal temperament");
}

void GOTestTemperament::TestMtsEspOffsetsByNoteNumber() {
  // a fake master: every note is retuned by its note number in cents
  auto oSource = std::make_unique<GOTestMtsEspSource>();

  for (unsigned n = oSource->m_retunings.size(), i = 0; i < n; i++)
    oSource->m_retunings[i] = i / 100.0;

  GOTestMtsEspSource *pSource = oSource.get();
  const GOTemperamentMtsEsp temperament(std::move(oSource));
  std::vector<float> liveOffsets;

  temperament.FetchLiveOffsets(liveOffsets);
  GOAssert(
    liveOffsets.size() == GOTemperamentMtsEsp::MAX_NOTE_NUMBER + 1,
    "All notes of the master should be live");
  for (unsigned n = liveOffsets.size(), noteI = 0; noteI < n; ++noteI)
    GOAssert(
      std::abs(liveOffsets[noteI] - noteI) < 1e-3,
      std::format(
        "Note {} should get the master's retuning of note {} in cents, got {}",
        noteI,
        noteI,
        liveOffsets[noteI]));

  // the retunings of 0 Hz and of a frequency that is not a number
  pSource->m_retunings[60] = -std::numeric_limits<double>::infinity();
  pSource->m_retunings[61] = std::numeric_limits<double>::quiet_NaN();
  temperament.FetchLiveOffsets(liveOffsets);
  GOAssert(
    liveOffsets[60] == 0 && liveOffsets[61] == 0,
    "A retuning that is not finite should give no offset");

  // the retunings of 200 semitones down and up
  pSource->m_retunings[60] = -200;
  pSource->m_retunings[61] = 200;
  temperament.FetchLiveOffsets(liveOffsets);
  GOAssert(
    liveOffsets[60] == -GOTemperamentMtsEsp::MAX_OFFSET_CENTS
      && liveOffsets[61] == GOTemperamentMtsEsp::MAX_OFFSET_CENTS,
    "A retuning too large for the resampler should be limited");
}

void GOTestTemperament::TestMtsEspStatus() {
  auto oSource = std::make_unique<GOTestMtsEspSource>();
  GOTestMtsEspSource *pSource = oSource.get();

  pSource->m_ScaleName = wxT("Meantone");

  const GOTemperamentMtsEsp temperament(std::move(oSource));

  GOAssert(
    GOTemperament(wxT("Fixed")).GetStatus().IsEmpty(),
    "A temperament without a source should have no status");
  GOAssert(
    temperament.GetStatus() == _("no master"),
    "Without a master the status should say so, not the local scale name");
  pSource->m_IsMasterRunning = true;
  GOAssert(
    temperament.GetStatus() == wxT("Meantone"),
    "With a master the status should be the name of its scale");
  pSource->m_ScaleName = wxT("werckmeister_III_well_temperament");
  GOAssert(
    temperament.GetStatus() == wxT("werckmeister_II..."),
    "A word of the scale name too long for the label should be shortened, "
    "got: "
      + temperament.GetStatus().ToStdString());
  pSource->m_ScaleName = wxEmptyString;
  GOAssert(
    temperament.GetStatus() == _("connected"),
    "With a master whose scale has no name the status should be connected");
}

void GOTestTemperament::TestMtsEspShortenLongWords() {
  const wxString maxWord(wxT('a'), GOTemperamentMtsEsp::MAX_WORD_LENGTH);
  const wxString longWord = maxWord + wxT("b");
  const wxString shortenedWord
    = maxWord.Left(GOTemperamentMtsEsp::MAX_WORD_LENGTH - 3) + wxT("...");

  GOAssert(
    GOTemperamentMtsEsp::shortenLongWords(wxT("Andreas Werckmeister 1691"))
      == wxT("Andreas Werckmeister 1691"),
    "Words that fit should be kept");
  GOAssert(
    GOTemperamentMtsEsp::shortenLongWords(maxWord) == maxWord,
    "A word of the maximal length should be kept");
  GOAssert(
    GOTemperamentMtsEsp::shortenLongWords(
      wxT("1/4 ") + longWord + wxT("  meantone\\x"))
      == wxT("1/4 ") + shortenedWord + wxT("  meantone\\x"),
    "Only a too long word should be shortened, to the maximal length, the "
    "spaces and backslashes kept");
}
#endif // GO_USE_MTS_ESP

void GOTestTemperament::run() {
  GO_RUN_TEST(TestOriginalHasNoOffset())
  GO_RUN_TEST(TestNotLiveOffsetsRepeatEveryOctave())
  GO_RUN_TEST(TestCentOffsetsByPitchClass())
  GO_RUN_TEST(TestSnapshotFoldsHighNotes())
  GO_RUN_TEST(TestSnapshotDetectsChanges())
#if defined(GO_USE_MTS_ESP)
  GO_RUN_TEST(TestMtsEspIsListedAndLive())
  GO_RUN_TEST(TestMtsEspOffsetsByNoteNumber())
  GO_RUN_TEST(TestMtsEspStatus())
  GO_RUN_TEST(TestMtsEspShortenLongWords())
#endif // GO_USE_MTS_ESP
}
