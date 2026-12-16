/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDSINEPROVIDERTESTIMPL_H
#define GOSOUNDSINEPROVIDERTESTIMPL_H

#include "sound/providers/GOSoundProvider.h"

class GOMemoryPool;

/**
 * A sound provider for tests that start a sampler and do not care what it
 * plays: a looped mono sine and a short fade-out release.
 */
class GOSoundSineProviderTestImpl : public GOSoundProvider {
public:
  GOSoundSineProviderTestImpl();

  /**
   * Builds the attack (one period of a sine, looped) and the release.
   * @param pool the pool for the audio sections
   * @param amplitudePercent the sine amplitude in percent of the full scale;
   *   0 makes a silent provider that still plays, loops and releases
   */
  void Create(GOMemoryPool &pool, unsigned amplitudePercent);
};

#endif /* GOSOUNDSINEPROVIDERTESTIMPL_H */
