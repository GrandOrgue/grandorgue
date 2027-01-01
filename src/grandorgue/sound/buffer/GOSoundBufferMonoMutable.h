/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2027 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDBUFFERMONOMUTABLE_H
#define GOSOUNDBUFFERMONOMUTABLE_H

#include "GOSoundBuffer.h"
#include "GOSoundBufferMutable.h"

/**
 * Specialized mutable buffer for mono operations.
 * Provides methods for working with single channel data.
 */
class GOSoundBufferMonoMutable : public GOSoundBufferMutable {
private:
  /**
   * Check if this buffer is compatible with another buffer.
   * For mono operations, we require same number of frames.
   */
  inline void AssertCompatibleWith(const GOSoundBuffer &otherBuffer) const {
    assert(IsValid());
    assert(otherBuffer.IsValid());
    assert(otherBuffer.GetNFrames() == GetNFrames());
    // Mono buffer should have exactly 1 channel
    assert(GetNChannels() == 1);
  }

public:
  // Constructor for mono mutable buffer
  inline GOSoundBufferMonoMutable(Item *pData, unsigned nFrames)
    : GOSoundBufferMutable(pData, 1, nFrames) {}
  inline GOSoundBufferMonoMutable(const GOSoundBufferMonoMutable &srcBuffer)
    = default;

protected:
  // Subclasses may create an invalid instance and then they may call Assign
  inline GOSoundBufferMonoMutable() : GOSoundBufferMutable() {}

public:
  // Override GetSubBuffer to return mono mutable version
  inline GOSoundBufferMonoMutable GetSubBuffer(
    unsigned firstFrameIndex, unsigned nFrames) {
    assert(firstFrameIndex + nFrames <= GetNFrames());
    return GOSoundBufferMonoMutable(
      GetData() + firstFrameIndex, // Mono buffer: frame index = item index
      nFrames);
  }

  /**
   * Copy data from a specific channel of a multi-channel source buffer.
   * This mono buffer must have the same number of frames as the source buffer.
   * @param srcBuffer Source buffer to copy from
   * @param srcChannel Channel number in source buffer to copy from (0-based)
   */
  inline void CopyChannelFrom(
    const GOSoundBuffer &srcBuffer, unsigned srcChannel) {
    AssertCompatibleWith(srcBuffer);
    assert(srcChannel < srcBuffer.GetNChannels());

    GOSoundBufferMutable::CopyChannelFrom(srcBuffer, srcChannel, 0);
  }

  /**
   * Add data from a specific channel of a multi-channel source buffer.
   * This mono buffer must have the same number of frames as the source
   * buffer.
   * @param srcBuffer Source buffer to add from
   * @param srcChannelI Channel index in source buffer to add from (0-based)
   */
  inline void AddChannelFrom(
    const GOSoundBuffer &srcBuffer, unsigned srcChannelI) {
    GOSoundBufferMutable::assertChannelsCompatible(
      *this, srcBuffer, srcChannelI, 0);

    GOSoundBufferMutable::AddChannelFrom(srcBuffer, srcChannelI, 0);
  }
};

#endif /* GOSOUNDBUFFERMONOMUTABLE_H */
