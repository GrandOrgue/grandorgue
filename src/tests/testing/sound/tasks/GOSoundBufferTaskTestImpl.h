/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDBUFFERTASKTESTIMPL_H
#define GOSOUNDBUFFERTASKTESTIMPL_H

#include "scheduler/GOSchedulerThread.h"
#include "sound/tasks/GOSoundBufferTaskBase.h"

/**
 * A stub GOSoundBufferTaskBase with a caller-chosen channel count and frame
 * count. Shared between performance tests that need an input buffer to fill
 * directly (GOTestPerfSoundOutputTask and GOTestPerfSoundRecorderTask).
 */
class GOSoundBufferTaskTestImpl : public GOSoundBufferTaskBase {
public:
  /**
   * @param nChannels the number of channels of the buffer
   * @param nFrames the number of frames in each channel
   */
  GOSoundBufferTaskTestImpl(unsigned nChannels, unsigned nFrames);

  /**
   * Completes the stub round immediately.
   * @param pThread ignored
   * @return true
   */
  bool DoRun(GOSchedulerThread *pThread) override;

  /**
   * Does nothing: the test fills the buffer directly.
   * @param isToComplete ignored
   * @param pThread ignored
   */
  void EnsureBufferReady(
    bool isToComplete, GOSchedulerThread *pThread = nullptr) override;
};

#endif /* GOSOUNDBUFFERTASKTESTIMPL_H */
