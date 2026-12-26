/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestSoundAmpModulation.h"

#include <cstdint>
#include <cstring>
#include <vector>

#include "sound/buffer/GOSoundBufferPlanarMutable.h"
#include "sound/dsp-kernels/GOSoundAmpModulation.h"

#include "GOTestScope.h"

const std::string GOTestSoundAmpModulation::TEST_NAME
  = "GOTestSoundAmpModulation";

static constexpr unsigned UNIT = GOSoundAmpModulation::UNIT_AMP;

static bool is_bit_equal(
  const std::vector<float> &a, const std::vector<float> &b) {
  return a.size() == b.size()
    && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

/** @return a signal of nItems distinct values, negative ones too */
static std::vector<float> make_signal(unsigned nItems) {
  std::vector<float> signal(nItems);
  float value = -1.0f;

  for (float &item : signal) {
    item = value;
    value += 0.31f;
  }
  return signal;
}

/**
 * @return data multiplied by the gains in the units of UNIT_AMP, every channel
 *   by the same ones
 */
static std::vector<float> multiply_by_gains(
  const std::vector<float> &data,
  unsigned nChannels,
  const std::vector<uint16_t> &gains) {
  std::vector<float> result = data;
  float *pItem = result.data();

  for (unsigned nChannelsLeft = nChannels; nChannelsLeft > 0; --nChannelsLeft)
    for (uint16_t gain : gains)
      *pItem++ *= (float)gain / GOSoundAmpModulation::UNIT_AMP_F;
  return result;
}

void GOTestSoundAmpModulation::TestUnitGain() {
  GOAssert((UNIT & (UNIT - 1)) == 0, "UNIT_AMP must be a power of two");
  for (unsigned nChannels = 1; nChannels <= 3; ++nChannels) {
    const unsigned nFrames = 9;
    std::vector<float> data = make_signal(nChannels * nFrames);
    const std::vector<float> original = data;
    const std::vector<uint16_t> gains(nFrames, UNIT);
    GOSoundBufferPlanarMutable buffer(data.data(), nChannels, nFrames);

    GOSoundAmpModulation::applyGains(gains.data(), buffer);
    GOAssert(
      is_bit_equal(data, original),
      "the gain UNIT_AMP must keep the signal, channels "
        + std::to_string(nChannels));
  }
}

void GOTestSoundAmpModulation::TestApplyGains() {
  {
    // Exact values: the gains are 1/4, 1/2, 1 and 2 of the unit
    std::vector<float> data(4, 8.0f);
    const std::vector<uint16_t> gains = {UNIT / 4, UNIT / 2, UNIT, 2 * UNIT};
    GOSoundBufferPlanarMutable buffer(data.data(), 1, 4);

    GOSoundAmpModulation::applyGains(gains.data(), buffer);
    GOAssert(
      is_bit_equal(data, {2.0f, 4.0f, 8.0f, 16.0f}),
      "the gains must be applied as gain / UNIT_AMP");
  }

  // An odd frame count and many different gains
  const std::vector<uint16_t> gains = {0, 1, 100, 5000, UNIT, 30000, 65535};
  const unsigned nFrames = gains.size();

  for (unsigned nChannels = 1; nChannels <= 3; ++nChannels) {
    std::vector<float> data = make_signal(nChannels * nFrames);
    const std::vector<float> expected
      = multiply_by_gains(data, nChannels, gains);
    GOSoundBufferPlanarMutable buffer(data.data(), nChannels, nFrames);

    GOSoundAmpModulation::applyGains(gains.data(), buffer);
    GOAssert(
      is_bit_equal(data, expected),
      "every channel must get the same gains, channels "
        + std::to_string(nChannels));
  }
}

void GOTestSoundAmpModulation::TestExtremeGains() {
  const unsigned nChannels = 2;
  const unsigned nFrames = 3;
  std::vector<float> data(nChannels * nFrames, -1.5f);

  // The gain 0, the largest gain and the unit
  const std::vector<uint16_t> gains = {0, UINT16_MAX, UNIT};
  GOSoundBufferPlanarMutable buffer(data.data(), nChannels, nFrames);

  GOSoundAmpModulation::applyGains(gains.data(), buffer);
  /* The gain 0 gives -0.0, which is silence; UINT16_MAX / UNIT_AMP is just
   * under 4.0 (3.99993896484375), the product is exact in a float */
  GOAssert(
    is_bit_equal(
      data,
      {-0.0f, -5.999908447265625f, -1.5f, -0.0f, -5.999908447265625f, -1.5f}),
    "the extreme gains must be applied to every channel");
}

void GOTestSoundAmpModulation::run() {
  GO_RUN_TEST(TestUnitGain())
  GO_RUN_TEST(TestApplyGains())
  GO_RUN_TEST(TestExtremeGains())
}
