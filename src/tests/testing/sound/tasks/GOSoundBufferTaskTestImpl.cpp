/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSoundBufferTaskTestImpl.h"

GOSoundBufferTaskTestImpl::GOSoundBufferTaskTestImpl(
  unsigned nChannels, unsigned nFrames)
  : GOSoundBufferTaskBase(PRIORITY_AUDIOGROUP, false, nChannels, nFrames) {}

bool GOSoundBufferTaskTestImpl::DoRun(GOSchedulerThread *pThread) {
  return true;
}

void GOSoundBufferTaskTestImpl::EnsureBufferReady(
  bool isToComplete, GOSchedulerThread *pThread) {}
