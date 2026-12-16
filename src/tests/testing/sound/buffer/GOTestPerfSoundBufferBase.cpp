/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2024-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundBufferBase.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <format>
#include <iostream>

// Deliberately out of line, so it stays a real cross-TU call (see
// getOpaqueSize() in the header) instead of being folded back into a
// compile-time constant by the optimizer.
unsigned GOTestPerfSoundBufferBase::getOpaqueSize(unsigned bufferSize) {
  return bufferSize;
}

unsigned GOTestPerfSoundBufferBase::GetNIterations(
  unsigned bufferSize, unsigned nItemsPerFrame, double mItemsPerSecond) const {
  const double minMeasurementSeconds = GetMinMeasurementSeconds();

  assert(bufferSize > 0);
  assert(nItemsPerFrame > 0);
  assert(minMeasurementSeconds > 0.0);

  // double: the frames of a fast operation may exceed the unsigned range
  const double nFramesPerSecond
    = mItemsPerSecond / static_cast<double>(nItemsPerFrame);
  const double nMinFrames = nFramesPerSecond * 1e6 * minMeasurementSeconds;
  const double nFrames = std::max<double>(GetNFrames(), nMinFrames);
  const double nIterations = nFrames / bufferSize;

  return nIterations >= 1 ? static_cast<unsigned>(nIterations) : 1;
}

double GOTestPerfSoundBufferBase::measurePerformance(
  unsigned nItemsPerIteration,
  unsigned nIterations,
  std::function<void()> operation) {
  assert(nItemsPerIteration > 0);
  assert(nIterations > 0);

  auto start = std::chrono::high_resolution_clock::now();

  for (unsigned iterationI = 0; iterationI < nIterations; ++iterationI) {
    operation();
  }

  auto end = std::chrono::high_resolution_clock::now();
  std::chrono::duration<double> elapsed = end - start;

  // Calculate millions of items per second
  const double nTotalItems
    = static_cast<double>(nItemsPerIteration) * nIterations;
  return (nTotalItems / elapsed.count()) / 1e6;
}

void GOTestPerfSoundBufferBase::RunAndEvaluateTest(
  const std::string &functionName,
  const GOTestPerfSoundBufferBaseline &baseline,
  unsigned nItemsPerFrame,
  std::function<void()> operation) {
  assert(nItemsPerFrame > 0);

  const unsigned nItemsPerIteration = baseline.m_BufferSize * nItemsPerFrame;
  const double nItemsPerSecond = measurePerformance(
    nItemsPerIteration,
    GetNIterations(
      baseline.m_BufferSize, nItemsPerFrame, baseline.m_MItemsPerSecond),
    operation);
  const bool hasPassed = nItemsPerSecond >= baseline.m_MItemsPerSecond;
  const double ratio = nItemsPerSecond / baseline.m_MItemsPerSecond;

#ifdef NDEBUG
  const char *buildMode = "Release";
#else
  const char *buildMode = "Debug  ";
#endif

  std::string message = std::format(
    "{:<7} {:<21} (size={:4}): {:8.1f} MItems/s (baseline: {:8.1f}, "
    "ratio: {:5.2f}x)",
    buildMode,
    functionName,
    baseline.m_BufferSize,
    nItemsPerSecond,
    baseline.m_MItemsPerSecond,
    ratio);

  const char *status = hasPassed ? "PASS" : "FAIL";
  std::cout << std::format("  [{}] {}\n", status, message);

  if (!hasPassed) {
    m_failedTests.push_back(message);
  }
}

void GOTestPerfSoundBufferBase::ReportFailedTests() {
  if (!m_failedTests.empty()) {
    std::string errorMsg
      = std::format("{} performance test(s) failed:\n", m_failedTests.size());
    for (const auto &failedTest : m_failedTests) {
      errorMsg += "  - " + failedTest + "\n";
    }
    GOAssert(false, errorMsg);
  }
}
