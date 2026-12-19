/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundRecorderTask.h"

#include <iostream>
#include <string>

#include "sound/tasks/GOSoundRecorderTask.h"

#include "GOInt.h"
#include "GOSoundBufferTaskTestImpl.h"
#include "GOTestScope.h"

const std::string GOTestPerfSoundRecorderTask::TEST_NAME
  = "GOTestPerfSoundRecorderTask";

static constexpr unsigned TEST_SAMPLE_RATE = 96000;
static constexpr unsigned N_CHANNELS = 2;
static constexpr unsigned N_BUFFER_SIZES = 4;

// Baselines were measured on 2026-12-16..19 per case in six consecutive runs
// on local (Intel i7-8700K), x86 park runs, verification runs, and GitHub
// Actions CI runs (49886164018, 49996288810, 50031963065, 50035556167,
// 50040220397, 50078166509, 50237825379, 50241265986, 50253651092,
// 50297175084, 50312636143, 50460633341, 50483971691), for Release and Debug
// separately. Each baseline
// is 90% (-10% margin) of the worst valid observation in its series, rounded
// down to two significant figures (buffers-refactoring.md, 6.0).
// Format: {buffer_size, min_MItems_per_second}.
// In the Debug table the 8-bit throughput exceeds Release; this was
// reproduced in the x86 park measurements (buffer-I0b-baseline.md).
static constexpr GOTestPerfSoundBufferBaseline BASELINE_CONVERT_DATA_8BIT[] = {
#ifdef NDEBUG
  {32, 560},   // 560 MItems/s (lowered: min observed 626.3, -10%)
  {128, 780},  // 780 MItems/s (lowered: min observed 876.2, -10%)
  {512, 810},  // 810 MItems/s (lowered: min observed 906.6, -10%)
  {2048, 980}, // 980 MItems/s (lowered: min observed 1099.8, -10%)
#else

  {32, 800},    // 800 MItems/s (debug, lowered: min observed 894.8, -10%)
  {128, 930},   // 930 MItems/s (debug, lowered: min observed 1037.6, -10%)
  {512, 990},   // 990 MItems/s (debug, lowered: min observed 1104.7, -10%)
  {2048, 1000}, // 1000 MItems/s (debug, lowered: min observed 1164.1, -10%)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_CONVERT_DATA_16BIT[] = {
#ifdef NDEBUG
  {32, 1600},   // 1600 MItems/s (lowered: min observed 1809.5, -10%)
  {128, 1700},  // 1700 MItems/s (lowered: min observed 1970.6, -10%)
  {512, 1700},  // 1700 MItems/s (lowered: min observed 1989.7, -10%)
  {2048, 1700}, // 1700 MItems/s (lowered: min observed 1990.4, -10%)
#else

  {32, 900},   // 900 MItems/s (debug, lowered: min observed 1007.0, -10%)
  {128, 1000}, // 1000 MItems/s (debug, lowered: min observed 1216.2, -10%)
  {512, 1100}, // 1100 MItems/s (debug, lowered: min observed 1332.1, -10%)
  {2048, 950}, // 950 MItems/s (debug, lowered: min observed 1059.1, -10%)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_CONVERT_DATA_24BIT[] = {
#ifdef NDEBUG
  {32, 760},   // 760 MItems/s (lowered: min observed 852.0, -10%)
  {128, 830},  // 830 MItems/s (lowered: min observed 930.2, -10%)
  {512, 790},  // 790 MItems/s (lowered: min observed 888.1, -10%)
  {2048, 850}, // 850 MItems/s (lowered: min observed 954.1, -10%)
#else

  {32, 260},   // 260 MItems/s (debug, lowered: min observed 299.6, -10%)
  {128, 260},  // 260 MItems/s (debug, lowered: min observed 295.3, -10%)
  {512, 260},  // 260 MItems/s (debug, lowered: min observed 297.7, -10%)
  {2048, 280}, // 280 MItems/s (debug, lowered: min observed 320.3, -10%)
#endif
};

static constexpr GOTestPerfSoundBufferBaseline BASELINE_CONVERT_DATA_FLOAT[] = {
#ifdef NDEBUG
  {32, 2700},   // 2700 MItems/s (lowered: min observed 3052.8, -10%)
  {128, 2800},  // 2800 MItems/s (lowered: min observed 3215.1, -10%)
  {512, 2700},  // 2700 MItems/s (lowered: min observed 3031.0, -10%)
  {2048, 2600}, // 2600 MItems/s (lowered: min observed 2933.8, -10%)
#else

  {32, 1200},   // 1200 MItems/s (debug, lowered: min observed 1370.6, -10%)
  {128, 1600},  // 1600 MItems/s (debug, lowered: min observed 1833.4, -10%)
  {512, 1300},  // 1300 MItems/s (debug, lowered: min observed 1500.1, -10%)
  {2048, 1300}, // 1300 MItems/s (debug, lowered: min observed 1490.3, -10%)
#endif
};

template <class SampleT>
void GOTestPerfSoundRecorderTask::TestPerfConvertDataFormat(
  const std::string &functionName,
  const GOTestPerfSoundBufferBaseline *pBaselines) {
  std::cout << "\nPerformance test: " << functionName << "\n";

  for (unsigned baselineI = 0; baselineI < N_BUFFER_SIZES; baselineI++) {
    const GOTestPerfSoundBufferBaseline &baseline = pBaselines[baselineI];
    const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);
    GOSoundBufferTaskTestImpl stub(N_CHANNELS, nFrames);

    for (unsigned channelI = 0; channelI < N_CHANNELS; channelI++) {
      float *pData = stub.GetChannelBuffer(channelI).GetData();

      for (unsigned frameI = 0; frameI < nFrames; frameI++)
        pData[frameI] = (frameI % 2) ? -0.5f : 0.5f;
    }

    GOSoundRecorderTask recorder;

    recorder.SetSampleRate(TEST_SAMPLE_RATE);
    recorder.SetOutputs({&stub}, nFrames);

    RunAndEvaluateTest(functionName, baseline, N_CHANNELS, [&recorder]() {
      recorder.ConvertData<SampleT>();
    });
  }
}

void GOTestPerfSoundRecorderTask::TestPerfConvertData() {
  TestPerfConvertDataFormat<GOInt8>(
    "ConvertData8Bit", BASELINE_CONVERT_DATA_8BIT);
  TestPerfConvertDataFormat<GOInt16LE>(
    "ConvertData16Bit", BASELINE_CONVERT_DATA_16BIT);
  TestPerfConvertDataFormat<GOInt24LE>(
    "ConvertData24Bit", BASELINE_CONVERT_DATA_24BIT);
  TestPerfConvertDataFormat<float>(
    "ConvertDataFloat", BASELINE_CONVERT_DATA_FLOAT);
}

bool GOTestPerfSoundRecorderTask::setUp() {
  m_failedTests.clear();

  std::cout
    << "\n========== Performance Tests for GOSoundRecorderTask ==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else

  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  return true;
}

void GOTestPerfSoundRecorderTask::run() {
  GO_RUN_TEST(TestPerfConvertData())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}

bool GOTestPerfSoundRecorderTask::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}
