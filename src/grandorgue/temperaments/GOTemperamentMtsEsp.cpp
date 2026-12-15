/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTemperamentMtsEsp.h"

#include <cassert>
#include <memory>
#include <utility>

#include <libMTSClient.h>
#include <wx/arrstr.h>
#include <wx/intl.h>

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

  ClientPtr o_client;

  /**
   * Returns the client, registering it first if it is not registered yet
   */
  MTSClient *EnsureClientRegistered();

public:
  /** Creates the source with the MTS-ESP client not registered yet */
  GOMtsEspClientSource() : o_client(nullptr, MTS_DeregisterClient) {}

  /** Returns the master's retuning of a note in semitones, for all channels */
  double GetRetuning(unsigned noteNumber) override;

  /** Returns whether a master is connected */
  bool HasMaster() override;

  /** Returns the name of the master's scale, empty if it has none */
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

bool GOMtsEspClientSource::HasMaster() {
  return MTS_HasMaster(EnsureClientRegistered());
}

wxString GOMtsEspClientSource::GetScaleName() {
  return wxString::FromUTF8(MTS_GetScaleName(EnsureClientRegistered()));
}
} // namespace

GOTemperamentMtsEsp::GOTemperamentMtsEsp()
  : GOTemperamentMtsEsp(std::make_unique<GOMtsEspClientSource>()) {}

GOTemperamentMtsEsp::GOTemperamentMtsEsp(std::unique_ptr<Source> oSource)
  : GOTemperament(wxTRANSLATE("MTS-ESP"), wxEmptyString, false),
    o_source(std::move(oSource)) {}

// 116-127 is the highest octave of the MTS-ESP note range
static const unsigned FIRST_FOLDED_NOTE
  = GOTemperamentMtsEsp::MAX_NOTE_NUMBER - 11;

unsigned GOTemperamentMtsEsp::foldNoteNumber(unsigned noteNumber) {
  return noteNumber <= GOTemperamentMtsEsp::MAX_NOTE_NUMBER
    ? noteNumber
    : FIRST_FOLDED_NOTE + (noteNumber - FIRST_FOLDED_NOTE) % 12;
}

wxString GOTemperamentMtsEsp::shortenLongWords(const wxString &name) {
  const wxString ellipsis = wxT("...");
  // '\0': no escape character, a backslash in the name stays as it is
  wxArrayString words = wxSplit(name, ' ', '\0');

  for (wxString &word : words)
    if (word.length() > MAX_WORD_LENGTH)
      word = word.Left(MAX_WORD_LENGTH - ellipsis.length()) + ellipsis;
  return wxJoin(words, ' ', '\0');
}

float GOTemperamentMtsEsp::GetOffset(unsigned noteNumber) const {
  return 100 * o_source->GetRetuning(foldNoteNumber(noteNumber));
}

wxString GOTemperamentMtsEsp::GetStatus() const {
  wxString status = _("no master");

  // the scale name is read only from a connected master: without one the
  // client gives the name of its own local table
  if (o_source->HasMaster()) {
    const wxString scaleName = o_source->GetScaleName();

    status = scaleName.IsEmpty() ? _("connected") : shortenLongWords(scaleName);
  }
  return status;
}
