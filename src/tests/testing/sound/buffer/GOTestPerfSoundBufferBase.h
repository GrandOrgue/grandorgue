/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2024-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOTESTPERFSOUNDBUFFERBASE_H
#define GOTESTPERFSOUNDBUFFERBASE_H

#include <functional>
#include <string>
#include <vector>

#include "GOTest.h"

/**
 * One baseline expectation: the minimum throughput, in millions of items per
 * second, for a given buffer size in frames.
 */
struct GOTestPerfSoundBufferBaseline {
  unsigned m_BufferSize;
  double m_MItemsPerSecond;
};

/**
 * Shared performance-test infrastructure for sound buffer classes.
 * GOTestPerfSoundBufferMutable (interleaved) and
 * GOTestPerfSoundBufferPlanarMutable (planar) both derive from this, so the
 * baseline-comparison machinery is written once for both memory layouts;
 * each subclass supplies its own baseline tables and Test* cases.
 */
class GOTestPerfSoundBufferBase : public GOTest {
protected:
  std::vector<std::string> m_failedTests;

  /**
   * The shortest planned duration of one measurement at the baseline
   * throughput, seconds. A shorter window can be spoiled by a short scheduler
   * or CPU-frequency hiccup that exceeds the 10% margin of the baseline.
   * The default returned by GetMinMeasurementSeconds().
   */
  static constexpr double MIN_MEASUREMENT_SECONDS = 0.3;

  /**
   * Passes bufferSize through an out-of-line function defined in
   * GOTestPerfSoundBufferBase.cpp - one the caller's translation unit cannot
   * see the body of - so the optimizer can no longer prove it a compile-time
   * constant. Without this, the compiler fully unrolls the operation under
   * test (e.g. AddFrom()) into straight-line scalar code instead of the
   * packed vector loop real (runtime-sized) buffers get, making the test
   * measure a code path production traffic never actually takes.
   *
   * This relies on nothing but ordinary linkage across translation units
   * built without link-time optimization (the project does not enable LTO),
   * unlike a GCC/Clang inline-asm register barrier, so it works with any
   * compiler.
   * @param bufferSize the buffer size in frames to pass through
   * @return bufferSize, opaque to the optimizer at the call site
   */
  static unsigned getOpaqueSize(unsigned bufferSize);

  /**
   * Number of frames processed by one measurement of a performance test. The
   * number of iterations is this divided by the buffer size (see
   * GetNIterations()), so every measurement lasts about the same time
   * regardless of the buffer size: a small buffer gets many iterations and
   * is not left with a window too short to measure reliably. The default is
   * 1000000 iterations of a 128-frame buffer. A fast operation gets more
   * frames than this, see GetNIterations(). Overridable so a subclass with
   * an unusually large number of Test*() cases (e.g. one covering several
   * resampler/buffer-size combinations) can shorten its own total runtime
   * without affecting every other perf-test subclass's measurement
   * precision.
   */
  virtual unsigned GetNFrames() const { return 128000000; }

  /**
   * The shortest planned duration of one measurement at the baseline
   * throughput, seconds. Overridable by a suite with many cases whose total
   * runtime benefits from a shorter per-case window than the default
   * MIN_MEASUREMENT_SECONDS.
   * @return the minimum measurement duration in seconds, greater than 0
   */
  virtual double GetMinMeasurementSeconds() const {
    return MIN_MEASUREMENT_SECONDS;
  }

  /**
   * Returns the number of iterations of one measurement with a buffer of
   * bufferSize frames and nItemsPerFrame items per frame: the number of frames
   * divided by bufferSize, at least 1. The number of frames is GetNFrames(),
   * but at least the number of frames that the code running at
   * mItemsPerSecond processes in GetMinMeasurementSeconds(), so a fast
   * operation is not left with a window too short to measure reliably.
   * @param bufferSize the buffer size in frames
   * @param nItemsPerFrame the number of items processed per frame
   * @param mItemsPerSecond the expected throughput, millions of items per
   *   second
   */
  unsigned GetNIterations(
    unsigned bufferSize, unsigned nItemsPerFrame, double mItemsPerSecond) const;

  /**
   * Measures performance of operation.
   * @param nItemsPerIteration the number of items processed by one call of
   *   operation
   * @param nIterations how many times operation is called
   * @param operation the operation to measure
   * @return Throughput in millions of items per second
   */
  static double measurePerformance(
    unsigned nItemsPerIteration,
    unsigned nIterations,
    std::function<void()> operation);

  /**
   * Runs operation GetNIterations() times for the baseline's buffer size and
   * throughput, compares the measured throughput against baseline, prints a
   * PASS/FAIL line in MItems/s, and records failures into m_failedTests.
   * @param functionName the name of the measured operation for the report
   * @param baseline the minimum throughput and the buffer size of the case
   * @param nItemsPerFrame the number of items in one frame: channels,
   *   multiplied by the number of passes (e.g. two Process() calls)
   * @param operation the operation to measure
   */
  void RunAndEvaluateTest(
    const std::string &functionName,
    const GOTestPerfSoundBufferBaseline &baseline,
    unsigned nItemsPerFrame,
    std::function<void()> operation);

  /**
   * Fails the GOTest (via GOAssert) listing every case recorded by
   * RunAndEvaluateTest() that underperformed its baseline. Call at the end
   * of run().
   */
  void ReportFailedTests();

public:
  inline GOTestPerfSoundBufferBase() : GOTest(GOTest::PERF) {}
};

#endif /* GOTESTPERFSOUNDBUFFERBASE_H */
