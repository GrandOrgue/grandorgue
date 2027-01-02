/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSoundSineProviderTestImpl.h"

#include <cmath>
#include <numbers>

#include "sound/playing/GOSoundAudioSection.h"

#include "GOBuffer.h"
#include "GOMemoryPool.h"
#include "GOWave.h"
#include "GOWaveLoop.h"

static constexpr unsigned SAMPLE_RATE = 44100;
// 100 ms
static constexpr unsigned N_PERIOD_FRAMES = 4410;
// 10 ms
static constexpr unsigned N_RELEASE_FRAMES = 441;
static constexpr double FULL_SCALE = 0x7FF0;

GOSoundSineProviderTestImpl::GOSoundSineProviderTestImpl() { m_Gain = 1.0f; }

void GOSoundSineProviderTestImpl::Create(
  GOMemoryPool &pool, unsigned amplitudePercent) {
  ClearData();

  const double amplitude = FULL_SCALE * amplitudePercent / 100.0;
  const double radsPerFrame = 2.0 * std::numbers::pi / N_PERIOD_FRAMES;
  GOBuffer<int16_t> data(N_PERIOD_FRAMES + N_RELEASE_FRAMES);
  int16_t *pData = data.get();

  // The attack: one period, looped
  for (unsigned frameI = 0; frameI < N_PERIOD_FRAMES; ++frameI, ++pData)
    *pData = (int16_t)(amplitude * std::sin(radsPerFrame * frameI));

  // The release: the sine continues and fades out linearly
  for (unsigned frameI = 0; frameI < N_RELEASE_FRAMES; ++frameI, ++pData) {
    const double fade = 1.0 - (double)frameI / N_RELEASE_FRAMES;

    *pData = (int16_t)(amplitude * std::sin(radsPerFrame * frameI) * fade);
  }

  GOWaveLoop loop;

  loop.m_StartPosition = 0;
  loop.m_EndPosition = N_PERIOD_FRAMES - 1;

  std::vector<GOWaveLoop> loops{loop};
  AttackSelector attackInfo;

  attackInfo.m_WaveTremulantStateFor = BOOL3_DEFAULT;
  attackInfo.min_attack_velocity = 0;
  attackInfo.max_released_time = -1;
  m_AttackInfo.push_back(attackInfo);
  m_Attack.push_back(new GOSoundAudioSection(pool));
  m_Attack[0]->Setup(
    nullptr,
    nullptr,
    data.get(),
    GOWave::SF_SIGNEDSHORT_16,
    1,
    SAMPLE_RATE,
    loop.m_EndPosition,
    &loops,
    BOOL3_DEFAULT,
    false,
    0,
    0);

  ReleaseSelector releaseInfo;

  releaseInfo.m_WaveTremulantStateFor = BOOL3_DEFAULT;
  releaseInfo.max_playback_time = -1;
  m_ReleaseInfo.push_back(releaseInfo);
  m_Release.push_back(new GOSoundAudioSection(pool));
  m_Release[0]->Setup(
    nullptr,
    nullptr,
    data.get() + N_PERIOD_FRAMES,
    GOWave::SF_SIGNEDSHORT_16,
    1,
    SAMPLE_RATE,
    N_RELEASE_FRAMES,
    nullptr,
    BOOL3_DEFAULT,
    false,
    0,
    0);

  ComputeReleaseAlignmentInfo();
}
