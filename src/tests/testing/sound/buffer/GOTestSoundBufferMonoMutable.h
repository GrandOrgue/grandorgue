/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2024-2027 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDMUTABLEBUFFERMONO_H
#define GOTESTSOUNDMUTABLEBUFFERMONO_H

#include "sound/buffer/GOSoundBufferMonoMutable.h"

#include "GOTestSoundBufferBase.h"

class GOTestSoundBufferMonoMutable : public GOTestSoundBufferBase {
private:
  static const std::string TEST_NAME;

  void TestCopyMonoFromChannel(
    GOSoundBufferMonoMutable &monoBuffer,
    const GOSoundBuffer &srcBuffer,
    unsigned channelI);
  void TestAddMonoFromChannel(
    GOSoundBufferMonoMutable &monoBuffer,
    const GOSoundBuffer &srcBuffer,
    unsigned channelI);

  void TestConstructorAndBasicProperties();
  void TestGetSubBuffer();
  void TestCopyChannelFrom();
  void TestAddChannelFrom();
  void TestInvalidBuffer();
  void TestEdgeCases();

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTSOUNDMUTABLEBUFFERMONO_H */
