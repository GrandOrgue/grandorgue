/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDTREMULANTVIBRATOMAPPER_H
#define GOSOUNDTREMULANTVIBRATOMAPPER_H

#include "sound/effects/GOSoundVibratoProcessor.h"

#include "GOSoundTremulantChunkMapper.h"

/**
 * Drives one GOSoundVibratoProcessor from one GOSoundTremulantTask: passes the
 * task's pitch rate chunk (GetPitchRateChunk()) to SetPitchRateChunk().
 */
using GOSoundTremulantVibratoMapper = GOSoundTremulantChunkMapper<
  GOSoundVibratoProcessor,
  &GOSoundTremulantTask::GetPitchRateChunk,
  &GOSoundVibratoProcessor::SetPitchRateChunk>;

#endif /* GOSOUNDTREMULANTVIBRATOMAPPER_H */
