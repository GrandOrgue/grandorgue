/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDPROCESSORSTATELESSSTATE_H
#define GOSOUNDPROCESSORSTATELESSSTATE_H

#include "GOSoundProcessorState.h"

/**
 * The state of a processor that has no DSP memory: the chain still creates,
 * resets and passes one state object per processor
 * (GOSoundProcessingChainState), so such a processor builds on this empty
 * one instead of defining a state class of its own.
 */
class GOSoundProcessorStatelessState : public GOSoundProcessorState {
public:
  /** Does nothing: there is no memory to clear */
  void Reset() override {}
};

#endif /* GOSOUNDPROCESSORSTATELESSSTATE_H */
