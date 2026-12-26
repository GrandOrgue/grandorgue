/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTSOUNDTREMULANTAMPPROCESSOR_H
#define GOTESTSOUNDTREMULANTAMPPROCESSOR_H

#include <string>

#include "GOTest.h"

/**
 * Tests GOSoundTremulantAmpProcessor, together with its empty state
 * GOSoundProcessorStatelessState: the bypass, the chunk, the lifecycle through
 * a processing chain.
 */
class GOTestSoundTremulantAmpProcessor : public GOTest {
private:
  static const std::string TEST_NAME;

  /** Without a chunk (nullptr) the buffer stays untouched, bit for bit. */
  void TestBypass();

  /** A chunk multiplies every channel by gain / UNIT_AMP frame by frame. */
  void TestChunk();

  /** The chunk may change between periods; EnsureSetup() resets it. */
  void TestChunkChanges();

  /**
   * Through a GOSoundProcessingChain: CreateState() gives an empty state, the
   * chain state's Reset() is harmless, and two chain states of one chain give
   * the same output for the same chunk.
   */
  void TestInChain();

public:
  std::string GetName() override { return TEST_NAME; }
  void run() override;
};

#endif /* GOTESTSOUNDTREMULANTAMPPROCESSOR_H */
