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
static constexpr unsigned BANDLIMITED_INCREMENT = FRACTION_INCREMENT * 5 / 4;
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
// to two significant figures (buffers-refactoring.md, section 6.0).
// The compressed 16-bit rows were recalibrated on 2026-12-19 from eight
// Release and seven Debug clean local runs after fixing the fixture so that it
// actually compresses. Fragile rows (margin < 1.10 in the matrix or final CI)
// were
// recalibrated from the worst observation across the x86 park (osamarin3,
// organ, oleg-note3-wifi), verification and post-reduction CI runs; CI run
// 49886164018 predates the reduced measurement window and is excluded.
// Format: {buffer_size, min_MItems_per_second}.
static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_MONO16[] = {
#ifdef NDEBUG
  {32, 1600},   // 1600 MItems/s (lowered: min observed 1805.9, -10%)
  {128, 2900},  // 2900 MItems/s (lowered: min observed 3316.0, -10%)
  {512, 3100},  // 3100 MItems/s (lowered: min observed 3523.1, -10%)
  {2048, 3000}, // 3000 MItems/s (lowered: min observed 3435.2, -10%)
#else

  {32, 390},   // 390 MItems/s (debug, lowered: min observed 438.1, -10%)
  {128, 470},  // 470 MItems/s (debug, lowered: min observed 527.3, -10%)
  {512, 470},  // 470 MItems/s (debug, lowered: min observed 524.2, -10%)
  {2048, 470}, // 470 MItems/s (debug, lowered: min observed 532.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_MONO24[] = {
#ifdef NDEBUG
  {32, 1700},   // 1700 MItems/s (lowered: min observed 1901.1, -10%)
  {128, 2100},  // 2100 MItems/s (lowered: min observed 2359.5, -10%)
  {512, 2200},  // 2200 MItems/s (lowered: min observed 2542.5, -10%)
  {2048, 2300}, // 2300 MItems/s (lowered: min observed 2584.9, -10%)
#else

  {32, 460},   // 460 MItems/s (debug, lowered: min observed 516.1, -10%)
  {128, 510},  // 510 MItems/s (debug, lowered: min observed 573.5, -10%)
  {512, 520},  // 520 MItems/s (debug, lowered: min observed 586.2, -10%)
  {2048, 520}, // 520 MItems/s (debug, lowered: min observed 580.9, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_STEREO16[] = {
#ifdef NDEBUG
  {32, 2100},   // 2100 MItems/s (lowered: min observed 2416.1, -10%)
  {128, 3100},  // 3100 MItems/s (lowered: min observed 3508.5, -10%)
  {512, 3600},  // 3600 MItems/s (lowered: min observed 4016.1, -10%)
  {2048, 3500}, // 3500 MItems/s (lowered: min observed 3943.3, -10%)
#else

  {32, 450},   // 450 MItems/s (debug, lowered: min observed 505.7, -10%)
  {128, 500},  // 500 MItems/s (debug, lowered: min observed 556.6, -10%)
  {512, 510},  // 510 MItems/s (debug, lowered: min observed 568.6, -10%)
  {2048, 520}, // 520 MItems/s (debug, lowered: min observed 581.7, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_RAW_STEREO24[] = {
#ifdef NDEBUG
  {32, 1100},   // 1100 MItems/s (lowered: min observed 1277.3, -10%)
  {128, 1200},  // 1200 MItems/s (lowered: min observed 1440.9, -10%)
  {512, 1300},  // 1300 MItems/s (lowered: min observed 1499.7, -10%)
  {2048, 1200}, // 1200 MItems/s (lowered: min observed 1427.5, -10%)
#else

  {32, 420},   // 420 MItems/s (debug, lowered: min observed 473.9, -10%)
  {128, 470},  // 470 MItems/s (debug, lowered: min observed 528.3, -10%)
  {512, 480},  // 480 MItems/s (debug, lowered: min observed 543.4, -10%)
  {2048, 490}, // 490 MItems/s (debug, lowered: min observed 549.0, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_MONO16[] = {
#ifdef NDEBUG
  {32, 510},   // 510 MItems/s (lowered: min observed 577.2, -10%)
  {128, 600},  // 600 MItems/s (lowered: min observed 669.0, -10%)
  {512, 620},  // 620 MItems/s (lowered: min observed 689.2, -10%)
  {2048, 610}, // 610 MItems/s (lowered: min observed 683.6, -10%)
#else

  {32, 150},   // 150 MItems/s (debug, lowered: min observed 172.6, -10%)
  {128, 160},  // 160 MItems/s (debug, lowered: min observed 185.6, -10%)
  {512, 170},  // 170 MItems/s (debug, lowered: min observed 197.8, -10%)
  {2048, 140}, // 140 MItems/s (debug, lowered: min observed 162.0, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_MONO24[] = {
#ifdef NDEBUG
  {32, 420},   // 420 MItems/s (lowered: min observed 468.1, -10%)
  {128, 470},  // 470 MItems/s (lowered: min observed 527.2, -10%)
  {512, 390},  // 390 MItems/s (lowered: min observed 433.5, -10%)
  {2048, 330}, // 330 MItems/s (lowered: min observed 368.8, -10%)
#else

  {32, 180},   // 180 MItems/s (debug, lowered: min observed 202.9, -10%)
  {128, 130},  // 130 MItems/s (debug, lowered: min observed 149.5, -10%)
  {512, 180},  // 180 MItems/s (debug, lowered: min observed 202.8, -10%)
  {2048, 180}, // 180 MItems/s (debug, lowered: min observed 201.5, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_STEREO16[] = {
#ifdef NDEBUG
  {32, 360},   // 360 MItems/s (lowered: min observed 409.0, -10%)
  {128, 370},  // 370 MItems/s (lowered: min observed 413.4, -10%)
  {512, 410},  // 410 MItems/s (lowered: min observed 455.8, -10%)
  {2048, 410}, // 410 MItems/s (lowered: min observed 456.4, -10%)
#else

  {32, 120},   // 120 MItems/s (debug, lowered: min observed 142.9, -10%)
  {128, 130},  // 130 MItems/s (debug, lowered: min observed 154.4, -10%)
  {512, 130},  // 130 MItems/s (debug, lowered: min observed 147.4, -10%)
  {2048, 130}, // 130 MItems/s (debug, lowered: min observed 154.9, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_LINEAR_COMPRESSED_STEREO24[] = {
#ifdef NDEBUG
  {32, 270},   // 270 MItems/s (lowered: min observed 300.2, -10%)
  {128, 320},  // 320 MItems/s (lowered: min observed 359.8, -10%)
  {512, 350},  // 350 MItems/s (lowered: min observed 394.4, -10%)
  {2048, 320}, // 320 MItems/s (lowered: min observed 366.4, -10%)
#else

  {32, 96},    // 96 MItems/s (debug, lowered: min observed 107.2, -10%)
  {128, 120},  // 120 MItems/s (debug, lowered: min observed 138.9, -10%)
  {512, 120},  // 120 MItems/s (debug, lowered: min observed 139.5, -10%)
  {2048, 120}, // 120 MItems/s (debug, lowered: min observed 142.9, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_MONO16[] = {
#ifdef NDEBUG
  {32, 2400},   // 2400 MItems/s (lowered: min observed 2691.6, -10%)
  {128, 3000},  // 3000 MItems/s (lowered: min observed 3435.9, -10%)
  {512, 3200},  // 3200 MItems/s (lowered: min observed 3624.2, -10%)
  {2048, 3200}, // 3200 MItems/s (lowered: min observed 3581.9, -10%)
#else

  {32, 330},   // 330 MItems/s (debug, lowered: min observed 367.3, -10%)
  {128, 390},  // 390 MItems/s (debug, lowered: min observed 440.3, -10%)
  {512, 400},  // 400 MItems/s (debug, lowered: min observed 451.5, -10%)
  {2048, 370}, // 370 MItems/s (debug, lowered: min observed 417.9, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_MONO24[] = {
#ifdef NDEBUG
  {32, 1300},   // 1300 MItems/s (lowered: min observed 1536.3, -10%)
  {128, 2200},  // 2200 MItems/s (lowered: min observed 2529.9, -10%)
  {512, 2300},  // 2300 MItems/s (lowered: min observed 2561.2, -10%)
  {2048, 2300}, // 2300 MItems/s (lowered: min observed 2639.6, -10%)
#else

  {32, 330},   // 330 MItems/s (debug, lowered: min observed 367.5, -10%)
  {128, 360},  // 360 MItems/s (debug, lowered: min observed 400.2, -10%)
  {512, 370},  // 370 MItems/s (debug, lowered: min observed 420.8, -10%)
  {2048, 390}, // 390 MItems/s (debug, lowered: min observed 437.1, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_STEREO16[] = {
#ifdef NDEBUG
  {32, 2200},   // 2200 MItems/s (lowered: min observed 2508.9, -10%)
  {128, 3100},  // 3100 MItems/s (lowered: min observed 3528.5, -10%)
  {512, 3500},  // 3500 MItems/s (lowered: min observed 3986.4, -10%)
  {2048, 3700}, // 3700 MItems/s (lowered: min observed 4191.7, -10%)
#else

  {32, 230},   // 230 MItems/s (debug, lowered: min observed 264.7, -10%)
  {128, 250},  // 250 MItems/s (debug, lowered: min observed 281.9, -10%)
  {512, 250},  // 250 MItems/s (debug, lowered: min observed 286.2, -10%)
  {2048, 250}, // 250 MItems/s (debug, lowered: min observed 285.9, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_RAW_STEREO24[] = {
#ifdef NDEBUG
  {32, 1100},   // 1100 MItems/s (lowered: min observed 1264.0, -10%)
  {128, 1300},  // 1300 MItems/s (lowered: min observed 1450.3, -10%)
  {512, 1300},  // 1300 MItems/s (lowered: min observed 1498.6, -10%)
  {2048, 1200}, // 1200 MItems/s (lowered: min observed 1427.8, -10%)
#else

  {32, 210},   // 210 MItems/s (debug, lowered: min observed 242.6, -10%)
  {128, 240},  // 240 MItems/s (debug, lowered: min observed 266.9, -10%)
  {512, 230},  // 230 MItems/s (debug, lowered: min observed 266.3, -10%)
  {2048, 230}, // 230 MItems/s (debug, lowered: min observed 264.6, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_MONO16[] = {
#ifdef NDEBUG
  {32, 350},   // 350 MItems/s (lowered: min observed 399.1, -10%)
  {128, 390},  // 390 MItems/s (lowered: min observed 436.7, -10%)
  {512, 350},  // 350 MItems/s (lowered: min observed 395.2, -10%)
  {2048, 400}, // 400 MItems/s (lowered: min observed 452.5, -10%)
#else

  {32, 120},   // 120 MItems/s (debug, lowered: min observed 142.5, -10%)
  {128, 140},  // 140 MItems/s (debug, lowered: min observed 159.7, -10%)
  {512, 140},  // 140 MItems/s (debug, lowered: min observed 161.4, -10%)
  {2048, 130}, // 130 MItems/s (debug, lowered: min observed 155.2, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_MONO24[] = {
#ifdef NDEBUG
  {32, 350},   // 350 MItems/s (lowered: min observed 391.1, -10%)
  {128, 360},  // 360 MItems/s (lowered: min observed 408.8, -10%)
  {512, 380},  // 380 MItems/s (lowered: min observed 429.8, -10%)
  {2048, 400}, // 400 MItems/s (lowered: min observed 448.2, -10%)
#else

  {32, 130},   // 130 MItems/s (debug, lowered: min observed 145.3, -10%)
  {128, 130},  // 130 MItems/s (debug, lowered: min observed 150.4, -10%)
  {512, 130},  // 130 MItems/s (debug, lowered: min observed 149.2, -10%)
  {2048, 130}, // 130 MItems/s (debug, lowered: min observed 154.7, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_STEREO16[]
  = {
#ifdef NDEBUG
    {32, 260},   // 260 MItems/s (lowered: min observed 298.8, -10%)
    {128, 280},  // 280 MItems/s (lowered: min observed 321.6, -10%)
    {512, 240},  // 240 MItems/s (lowered: min observed 268.0, -10%)
    {2048, 290}, // 290 MItems/s (lowered: min observed 328.1, -10%)
#else

    {32, 95},   // 95 MItems/s (debug, lowered: min observed 106.0, -10%)
    {128, 91},  // 91 MItems/s (debug, lowered: min observed 101.5, -10%)
    {512, 96},  // 96 MItems/s (debug, lowered: min observed 107.6, -10%)
    {2048, 97}, // 97 MItems/s (debug, lowered: min observed 107.9, -10%)
#endif
};

static constexpr Baseline BASELINE_READ_BLOCK_POLYPHASE_COMPRESSED_STEREO24[]
  = {
#ifdef NDEBUG
    {32, 210},   // 210 MItems/s (lowered: min observed 243.2, -10%)
    {128, 230},  // 230 MItems/s (lowered: min observed 262.0, -10%)
    {512, 220},  // 220 MItems/s (lowered: min observed 248.6, -10%)
    {2048, 220}, // 220 MItems/s (lowered: min observed 253.4, -10%)
#else

    {32, 84},   // 84 MItems/s (debug, lowered: min observed 94.4, -10%)
    {128, 81},  // 81 MItems/s (debug, lowered: min observed 90.2, -10%)
    {512, 86},  // 86 MItems/s (debug, lowered: min observed 96.5, -10%)
    {2048, 86}, // 86 MItems/s (debug, lowered: min observed 96.6, -10%)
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
    {32, 90},   // 90 MItems/s (lowered: min observed 101.0, -10%)
    {128, 90},  // 90 MItems/s (lowered: min observed 100.5, -10%)
    {512, 93},  // 93 MItems/s (lowered: min observed 103.5, -10%)
    {2048, 92}, // 92 MItems/s (lowered: min observed 103.3, -10%)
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
    {32, 52},   // 52 MItems/s (lowered: min observed 58.8, -10%)
    {128, 44},  // 44 MItems/s (lowered: min observed 49.3, -10%)
    {512, 52},  // 52 MItems/s (lowered: min observed 58.1, -10%)
    {2048, 53}, // 53 MItems/s (lowered: min observed 59.7, -10%)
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
    const unsigned nIncrement = readCase.interpolationType
        == GOSoundResample::GO_BANDLIMITED_INTERPOLATION
      ? BANDLIMITED_INCREMENT
      : FRACTION_INCREMENT;

    stream.InitStream(&resample, pSection.get(), readCase.interpolationType);

    for (unsigned baselineI = 0; baselineI < N_BUFFER_SIZES; baselineI++) {
      const GOTestPerfSoundBufferBaseline &baseline
        = readCase.pBaselines[baselineI];
      const unsigned nFrames = getOpaqueSize(baseline.m_BufferSize);

      GO_DECLARE_LOCAL_SOUND_BUFFER(
        buffer, N_OUT_CHANNELS, baseline.m_BufferSize)
      GOSoundBufferMutable view(buffer.GetData(), N_OUT_CHANNELS, nFrames);

      RunAndEvaluateTest(
        readCase.pName,
        baseline,
        N_OUT_CHANNELS,
        [&stream, nIncrement, &view]() { stream.ReadBlock(nIncrement, view); });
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
