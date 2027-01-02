/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2024-2027 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundBufferMonoMutable.h"

#include <cstring>
#include <format>
#include <numeric>
#include <vector>

#include "sound/buffer/GOSoundBufferMonoMutable.h"

#include "GOTestScope.h"

const std::string GOTestSoundBufferMonoMutable::TEST_NAME
  = "GOTestSoundBufferMonoMutable";

void GOTestSoundBufferMonoMutable::TestConstructorAndBasicProperties() {
  const unsigned nFrames = 5;

  std::vector<GOSoundBuffer::Item> data(nFrames);
  std::iota(data.begin(), data.end(), 1.0f);

  GOSoundBufferMonoMutable buffer(data.data(), nFrames);

  AssertDimensions("ConstructorAndBasicProperties", buffer, 1, nFrames);

  GOAssert(
    buffer.GetData() == data.data(),
    std::format(
      "GetData() should return pointer to original data (expected: {}, got: "
      "{})",
      static_cast<const void *>(data.data()),
      static_cast<const void *>(buffer.GetData())));

  GOAssert(
    buffer.GetNItems() == nFrames,
    std::format(
      "GetNItems() should return {} (got: {})", nFrames, buffer.GetNItems()));

  // Check data
  GOAssert(
    std::memcmp(buffer.GetData(), data.data(), buffer.GetNBytes()) == 0,
    "Buffer data should match original data");
}

void GOTestSoundBufferMonoMutable::TestGetSubBuffer() {
  const unsigned nFrames = 6;

  std::vector<GOSoundBuffer::Item> data(nFrames);

  for (unsigned frameI = 0; frameI < nFrames; ++frameI)
    data[frameI] = static_cast<float>(frameI * 10);

  GOSoundBufferMonoMutable buffer(data.data(), nFrames);

  // GetSubBuffer from the beginning
  GOSoundBufferMonoMutable sub1 = buffer.GetSubBuffer(0, 2);
  AssertDimensions("GetSubBuffer sub1", sub1, 1, 2);

  GOAssert(
    sub1.GetData() == data.data(),
    std::format(
      "GetSubBuffer at frameIndex 0 should point to same data (expected: {}, "
      "got: {})",
      static_cast<const void *>(data.data()),
      static_cast<const void *>(sub1.GetData())));

  // GetSubBuffer with firstFrameIndex
  const unsigned firstFrameIndex = 2;
  const unsigned subNFrames = 2;
  GOSoundBufferMonoMutable sub2
    = buffer.GetSubBuffer(firstFrameIndex, subNFrames);

  AssertDimensions("GetSubBuffer", sub2, 1, subNFrames);

  GOAssert(
    sub2.GetData() == data.data() + firstFrameIndex,
    std::format(
      "GetSubBuffer at firstFrameIndex {} should point to correct position",
      firstFrameIndex));

  // Modify data through sub-buffer
  sub2.GetData()[0] = 99.0f;
  GOAssert(
    data[firstFrameIndex] == 99.0f,
    std::format(
      "Original data should be modified through GetSubBuffer (expected: 99.0, "
      "got: {})",
      data[firstFrameIndex]));
}

void GOTestSoundBufferMonoMutable::TestCopyMonoFromChannel(
  GOSoundBufferMonoMutable &monoBuffer,
  const GOSoundBuffer &srcBuffer,
  unsigned channelI) {
  monoBuffer.FillWithSilence();
  monoBuffer.CopyChannelFrom(srcBuffer, channelI);

  const unsigned srcNChannels = srcBuffer.GetNChannels();
  const unsigned nFrames = monoBuffer.GetNFrames();

  for (unsigned frameI = 0; frameI < nFrames; ++frameI) {
    const float gotValue = monoBuffer.GetData()[frameI];
    const float expectedValue
      = srcBuffer.GetData()[frameI * srcNChannels + channelI];

    GOAssert(
      gotValue == expectedValue,
      std::format(
        "Channel {}, frame {} should be {} (got: {})",
        channelI,
        frameI,
        expectedValue,
        gotValue));
  }
}

void GOTestSoundBufferMonoMutable::TestAddMonoFromChannel(
  GOSoundBufferMonoMutable &monoBuffer,
  const GOSoundBuffer &srcBuffer,
  unsigned channelI) {
  const unsigned nFrames = monoBuffer.GetNFrames();
  std::vector<GOSoundBuffer::Item> oldData(nFrames);

  std::memcpy(oldData.data(), monoBuffer.GetData(), monoBuffer.GetNBytes());

  monoBuffer.AddChannelFrom(srcBuffer, channelI);

  const unsigned srcNChannels = srcBuffer.GetNChannels();

  for (unsigned frameI = 0; frameI < nFrames; ++frameI) {
    const float gotValue = monoBuffer.GetData()[frameI];
    const float expectedValue
      = oldData[frameI] + srcBuffer.GetData()[frameI * srcNChannels + channelI];

    GOAssert(
      gotValue == expectedValue,
      std::format(
        "AddChannelFrom channel {}, frame {} should be {} (got: {})",
        channelI,
        frameI,
        expectedValue,
        gotValue));
  }
}

void GOTestSoundBufferMonoMutable::TestCopyChannelFrom() {
  const unsigned srcNChannels = 3;
  const unsigned nSrcFrames = 4;
  const unsigned srcNItems = srcNChannels * nSrcFrames;

  // Create multi-channel source buffer
  std::vector<GOSoundBuffer::Item> srcData(srcNItems);

  fillWithSequential(srcData.data(), srcNItems, 1.0f);

  GOSoundBuffer srcBuffer(srcData.data(), srcNChannels, nSrcFrames);

  // Create mono destination buffer
  std::vector<GOSoundBuffer::Item> monoData(nSrcFrames, 0.0f);
  GOSoundBufferMonoMutable monoBuffer(monoData.data(), nSrcFrames);

  TestCopyMonoFromChannel(monoBuffer, srcBuffer, 0);
  TestCopyMonoFromChannel(monoBuffer, srcBuffer, 1);
  TestCopyMonoFromChannel(monoBuffer, srcBuffer, 2);
}

void GOTestSoundBufferMonoMutable::TestAddChannelFrom() {
  const unsigned srcNChannels = 3;
  const unsigned nSrcFrames = 4;
  const unsigned srcNItems = srcNChannels * nSrcFrames;

  // Create multi-channel source buffer
  std::vector<GOSoundBuffer::Item> srcData(srcNItems);

  fillWithSequential(srcData.data(), srcNItems, 1.0f);

  GOSoundBuffer srcBuffer(srcData.data(), srcNChannels, nSrcFrames);

  // Create mono destination buffer
  std::vector<GOSoundBuffer::Item> monoData(nSrcFrames);
  GOSoundBufferMonoMutable monoBuffer(monoData.data(), nSrcFrames);

  for (unsigned channelI = 0; channelI < srcNChannels; ++channelI) {
    fillWithSequential(monoBuffer, 100.0f * static_cast<float>(channelI + 1));
    TestAddMonoFromChannel(monoBuffer, srcBuffer, channelI);
  }
}

void GOTestSoundBufferMonoMutable::TestInvalidBuffer() {
  // Buffer with null pointer
  GOSoundBufferMonoMutable nullBuffer(nullptr, 4);
  GOAssert(
    !nullBuffer.IsValid(), "Buffer with null data pointer should be invalid");

  // Buffer with zero frames
  float dummyData[1];
  GOSoundBufferMonoMutable zeroFramesBuffer(dummyData, 0);
  GOAssert(
    !zeroFramesBuffer.IsValid(), "Buffer with 0 frames should be invalid");

  // Valid buffer with one frame
  float singleFrame = 1.0f;
  GOSoundBufferMonoMutable singleBuffer(&singleFrame, 1);
  GOAssert(singleBuffer.IsValid(), "Buffer with 1 frame should be valid");

  GOAssert(
    singleBuffer.GetNItems() == 1,
    std::format(
      "Buffer with 1 frame should have 1 total item (got: {})",
      singleBuffer.GetNItems()));
}

void GOTestSoundBufferMonoMutable::TestEdgeCases() {
  // Large mono buffer
  const unsigned largeNFrames = 10000;

  std::vector<GOSoundBuffer::Item> largeData(largeNFrames);
  std::fill(largeData.begin(), largeData.end(), 0.5f);

  GOSoundBufferMonoMutable largeBuffer(largeData.data(), largeNFrames);

  GOAssert(largeBuffer.IsValid(), "Large mono buffer should be valid");

  // GetSubBuffer at the very end
  GOSoundBufferMonoMutable lastFrame
    = largeBuffer.GetSubBuffer(largeNFrames - 1, 1);
  AssertDimensions("EdgeCases lastFrame", lastFrame, 1, 1);

  // GetSubBuffer of entire length
  GOSoundBufferMonoMutable fullBuffer
    = largeBuffer.GetSubBuffer(0, largeNFrames);
  GOAssert(fullBuffer.IsValid(), "GetSubBuffer of full length should be valid");

  GOAssert(
    fullBuffer.GetData() == largeData.data(),
    "GetSubBuffer of full length should point to same data");

  // Test CopyChannelFrom with stereo buffer
  const unsigned stereoNChannels = 2;
  const unsigned stereoNItems = stereoNChannels * largeNFrames;
  std::vector<GOSoundBuffer::Item> stereoData(stereoNItems);

  for (unsigned itemI = 0; itemI < stereoNItems; ++itemI)
    stereoData[itemI] = static_cast<float>(itemI % 100);

  GOSoundBuffer stereoBuffer(stereoData.data(), stereoNChannels, largeNFrames);

  // Copy from left channel
  std::vector<GOSoundBuffer::Item> monoResult(largeNFrames, 0.0f);
  GOSoundBufferMonoMutable monoResultBuffer(monoResult.data(), largeNFrames);

  monoResultBuffer.CopyChannelFrom(stereoBuffer, 0);

  // Verify left channel data
  for (unsigned frameI = 0; frameI < largeNFrames; ++frameI)
    GOAssert(
      monoResult[frameI] == stereoData[frameI * stereoNChannels],
      std::format("Left channel frame {} mismatch", frameI));
}

void GOTestSoundBufferMonoMutable::run() {
  GO_RUN_TEST(TestConstructorAndBasicProperties())
  GO_RUN_TEST(TestGetSubBuffer())
  GO_RUN_TEST(TestCopyChannelFrom())
  GO_RUN_TEST(TestAddChannelFrom())
  GO_RUN_TEST(TestInvalidBuffer())
  GO_RUN_TEST(TestEdgeCases())
}