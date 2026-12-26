/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundTremulantAmpProcessor.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"
#include "sound/effects/GOSoundTremulantAmpProcessor.h"
#include "sound/processing/GOSoundProcessingChain.h"
#include "sound/processing/GOSoundProcessingChainState.h"

#include "GOTestScope.h"

const std::string GOTestSoundTremulantAmpProcessor::TEST_NAME
  = "GOTestSoundTremulantAmpProcessor";

static constexpr unsigned UNIT = GOSoundAmpModulation::UNIT_AMP;
static constexpr unsigned SAMPLE_RATE = 48000;

namespace {

/** A chain of one amplitude processor with a state, as the engine builds it */
class AmpChain {
private:
  GOSoundProcessingChain m_Chain;
  GOSoundTremulantAmpProcessor *p_Processor;

public:
  AmpChain(unsigned nChannels, unsigned nFrames) {
    auto oProcessor = std::make_unique<GOSoundTremulantAmpProcessor>();

    p_Processor = oProcessor.get();
    m_Chain.AddProcessor(std::move(oProcessor));
    m_Chain.EnsureSetup(nChannels, nFrames, SAMPLE_RATE);
  }

  GOSoundTremulantAmpProcessor &GetProcessor() { return *p_Processor; }

  /** @return a new chain state; the chain outlives it */
  std::unique_ptr<GOSoundProcessingChainState> CreateState() const {
    return m_Chain.CreateState();
  }
};

} // namespace

static bool is_bit_equal(
  const std::vector<float> &a, const std::vector<float> &b) {
  return a.size() == b.size()
    && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

void GOTestSoundTremulantAmpProcessor::TestBypass() {
  const unsigned nChannels = 2;
  const unsigned nFrames = 4;
  AmpChain chain(nChannels, nFrames);
  const std::unique_ptr<GOSoundProcessingChainState> oState
    = chain.CreateState();
  std::vector<float> data = {1.0f, -2.0f, 3.5f, 0.0f, -0.5f, 4.0f, 2.5f, -1.0f};
  const std::vector<float> original = data;
  GOSoundBufferPlanarMutable buffer(data.data(), nChannels, nFrames);

  // After EnsureSetup() the chunk is nullptr: a bypass
  oState->Process(buffer);
  GOAssert(
    is_bit_equal(data, original), "without a chunk the buffer must stay as is");
}

void GOTestSoundTremulantAmpProcessor::TestChunk() {
  const unsigned nChannels = 2;
  const unsigned nFrames = 3;
  AmpChain chain(nChannels, nFrames);
  const std::unique_ptr<GOSoundProcessingChainState> oState
    = chain.CreateState();
  std::vector<float> data(nChannels * nFrames, 4.0f);

  // The gains are 1/2, 1 and 2 of the unit
  const std::vector<uint16_t> gains = {UNIT / 2, UNIT, 2 * UNIT};
  GOSoundBufferPlanarMutable buffer(data.data(), nChannels, nFrames);

  chain.GetProcessor().SetAmpChunk(gains.data());
  oState->Process(buffer);
  GOAssert(
    is_bit_equal(data, {2.0f, 4.0f, 8.0f, 2.0f, 4.0f, 8.0f}),
    "every channel must be multiplied by the gains of the chunk");
}

void GOTestSoundTremulantAmpProcessor::TestChunkChanges() {
  const unsigned nFrames = 2;
  AmpChain chain(1, nFrames);
  const std::unique_ptr<GOSoundProcessingChainState> oState
    = chain.CreateState();
  GOSoundTremulantAmpProcessor &processor = chain.GetProcessor();
  const std::vector<uint16_t> gainsA = {UNIT / 2, UNIT / 2};
  const std::vector<uint16_t> gainsB = {2 * UNIT, 0};
  std::vector<float> data(nFrames, 4.0f);
  GOSoundBufferPlanarMutable buffer(data.data(), 1, nFrames);

  processor.SetAmpChunk(gainsA.data());
  oState->Process(buffer);
  GOAssert(is_bit_equal(data, {2.0f, 2.0f}), "the first chunk");

  // The next period brings another chunk
  data.assign(nFrames, 4.0f);
  processor.SetAmpChunk(gainsB.data());
  oState->Process(buffer);
  GOAssert(is_bit_equal(data, {8.0f, 0.0f}), "the second chunk");

  // EnsureSetup() resets the chunk to the bypass
  processor.EnsureSetup(1, nFrames, SAMPLE_RATE);
  GOAssert(!processor.p_AmpChunk, "EnsureSetup() must reset the chunk");
}

void GOTestSoundTremulantAmpProcessor::TestInChain() {
  const unsigned nFrames = 3;
  AmpChain chain(1, nFrames);
  const std::unique_ptr<GOSoundProcessingChainState> oStateA
    = chain.CreateState();
  const std::unique_ptr<GOSoundProcessingChainState> oStateB
    = chain.CreateState();
  const std::vector<uint16_t> gains = {UNIT / 2, UNIT, 2 * UNIT};
  const std::vector<float> expected = {2.0f, 4.0f, 8.0f};
  std::vector<float> dataA(nFrames, 4.0f);
  std::vector<float> dataB(nFrames, 4.0f);
  GOSoundBufferPlanarMutable bufferA(dataA.data(), 1, nFrames);
  GOSoundBufferPlanarMutable bufferB(dataB.data(), 1, nFrames);

  GOAssert(
    oStateA->GetNStates() == 1,
    "the chain state must hold one (empty) state of the processor");
  chain.GetProcessor().SetAmpChunk(gains.data());

  // Two chain states of one chain give the same output for the same chunk
  oStateA->Process(bufferA);
  oStateB->Process(bufferB);
  GOAssert(
    is_bit_equal(dataA, expected) && is_bit_equal(dataB, expected),
    "both chain states must apply the chunk");

  // Reset() of the chain state is harmless: the next period is the same
  oStateA->Reset();
  dataA.assign(nFrames, 4.0f);
  oStateA->Process(bufferA);
  GOAssert(is_bit_equal(dataA, expected), "Reset() must not change the output");
}

void GOTestSoundTremulantAmpProcessor::run() {
  GO_RUN_TEST(TestBypass())
  GO_RUN_TEST(TestChunk())
  GO_RUN_TEST(TestChunkChanges())
  GO_RUN_TEST(TestInChain())
}
