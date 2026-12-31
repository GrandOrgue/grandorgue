/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTemperamentMtsEsp.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstdint>
#include <limits>
#include <utility>

#include <libMTSClient.h>
#include <wx/arrstr.h>
#include <wx/intl.h>

#include "sound/dsp-kernels/GOSoundConversions.h"

static_assert(
  std::numeric_limits<float>::is_iec559, "The bit test below needs IEEE 754");

// The IEEE 754 binary32 exponent field: all ones for NaN and infinity
static constexpr uint32_t FLOAT_EXPONENT_MASK = 0x7f800000u;

/**
 * Whether the float is neither NaN nor infinity, tested on its bits: the
 * release build is compiled with -ffast-math (-ffinite-math-only), where
 * std::isfinite() is not reliable
 * @param value the float to test
 * @return true if the float is finite
 */
static bool is_finite(float value) {
  return (std::bit_cast<uint32_t>(value) & FLOAT_EXPONENT_MASK)
    != FLOAT_EXPONENT_MASK;
}

namespace {
/**
 * The source reading the MTS-ESP master of this process through the MTS-ESP
 * library. It owns the MTS-ESP client: it registers it when it first reads a
 * tuning and deregisters it when it is destroyed, while the MTS-ESP library is
 * still loaded (deregistering at process exit crashes on Windows, where the
 * library is already detached by then).
 *
 * It is read on the main thread only (temperament selection, MIDI events and
 * the organ timer all run there), so the first reading registers the client
 * without locking.
 */
class GOMtsEspClientSource : public GOTemperamentMtsEsp::Source {
private:
  using ClientPtr = std::unique_ptr<MTSClient, void (*)(MTSClient *)>;

  /** The MTS-ESP client, registered at the first reading */
  ClientPtr o_client;

  /**
   * Registers the client if it is not registered yet
   * @return the registered client
   */
  MTSClient *EnsureClientRegistered();

public:
  /** Creates the source with the MTS-ESP client not registered yet */
  GOMtsEspClientSource() : o_client(nullptr, MTS_DeregisterClient) {}

  /**
   * Reads the master's retuning of a note for all MIDI channels
   * @param noteNumber the MIDI note number, 0-MAX_NOTE_NUMBER
   * @return the retuning in semitones
   */
  double GetRetuning(unsigned noteNumber) override;

  /**
   * Asks the MTS-ESP library whether a master is registered in it
   * @return true if a master is running
   */
  bool IsMasterRunning() override;

  /**
   * Reads the name of the master's scale
   * @return the name, empty if the master has none
   */
  wxString GetScaleName() override;
};

MTSClient *GOMtsEspClientSource::EnsureClientRegistered() {
  if (!o_client)
    o_client.reset(MTS_RegisterClient());
  return o_client.get();
}

double GOMtsEspClientSource::GetRetuning(unsigned noteNumber) {
  assert(noteNumber <= GOTemperamentMtsEsp::MAX_NOTE_NUMBER);

  // channel -1: the master's tuning for all channels
  return MTS_RetuningInSemitones(
    EnsureClientRegistered(), static_cast<char>(noteNumber), -1);
}

bool GOMtsEspClientSource::IsMasterRunning() {
  return MTS_HasMaster(EnsureClientRegistered());
}

wxString GOMtsEspClientSource::GetScaleName() {
  return wxString::FromUTF8(MTS_GetScaleName(EnsureClientRegistered()));
}
} // namespace

GOTemperamentMtsEsp::GOTemperamentMtsEsp()
  : GOTemperamentMtsEsp(std::make_unique<GOMtsEspClientSource>()) {}

GOTemperamentMtsEsp::GOTemperamentMtsEsp(std::unique_ptr<Source> oSource)
  : GOTemperamentLive(wxTRANSLATE("MTS-ESP"), wxEmptyString, false),
    o_source(std::move(oSource)) {}

wxString GOTemperamentMtsEsp::shortenLongWords(const wxString &name) {
  const wxString ellipsis = wxT("...");

  // '\0': no escape character, a backslash in the name stays as it is
  wxArrayString words = wxSplit(name, ' ', '\0');

  for (wxString &word : words)
    if (word.length() > MAX_WORD_LENGTH)
      word = word.Left(MAX_WORD_LENGTH - ellipsis.length()) + ellipsis;
  return wxJoin(words, ' ', '\0');
}

void GOTemperamentMtsEsp::FetchLiveOffsets(
  std::vector<float> &outOffsets) const {
  const unsigned nLiveNotes = MAX_NOTE_NUMBER + 1;

  outOffsets.resize(nLiveNotes);

  float *pOffset = outOffsets.data();

  for (unsigned noteI = 0; noteI < nLiveNotes; ++noteI) {
    const float offset
      = GOSoundConversions::CENTS_PER_NOTE * o_source->GetRetuning(noteI);

    // a master may give any frequency, also one that has no offset, such as
    // 0 Hz
    *pOffset++ = is_finite(offset)
      ? std::clamp(offset, -MAX_OFFSET_CENTS, MAX_OFFSET_CENTS)
      : 0;
  }
}

wxString GOTemperamentMtsEsp::GetStatus() const {
  wxString status = _("no master");

  // the scale name is read only from a running master: without one the
  // client gives the name of its own local table
  if (o_source->IsMasterRunning()) {
    const wxString scaleName = o_source->GetScaleName();

    status = scaleName.IsEmpty() ? _("connected") : shortenLongWords(scaleName);
  }
  return status;
}
