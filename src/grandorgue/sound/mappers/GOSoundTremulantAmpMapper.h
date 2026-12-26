/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDTREMULANTAMPMAPPER_H
#define GOSOUNDTREMULANTAMPMAPPER_H

#include "sound/effects/GOSoundTremulantAmpProcessor.h"

#include "GOSoundTremulantChunkMapper.h"

/**
 * Drives one GOSoundTremulantAmpProcessor from one GOSoundTremulantTask:
 * passes the task's amplitude chunk (GetAmpChunk()) to SetAmpChunk().
 */
using GOSoundTremulantAmpMapper = GOSoundTremulantChunkMapper<
  GOSoundTremulantAmpProcessor,
  &GOSoundTremulantTask::GetAmpChunk,
  &GOSoundTremulantAmpProcessor::SetAmpChunk>;

#endif /* GOSOUNDTREMULANTAMPMAPPER_H */
