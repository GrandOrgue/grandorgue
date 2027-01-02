/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPerfSoundStream.h"

#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

#include "sound/buffer/GOSoundBufferMutable.h"
#include "sound/dsp-kernels/GOSoundResample.h"
#include "sound/playing/GOSoundAudioSection.h"
#include "sound/playing/GOSoundStream.h"

#include "GOInt.h"
#include "GOMemoryPool.h"
#include "GOWave.h"
#include "GOWaveLoop.h"

#include "GOTestScope.h"

const std::string GOTestPerfSoundStream::TEST_NAME = "GOTestPerfSoundStream";

static constexpr unsigned TEST_SAMPLE_RATE = 96000;
static constexpr unsigned N_SECTION_FRAMES = 10007;
static constexpr unsigned N_OUT_CHANNELS = 2;
static constexpr unsigned FRACTION_INCREMENT
  = GOSoundResample::rateToFractionIncrement(1.0f);

// Not the unity rate: at unity rate with a zero fraction the resampler copies
// the centre point of each window instead of interpolating.
static constexpr unsigned RESAMPLING_INCREMENT = FRACTION_INCREMENT * 5 / 4;

static constexpr unsigned N_BUFFER_SIZES = 4;

// A 16-bit compressed section uses writeCompressed8(), whose one-byte code
// range is [-64, 63] for the prediction residual. The sawtooth slope gives a
// steady residual of half the slope: 50 for a compressed 16-bit section
// (slope 100), so it actually compresses instead of hitting the raw-size
// early abort. Raw sections keep slope 300 (residual 150).
static constexpr int RAW_16_SCALE = 300;
static constexpr int COMPRESSED_16_SCALE = 100;
static constexpr int SCALE_24 = 30000;

namespace {

using Baseline = GOTestPerfSoundBufferBaseline;

/** One ReadBlock test variant: source section parameters and its baseline. */
struct ReadBlockCase {
  const char *pName;
  GOSoundResample::InterpolationType interpolationType;
  unsigned nChannels;
  GOWave::SAMPLE_FORMAT format;
  bool isCompressed;
  const GOTestPerfSoundBufferBaseline *pBaselines;
};

} // namespace

// Baselines were measured on 2026-12-17..19 per case with this suite's 0.1 s
// measurement window, in six consecutive runs on local (Intel i7-8700K),
// verification runs (including full mixed Release runs), and GitHub Actions
// CI runs (49996288810, 50031963065, 50035556167, 50040220397, 50237825379,
// 50241265986, 50253651092, 50297175084, 50312636143, 50460633341,
// 50483971691), for Release and Debug separately. Each baseline is 90%
// (-10% margin) of the worst valid observation in its series, rounded down
// to two significant figures.
// The compressed 16-bit rows were recalibrated on 2026-12-19 from eight
// Release and seven Debug clean local runs after fixing the fixture so that it
// actually compresses. Fragile rows (margin < 1.10 in the matrix or final CI)
// were
// recalibrated from the worst observation across the x86 park (osamarin3,
// organ, oleg-note3-wifi), verification and post-reduction CI runs; CI run
// 49886164018 predates the reduced measurement window and is excluded.
// The Linear and Polyphase rows were recalibrated on 2026-12-30, when the
// suite stopped reading them at unity rate, from six consecutive runs on local
// per build mode and from verification runs, including full mixed runs.
// Rows without a 10% margin on the CI runners were lowered from CI runs
// 52793088108 and 52809682850 (AMD EPYC 7763).
// Format: {buffer_size, min_MItems_per_second}.
static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_MONO16[] = {
#ifdef NDEBUG
  {32, 1000},   // 1000 MItems/s (lowered: min observed 1137.6, -10%)
  {128, 1200},  // 1200 MItems/s (lowered: min observed 1391.4, -10%)
  {512, 1200},  // 1200 MItems/s (lowered: min observed 1394.1, -10%)
  {2048, 1200}, // 1200 MItems/s (lowered: min observed 1425.1, -10%)
#else

  {32, 330},   // 330 MItems/s (debug, lowered: min observed 374.8, -10%)
  {128, 320},  // 320 MItems/s (debug, lowered: min observed 358.0, -10%)
  {512, 350},  // 350 MItems/s (debug, lowered: min observed 391.7, -10%)
  {2048, 420}, // 420 MItems/s (debug, lowered: min observed 470.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_MONO24[] = {
#ifdef NDEBUG
  {32, 790},    // 790 MItems/s (lowered: min observed 888.6, -10%)
  {128, 940},   // 940 MItems/s (lowered: min observed 1053.9, -10%)
  {512, 950},   // 950 MItems/s (lowered: min observed 1065.8, -10%)
  {2048, 1000}, // 1000 MItems/s (lowered: min observed 1134.8, -10%)
#else

  {32, 340},   // 340 MItems/s (debug, lowered: min observed 379.7, -10%)
  {128, 280},  // 280 MItems/s (debug, lowered: min observed 312.9, -10%)
  {512, 340},  // 340 MItems/s (debug, lowered: min observed 383.7, -10%)
  {2048, 360}, // 360 MItems/s (debug, lowered: min observed 406.7, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_STEREO16[] = {
#ifdef NDEBUG
  {32, 730},   // 730 MItems/s (lowered: min observed 821.8, -10%)
  {128, 790},  // 790 MItems/s (lowered: min observed 888.8, -10%)
  {512, 810},  // 810 MItems/s (lowered: min observed 902.7, -10%)
  {2048, 810}, // 810 MItems/s (lowered: min observed 910.9, -10%)
#else

  {32, 200},   // 200 MItems/s (debug, lowered: min observed 226.3, -10%)
  {128, 230},  // 230 MItems/s (debug, lowered: min observed 259.8, -10%)
  {512, 230},  // 230 MItems/s (debug, lowered: min observed 264.4, -10%)
  {2048, 260}, // 260 MItems/s (debug, lowered: min observed 295.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_STEREO24[] = {
#ifdef NDEBUG
  {32, 520},   // 520 MItems/s (lowered: min observed 583.5, -10%)
  {128, 600},  // 600 MItems/s (lowered: min observed 675.3, -10%)
  {512, 620},  // 620 MItems/s (lowered: min observed 698.4, -10%)
  {2048, 620}, // 620 MItems/s (lowered: min observed 697.4, -10%)
#else

  {32, 200},   // 200 MItems/s (debug, lowered: min observed 227.4, -10%)
  {128, 230},  // 230 MItems/s (debug, lowered: min observed 263.0, -10%)
  {512, 190},  // 190 MItems/s (debug, lowered: min observed 217.0, -10%)
  {2048, 240}, // 240 MItems/s (debug, lowered: min observed 268.2, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_MONO16[] = {
#ifdef NDEBUG
  {32, 380},   // 380 MItems/s (lowered: min observed 428.5, -10%)
  {128, 420},  // 420 MItems/s (lowered: min observed 477.2, -10%)
  {512, 440},  // 440 MItems/s (lowered: min observed 489.8, -10%)
  {2048, 440}, // 440 MItems/s (lowered: min observed 494.2, -10%)
#else

  {32, 120},   // 120 MItems/s (debug, lowered: min observed 136.5, -10%)
  {128, 120},  // 120 MItems/s (debug, lowered: min observed 134.5, -10%)
  {512, 110},  // 110 MItems/s (debug, lowered: min observed 123.5, -10%)
  {2048, 110}, // 110 MItems/s (debug, lowered: min observed 132.7, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_MONO24[] = {
#ifdef NDEBUG
  {32, 440},   // 440 MItems/s (lowered: min observed 496.0, -10%)
  {128, 490},  // 490 MItems/s (lowered: min observed 554.0, -10%)
  {512, 440},  // 440 MItems/s (lowered: min observed 499.3, -10%)
  {2048, 520}, // 520 MItems/s (lowered: min observed 580.7, -10%)
#else

  {32, 120},   // 120 MItems/s (debug, lowered: min observed 133.8, -10%)
  {128, 100},  // 100 MItems/s (debug, lowered: min observed 120.6, -10%)
  {512, 110},  // 110 MItems/s (debug, lowered: min observed 123.3, -10%)
  {2048, 120}, // 120 MItems/s (debug, lowered: min observed 137.0, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_STEREO16[] = {
#ifdef NDEBUG
  {32, 240},   // 240 MItems/s (lowered: min observed 277.0, -10%)
  {128, 270},  // 270 MItems/s (lowered: min observed 300.7, -10%)
  {512, 280},  // 280 MItems/s (lowered: min observed 319.0, -10%)
  {2048, 280}, // 280 MItems/s (lowered: min observed 313.7, -10%)
#else

  {32, 66},   // 66 MItems/s (debug, lowered: min observed 74.4, -10%)
  {128, 63},  // 63 MItems/s (debug, lowered: min observed 70.9, -10%)
  {512, 69},  // 69 MItems/s (debug, lowered: min observed 77.6, -10%)
  {2048, 70}, // 70 MItems/s (debug, lowered: min observed 78.3, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_STEREO24[] = {
#ifdef NDEBUG
  {32, 200},   // 200 MItems/s (lowered: min observed 232.2, -10%)
  {128, 220},  // 220 MItems/s (lowered: min observed 250.5, -10%)
  {512, 220},  // 220 MItems/s (lowered: min observed 252.2, -10%)
  {2048, 220}, // 220 MItems/s (lowered: min observed 253.4, -10%)
#else

  {32, 61},   // 61 MItems/s (debug, lowered: min observed 68.5, -10%)
  {128, 66},  // 66 MItems/s (debug, lowered: min observed 74.2, -10%)
  {512, 73},  // 73 MItems/s (debug, lowered: min observed 81.8, -10%)
  {2048, 75}, // 75 MItems/s (debug, lowered: min observed 83.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_MONO16[] = {
#ifdef NDEBUG
  {32, 950},    // 950 MItems/s (lowered: min observed 1056.2, -10%)
  {128, 1100},  // 1100 MItems/s (lowered: min observed 1254.9, -10%)
  {512, 1100},  // 1100 MItems/s (lowered: min observed 1268.4, -10%)
  {2048, 1100}, // 1100 MItems/s (lowered: min observed 1313.0, -10%)
#else

  {32, 120},   // 120 MItems/s (debug, lowered: min observed 137.6, -10%)
  {128, 120},  // 120 MItems/s (debug, lowered: min observed 141.8, -10%)
  {512, 120},  // 120 MItems/s (debug, lowered: min observed 141.2, -10%)
  {2048, 120}, // 120 MItems/s (debug, lowered: min observed 138.4, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_MONO24[] = {
#ifdef NDEBUG
  {32, 320},   // 320 MItems/s (lowered: min observed 365.9, -10%)
  {128, 340},  // 340 MItems/s (lowered: min observed 384.4, -10%)
  {512, 340},  // 340 MItems/s (lowered: min observed 386.0, -10%)
  {2048, 350}, // 350 MItems/s (lowered: min observed 393.8, -10%)
#else

  {32, 120},   // 120 MItems/s (debug, lowered: min observed 136.7, -10%)
  {128, 120},  // 120 MItems/s (debug, lowered: min observed 140.8, -10%)
  {512, 120},  // 120 MItems/s (debug, lowered: min observed 141.5, -10%)
  {2048, 120}, // 120 MItems/s (debug, lowered: min observed 141.8, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_STEREO16[] = {
#ifdef NDEBUG
  {32, 390},   // 390 MItems/s (lowered: min observed 438.2, -10%)
  {128, 400},  // 400 MItems/s (lowered: min observed 452.2, -10%)
  {512, 410},  // 410 MItems/s (lowered: min observed 457.6, -10%)
  {2048, 410}, // 410 MItems/s (lowered: min observed 460.5, -10%)
#else

  {32, 70},   // 70 MItems/s (debug, lowered: min observed 78.6, -10%)
  {128, 72},  // 72 MItems/s (debug, lowered: min observed 80.0, -10%)
  {512, 72},  // 72 MItems/s (debug, lowered: min observed 80.2, -10%)
  {2048, 72}, // 72 MItems/s (debug, lowered: min observed 80.2, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_STEREO24[] = {
#ifdef NDEBUG
  {32, 180},   // 180 MItems/s (lowered: min observed 201.3, -10%)
  {128, 180},  // 180 MItems/s (lowered: min observed 203.3, -10%)
  {512, 160},  // 160 MItems/s (lowered: min observed 184.4, -10%)
  {2048, 190}, // 190 MItems/s (lowered: min observed 216.4, -10%)
#else

  {32, 49},   // 49 MItems/s (debug, lowered: min observed 54.5, -10%)
  {128, 48},  // 48 MItems/s (debug, lowered: min observed 54.1, -10%)
  {512, 48},  // 48 MItems/s (debug, lowered: min observed 53.8, -10%)
  {2048, 49}, // 49 MItems/s (debug, lowered: min observed 54.5, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_MONO16[] = {
#ifdef NDEBUG
  {32, 100},   // 100 MItems/s (lowered: min observed 117.5, -10%)
  {128, 100},  // 100 MItems/s (lowered: min observed 118.6, -10%)
  {512, 100},  // 100 MItems/s (lowered: min observed 118.5, -10%)
  {2048, 100}, // 100 MItems/s (lowered: min observed 118.6, -10%)
#else

  {32, 79},   // 79 MItems/s (debug, lowered: min observed 88.0, -10%)
  {128, 83},  // 83 MItems/s (debug, lowered: min observed 93.1, -10%)
  {512, 93},  // 93 MItems/s (debug, lowered: min observed 103.9, -10%)
  {2048, 95}, // 95 MItems/s (debug, lowered: min observed 106.1, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_MONO24[] = {
#ifdef NDEBUG
  {32, 100},   // 100 MItems/s (lowered: min observed 117.2, -10%)
  {128, 100},  // 100 MItems/s (lowered: min observed 118.3, -10%)
  {512, 100},  // 100 MItems/s (lowered: min observed 118.5, -10%)
  {2048, 100}, // 100 MItems/s (lowered: min observed 118.5, -10%)
#else

  {32, 83},   // 83 MItems/s (debug, lowered: min observed 93.0, -10%)
  {128, 86},  // 86 MItems/s (debug, lowered: min observed 95.7, -10%)
  {512, 92},  // 92 MItems/s (debug, lowered: min observed 103.2, -10%)
  {2048, 94}, // 94 MItems/s (debug, lowered: min observed 104.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_STEREO16[]
  = {
#ifdef NDEBUG
    {32, 130},   // 130 MItems/s (lowered: min observed 144.9, -10%)
    {128, 130},  // 130 MItems/s (lowered: min observed 150.1, -10%)
    {512, 130},  // 130 MItems/s (lowered: min observed 146.5, -10%)
    {2048, 130}, // 130 MItems/s (lowered: min observed 148.3, -10%)
#else

    {32, 45},   // 45 MItems/s (debug, lowered: min observed 50.1, -10%)
    {128, 45},  // 45 MItems/s (debug, lowered: min observed 50.2, -10%)
    {512, 45},  // 45 MItems/s (debug, lowered: min observed 50.6, -10%)
    {2048, 45}, // 45 MItems/s (debug, lowered: min observed 50.7, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_STEREO24[]
  = {
#ifdef NDEBUG
    {32, 110},   // 110 MItems/s (lowered: min observed 124.8, -10%)
    {128, 130},  // 130 MItems/s (lowered: min observed 150.9, -10%)
    {512, 130},  // 130 MItems/s (lowered: min observed 146.2, -10%)
    {2048, 100}, // 100 MItems/s (lowered: min observed 121.4, -10%)
#else

    {32, 45},   // 45 MItems/s (debug, lowered: min observed 50.1, -10%)
    {128, 45},  // 45 MItems/s (debug, lowered: min observed 50.4, -10%)
    {512, 45},  // 45 MItems/s (debug, lowered: min observed 50.4, -10%)
    {2048, 45}, // 45 MItems/s (debug, lowered: min observed 50.4, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_RAW_MONO16[] = {
#ifdef NDEBUG
  {32, 110},   // 110 MItems/s (lowered: min observed 130.7, -10%)
  {128, 110},  // 110 MItems/s (lowered: min observed 132.6, -10%)
  {512, 110},  // 110 MItems/s (lowered: min observed 133.1, -10%)
  {2048, 110}, // 110 MItems/s (lowered: min observed 133.0, -10%)
#else

  {32, 7.3},   // 7.3 MItems/s (debug, lowered: min observed 8.2, -10%)
  {128, 7.3},  // 7.3 MItems/s (debug, lowered: min observed 8.2, -10%)
  {512, 7.2},  // 7.2 MItems/s (debug, lowered: min observed 8.1, -10%)
  {2048, 7.3}, // 7.3 MItems/s (debug, lowered: min observed 8.2, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_RAW_MONO24[] = {
#ifdef NDEBUG
  {32, 20},   // 20 MItems/s (lowered: min observed 22.9, -10%)
  {128, 19},  // 19 MItems/s (lowered: min observed 21.4, -10%)
  {512, 20},  // 20 MItems/s (lowered: min observed 22.8, -10%)
  {2048, 20}, // 20 MItems/s (lowered: min observed 22.9, -10%)
#else

  {32, 6.5},   // 6.5 MItems/s (debug, lowered: min observed 7.3, -10%)
  {128, 6.5},  // 6.5 MItems/s (debug, lowered: min observed 7.3, -10%)
  {512, 6.5},  // 6.5 MItems/s (debug, lowered: min observed 7.3, -10%)
  {2048, 6.5}, // 6.5 MItems/s (debug, lowered: min observed 7.3, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_RAW_STEREO16[] = {
#ifdef NDEBUG
  {32, 44},   // 44 MItems/s (lowered: min observed 49.3, -10%)
  {128, 44},  // 44 MItems/s (lowered: min observed 49.8, -10%)
  {512, 44},  // 44 MItems/s (lowered: min observed 49.6, -10%)
  {2048, 44}, // 44 MItems/s (lowered: min observed 49.8, -10%)
#else

  {32, 4.2},   // 4.2 MItems/s (debug, lowered: min observed 4.7, -10%)
  {128, 4.2},  // 4.2 MItems/s (debug, lowered: min observed 4.7, -10%)
  {512, 4.2},  // 4.2 MItems/s (debug, lowered: min observed 4.7, -10%)
  {2048, 4.2}, // 4.2 MItems/s (debug, lowered: min observed 4.7, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_RAW_STEREO24[] = {
#ifdef NDEBUG
  {32, 13},   // 13 MItems/s (lowered: min observed 15.5, -10%)
  {128, 14},  // 14 MItems/s (lowered: min observed 16.2, -10%)
  {512, 13},  // 13 MItems/s (lowered: min observed 15.5, -10%)
  {2048, 12}, // 12 MItems/s (lowered: min observed 14.2, -10%)
#else

  {32, 3.6},   // 3.6 MItems/s (debug, lowered: min observed 4.1, -10%)
  {128, 3.6},  // 3.6 MItems/s (debug, lowered: min observed 4.1, -10%)
  {512, 3.6},  // 3.6 MItems/s (debug, lowered: min observed 4.1, -10%)
  {2048, 3.6}, // 3.6 MItems/s (debug, lowered: min observed 4.1, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_MONO16[]
  = {
#ifdef NDEBUG
    {32, 80},   // 80 MItems/s (lowered: min observed 89.6, -10%)
    {128, 81},  // 81 MItems/s (lowered: min observed 90.5, -10%)
    {512, 81},  // 81 MItems/s (lowered: min observed 90.0, -10%)
    {2048, 81}, // 81 MItems/s (lowered: min observed 90.5, -10%)
#else

    {32, 6.6},   // 6.6 MItems/s (debug, lowered: min observed 7.4, -10%)
    {128, 6.7},  // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
    {512, 6.7},  // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
    {2048, 6.7}, // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_MONO24[]
  = {
#ifdef NDEBUG
    {32, 76},   // 76 MItems/s (lowered: min observed 85.5, -10%)
    {128, 77},  // 77 MItems/s (lowered: min observed 86.4, -10%)
    {512, 77},  // 77 MItems/s (lowered: min observed 86.5, -10%)
    {2048, 78}, // 78 MItems/s (lowered: min observed 86.7, -10%)
#else

    {32, 6.7},   // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
    {128, 6.7},  // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
    {512, 6.7},  // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
    {2048, 6.7}, // 6.7 MItems/s (debug, lowered: min observed 7.5, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_STEREO16[]
  = {
#ifdef NDEBUG
    {32, 39},   // 39 MItems/s (lowered: min observed 43.7, -10%)
    {128, 37},  // 37 MItems/s (lowered: min observed 42.1, -10%)
    {512, 39},  // 39 MItems/s (lowered: min observed 44.2, -10%)
    {2048, 39}, // 39 MItems/s (lowered: min observed 44.2, -10%)
#else

    {32, 4.1},   // 4.1 MItems/s (debug, lowered: min observed 4.6, -10%)
    {128, 4},    // 4 MItems/s (debug, lowered: min observed 4.5, -10%)
    {512, 4.1},  // 4.1 MItems/s (debug, lowered: min observed 4.6, -10%)
    {2048, 4.1}, // 4.1 MItems/s (debug, lowered: min observed 4.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_STEREO24[]
  = {
#ifdef NDEBUG
    {32, 37},   // 37 MItems/s (lowered: min observed 42.1, -10%)
    {128, 38},  // 38 MItems/s (lowered: min observed 42.5, -10%)
    {512, 38},  // 38 MItems/s (lowered: min observed 42.6, -10%)
    {2048, 38}, // 38 MItems/s (lowered: min observed 42.7, -10%)
#else

    {32, 4},    // 4 MItems/s (debug, lowered: min observed 4.5, -10%)
    {128, 4.1}, // 4.1 MItems/s (debug, lowered: min observed 4.6, -10%)
    {512, 4.1}, // 4.1 MItems/s (debug, lowered: min observed 4.6, -10%)
    {2048, 4},  // 4 MItems/s (debug, lowered: min observed 4.5, -10%)
#endif
};

static constexpr ReadBlockCase READ_BLOCK_CASES[] = {
  {"ReadBlockLinearRawMono16",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDSHORT_16,
   false,
   BASELINE_READ_BLOCK_LINEAR_RAW_MONO16},
  {"ReadBlockLinearRawMono24",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDINT24_24,
   false,
   BASELINE_READ_BLOCK_LINEAR_RAW_MONO24},
  {"ReadBlockLinearRawStereo16",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDSHORT_16,
   false,
   BASELINE_READ_BLOCK_LINEAR_RAW_STEREO16},
  {"ReadBlockLinearRawStereo24",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDINT24_24,
   false,
   BASELINE_READ_BLOCK_LINEAR_RAW_STEREO24},
  {"ReadBlockLinearCompressedMono16",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDSHORT_16,
   true,
   BASELINE_READ_BLOCK_LINEAR_COMPRESSED_MONO16},
  {"ReadBlockLinearCompressedMono24",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDINT24_24,
   true,
   BASELINE_READ_BLOCK_LINEAR_COMPRESSED_MONO24},
  {"ReadBlockLinearCompressedStereo16",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDSHORT_16,
   true,
   BASELINE_READ_BLOCK_LINEAR_COMPRESSED_STEREO16},
  {"ReadBlockLinearCompressedStereo24",
   GOSoundResample::GO_LINEAR_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDINT24_24,
   true,
   BASELINE_READ_BLOCK_LINEAR_COMPRESSED_STEREO24},
  {"ReadBlockPolyphaseRawMono16",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDSHORT_16,
   false,
   BASELINE_READ_BLOCK_POLYPHASE_RAW_MONO16},
  {"ReadBlockPolyphaseRawMono24",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDINT24_24,
   false,
   BASELINE_READ_BLOCK_POLYPHASE_RAW_MONO24},
  {"ReadBlockPolyphaseRawStereo16",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDSHORT_16,
   false,
   BASELINE_READ_BLOCK_POLYPHASE_RAW_STEREO16},
  {"ReadBlockPolyphaseRawStereo24",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDINT24_24,
   false,
   BASELINE_READ_BLOCK_POLYPHASE_RAW_STEREO24},
  {"ReadBlockPolyphaseCompressedMono16",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDSHORT_16,
   true,
   BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_MONO16},
  {"ReadBlockPolyphaseCompressedMono24",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDINT24_24,
   true,
   BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_MONO24},
  {"ReadBlockPolyphaseCompressedStereo16",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDSHORT_16,
   true,
   BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_STEREO16},
  {"ReadBlockPolyphaseCompressedStereo24",
   GOSoundResample::GO_POLYPHASE_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDINT24_24,
   true,
   BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_STEREO24},
  {"ReadBlockBandlimitedRawMono16",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDSHORT_16,
   false,
   BASELINE_READ_BLOCK_BANDLIMITED_RAW_MONO16},
  {"ReadBlockBandlimitedRawMono24",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDINT24_24,
   false,
   BASELINE_READ_BLOCK_BANDLIMITED_RAW_MONO24},
  {"ReadBlockBandlimitedRawStereo16",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDSHORT_16,
   false,
   BASELINE_READ_BLOCK_BANDLIMITED_RAW_STEREO16},
  {"ReadBlockBandlimitedRawStereo24",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDINT24_24,
   false,
   BASELINE_READ_BLOCK_BANDLIMITED_RAW_STEREO24},
  {"ReadBlockBandlimitedCompressedMono16",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDSHORT_16,
   true,
   BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_MONO16},
  {"ReadBlockBandlimitedCompressedMono24",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   1,
   GOWave::SF_SIGNEDINT24_24,
   true,
   BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_MONO24},
  {"ReadBlockBandlimitedCompressedStereo16",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDSHORT_16,
   true,
   BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_STEREO16},
  {"ReadBlockBandlimitedCompressedStereo24",
   GOSoundResample::GO_BANDLIMITED_INTERPOLATION,
   2,
   GOWave::SF_SIGNEDINT24_24,
   true,
   BASELINE_READ_BLOCK_BANDLIMITED_COMPRESSED_STEREO24}};

template <typename SampleT>
static std::unique_ptr<GOSoundAudioSection> create_section(
  GOMemoryPool &pool, const ReadBlockCase &readCase, int scale) {
  std::vector<SampleT> pcm(readCase.nChannels * N_SECTION_FRAMES);
  const GOWaveLoop loop = {0, N_SECTION_FRAMES - 1};
  const std::vector<GOWaveLoop> loops{loop};
  auto pSection = std::make_unique<GOSoundAudioSection>(pool);

  for (unsigned nItems = pcm.size(), itemI = 0; itemI < nItems; itemI++)
    pcm[itemI] = static_cast<SampleT>(
      (int(itemI % 100) * scale - 50 * scale) / int(readCase.nChannels));

  pSection->Setup(
    nullptr,
    nullptr,
    pcm.data(),
    readCase.format,
    readCase.nChannels,
    TEST_SAMPLE_RATE,
    N_SECTION_FRAMES,
    &loops,
    BOOL3_DEFAULT,
    readCase.isCompressed,
    0,
    0);
  return pSection;
}

void GOTestPerfSoundStream::TestPerfReadBlock() {
  std::cout << "\nPerformance test: GOSoundStream::ReadBlock\n";

  for (const ReadBlockCase &readCase : READ_BLOCK_CASES) {
    GOMemoryPool pool;
    const bool is16Bit = readCase.format == GOWave::SF_SIGNEDSHORT_16;
    const int scale = is16Bit
      ? (readCase.isCompressed ? COMPRESSED_16_SCALE : RAW_16_SCALE)
      : SCALE_24;
    const auto pSection = is16Bit
      ? create_section<int16_t>(pool, readCase, scale)
      : create_section<GOInt24>(pool, readCase, scale);

    GOAssert(
      pSection->IsCompressed() == readCase.isCompressed,
      "the section compression state must match the requested case");
    GOSoundResample resample;
    GOSoundStream stream;
    stream.InitStream(&resample, pSection.get(), readCase.interpolationType);

    for (unsigned baselineI = 0; baselineI < N_BUFFER_SIZES; baselineI++) {
      const GOTestPerfSoundBufferBaseline &baseline
        = readCase.pBaselines[baselineI];
      const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);

      GO_DECLARE_LOCAL_SOUND_BUFFER(
        buffer, N_OUT_CHANNELS, baseline.m_BufferSize)
      GOSoundBufferMutable view(buffer.GetData(), N_OUT_CHANNELS, nFrames);

      RunAndEvaluateTest(
        readCase.pName, baseline, N_OUT_CHANNELS, [&stream, &view]() {
          stream.ReadBlock(RESAMPLING_INCREMENT, view);
        });
    }
  }
}

bool GOTestPerfSoundStream::setUp() {
  m_failedTests.clear();

  std::cout << "\n========== Performance Tests for GOSoundStream ==========\n";
#ifdef NDEBUG
  std::cout << "Build mode: Release\n";
#else

  std::cout << "Build mode: Debug\n";
#endif
  std::cout << "Testing with " << GetNFrames() << " frames per measurement\n";
  return true;
}

void GOTestPerfSoundStream::run() {
  GO_RUN_TEST(TestPerfReadBlock())
  // It must stay here and not in tearDown(), because an exception thrown from
  // tearDown() is not counted as a test failure. Does nothing if no test was
  // run
  ReportFailedTests();
}

bool GOTestPerfSoundStream::tearDown() {
  std::cout << "\n========== Performance Tests Completed ==========\n";
  return true;
}
