/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOSoundStream.h"

#include <algorithm>
#include <type_traits>

#include <wx/log.h>

#include "sound/buffer/GOSoundBufferMutable.h"

#include "GOSoundAudioSection.h"

/* Block reading functions */

template <class SampleT, class ResItemT, uint8_t nChannels>
class GOSoundStream::StreamPtrWindow
  : public GOSoundResample::PtrFrameVector<SampleT, ResItemT, nChannels> {
public:
  inline StreamPtrWindow(GOSoundStream &stream)
    : GOSoundResample::PtrFrameVector<SampleT, ResItemT, nChannels>(
      (SampleT *)stream.ptr) {}
};

template <bool format16, uint8_t nChannels>
class GOSoundStream::StreamCacheWindow
  : public GOSoundResample::FloatingFrameVector<nChannels> {
private:
  GOSoundCompressionCache &r_cache;
  uint8_t m_ChannelN;
  enum { PREV, VALUE, ZERO } m_curr;

public:
  inline StreamCacheWindow(GOSoundStream &stream) : r_cache(stream.cache) {}

  inline void Seek(unsigned index, uint8_t channelN) {
    while (r_cache.m_position <= index + 1) {
      r_cache.DecompressionStep(nChannels, format16);
    }
    m_ChannelN = channelN;
    m_curr = PREV;
  }

  inline int NextItem() {
    int res;

    if (m_curr == PREV) {
      res = r_cache.m_prev[m_ChannelN];
      m_curr = VALUE;
    } else if (m_curr == VALUE) {
      res = r_cache.m_value[m_ChannelN];
      m_curr = ZERO;
    } else
      res = 0;
    return res;
  }

  inline void NormalizePosition(GOSoundResample::ResamplingPosition &) const {}
};

template <bool format16, unsigned windowLen, uint8_t nChannels>
class GOSoundStream::StreamCacheReadAheadWindow
  : public GOSoundResample::PtrFrameVector<int, int, nChannels> {
private:
  static constexpr unsigned WINDOW_SAMPLES = nChannels * windowLen;
  static constexpr unsigned BUFFER_SAMPLES = WINDOW_SAMPLES * 2;

  GOSoundCompressionCache &r_cache;
  int *p_begin;
  int *p_end;

public:
  static constexpr bool IS_16_BIT_FORMAT = format16;

  inline StreamCacheReadAheadWindow(GOSoundStream &stream)
    : GOSoundResample::PtrFrameVector<int, int, nChannels>(
      stream.m_ReadAheadBuffer),
      r_cache(stream.cache),
      p_begin(stream.m_ReadAheadBuffer),
      p_end(p_begin + BUFFER_SAMPLES) {}

  inline void Seek(unsigned index, uint8_t channelN) {
    unsigned readAheadIndexTo = index + windowLen;

    if (r_cache.m_position < readAheadIndexTo) {
      unsigned writePosition = std::max(r_cache.m_position, index);
      // pWrite1 points somewhere in the first half of the buffer
      int *pWrite1 = p_begin + nChannels * (writePosition % windowLen);
      // pWrite2 points somewhere in the second half of the buffer
      int *pWrite2 = pWrite1 + WINDOW_SAMPLES;

      while (r_cache.m_position < readAheadIndexTo) {
        /* The sample about to be decoded has this index; DecompressionStep
         * increments m_position afterwards, so m_position itself no longer
         * identifies it. */
        unsigned lastDecompressedPos = r_cache.m_position;

        r_cache.DecompressionStep(nChannels, format16);

        /* fill the read ahead buffer. If lastDecompressedPos >= index we
          assume that the previous samples already present */
        if (lastDecompressedPos >= index) {
          const int *pRead = r_cache.m_value;

          for (uint8_t i = nChannels; i > 0; i--)
            *(pWrite1++) = *(pWrite2++) = *(pRead++);
          /* because stream.m_ReadAheadBuffer is a ring buffer of a double
           * windowLen, pWrite2 may move out of the buffer. Reset it to the
           * buffer begin, so pWrite pointers would swap */
          if (pWrite2 >= p_end)
            pWrite2 -= BUFFER_SAMPLES;
        }
      }
    }
    /* Now the ring buffer contains windowLen continous samples in the positions
     * from index % windowLen to index % windowLen + windowLen. So use Seek of
     * the parent class */
    GOSoundResample::PtrFrameVector<int, int, nChannels>::Seek(
      index % windowLen, channelN);
  }
};

/* The block decode functions should provide whatever the normal resolution of
 * the audio is. The fade engine should ensure that this data is always brought
 * into the correct range. */

template <class ResamplerT, class WindowT>
void GOSoundStream::DecodeBlock(
  unsigned resamplerPosIncrement, float *pOut, unsigned nOutSamples) {
  ResamplerT resampler(*resample, resamplerPosIncrement);

  constexpr bool isReadAhead = requires { WindowT::IS_16_BIT_FORMAT; };

  if constexpr (
    isReadAhead && ResamplerT::template isAvx2Supported<WindowT, 2>())
    DecodeCompressedBlock<
      ResamplerT,
      WindowT::IS_16_BIT_FORMAT,
      WindowT::m_NChannels>(
      resampler, resamplerPosIncrement, pOut, nOutSamples);
  else {
    WindowT w(*this);

    resampler.template ResampleBlock<WindowT, 2>(
      resamplerPosIncrement, m_ResamplingPos, w, pOut, nOutSamples);
  }
}

template <class ResamplerT, bool format16, uint8_t nChannels>
void GOSoundStream::DecodeCompressedBlock(
  const ResamplerT &resampler,
  unsigned resamplerPosIncrement,
  float *pOut,
  unsigned nOutSamples) {
  constexpr unsigned WINDOW_LEN = ResamplerT::VECTOR_LENGTH;
  constexpr unsigned WINDOW_ITEMS = WINDOW_LEN * nChannels;
  // The windows of one chunk start at the frames 0..MAX_START_FRAME
  constexpr unsigned MAX_START_FRAME = 512;
  constexpr uint64_t MAX_START_UNITS
    = GOSoundResample::UPSAMPLE_FACTOR * uint64_t(MAX_START_FRAME + 1) - 1;
  using FrameVector = GOSoundResample::PtrFrameVector<int, int, nChannels>;

  int items[(MAX_START_FRAME + WINDOW_LEN) * nChannels];

  assert(resamplerPosIncrement > 0);
  while (nOutSamples > 0) {
    const unsigned firstFrame = m_ResamplingPos.GetIndex();
    const unsigned fraction = m_ResamplingPos.GetFraction();
    // At least one frame fits at any rate
    const unsigned nChunkSamples = (unsigned)std::min<uint64_t>(
      nOutSamples, (MAX_START_UNITS - fraction) / resamplerPosIncrement + 1);
    const unsigned endFrame
      = firstFrame + WINDOW_LEN
      + GOSoundResample::getIndexIncrementByUnits(
          fraction, uint64_t(nChunkSamples - 1) * resamplerPosIncrement);
    int *pItem = items;

    // Take the frames decompressed earlier from the ring buffer
    if (cache.m_position > firstFrame) {
      const unsigned nItems = (cache.m_position - firstFrame) * nChannels;

      assert(nItems <= WINDOW_ITEMS);
      pItem = std::copy_n(
        m_ReadAheadBuffer + firstFrame % WINDOW_LEN * nChannels, nItems, pItem);
    }

    // A local copy lets the compiler keep the decoder state in registers
    GOSoundCompressionCache localCache = cache;

    while (localCache.m_position < firstFrame)
      localCache.DecompressionStep(nChannels, format16);
    while (localCache.m_position < endFrame) {
      localCache.DecompressionStep(nChannels, format16);
      // Not std::copy_n: it loads both items at once and stalls on the stores
      for (uint8_t channelI = 0; channelI < nChannels; ++channelI)
        *(pItem++) = localCache.m_value[channelI];
    }
    cache = localCache;

    // Leave the last window in the ring buffer for the next chunk
    const int *pLastWindowEnd = pItem;
    const int *pLastWindow = pLastWindowEnd - WINDOW_ITEMS;
    const unsigned ringOffset = (endFrame % WINDOW_LEN) * nChannels;
    int *pRingEnd = std::copy(
      pLastWindow + WINDOW_ITEMS - ringOffset,
      pLastWindowEnd,
      m_ReadAheadBuffer);

    pRingEnd = std::copy(
      pLastWindow, pLastWindow + WINDOW_ITEMS - ringOffset, pRingEnd);
    std::copy(m_ReadAheadBuffer, pRingEnd, pRingEnd);

    FrameVector fV(items);

    m_ResamplingPos.SetIndex(0);
    resampler.template ResampleBlock<FrameVector, 2>(
      resamplerPosIncrement, m_ResamplingPos, fV, pOut, nChunkSamples);
    m_ResamplingPos.SetIndex(firstFrame + m_ResamplingPos.GetIndex());
    pOut += 2 * nChunkSamples;
    nOutSamples -= nChunkSamples;
  }
}

template <class WindowT>
std::array<int, MAX_OUTPUT_CHANNELS> GOSoundStream::ReadFrame(
  unsigned frameIndex) {
  static_assert(WindowT::m_NChannels <= MAX_OUTPUT_CHANNELS);

  WindowT w(*this);
  std::array<int, MAX_OUTPUT_CHANNELS> items{};
  int *pItem = items.data();

  for (uint8_t channelI = 0; channelI < WindowT::m_NChannels; ++channelI) {
    w.Seek(frameIndex, channelI);

    const auto item = w.NextItem();

    // The items of a float window are brought to the raw units of the section
    if constexpr (std::is_floating_point_v<decltype(item)>)
      *(pItem++) = GOWave::floatToIntQ23(item);
    else
      *(pItem++) = item;
  }
  return items;
}

template <class WindowT, class ResamplerT>
GOSoundStream::Decoder GOSoundStream::makeDecoder() {
  return {
    &GOSoundStream::DecodeBlock<ResamplerT, WindowT>,
    &GOSoundStream::ReadFrame<WindowT>};
}

template <class ResamplerT, uint8_t nChannels>
GOSoundStream::Decoder GOSoundStream::getDecoder(
  uint8_t nBitsPerSoundItem, bool isFloat, bool isCompressed) {
  // A compressed section stores int32, so it needs no float decoder
  assert(!isCompressed || !isFloat);

  Decoder decoder{};

  if (isCompressed) {
    constexpr bool IS_LINEAR
      = std::is_same_v<ResamplerT, GOSoundResample::LinearResampler>;
    using Cache16 = std::conditional_t<
      IS_LINEAR,
      StreamCacheWindow<true, nChannels>,
      StreamCacheReadAheadWindow<true, ResamplerT::VECTOR_LENGTH, nChannels>>;
    using Cache8 = std::conditional_t<
      IS_LINEAR,
      StreamCacheWindow<false, nChannels>,
      StreamCacheReadAheadWindow<false, ResamplerT::VECTOR_LENGTH, nChannels>>;

    assert(nBitsPerSoundItem >= 12);
    decoder = nBitsPerSoundItem >= 20 ? makeDecoder<Cache16, ResamplerT>()
                                      : makeDecoder<Cache8, ResamplerT>();
  } else if (nBitsPerSoundItem <= 8)
    decoder
      = makeDecoder<StreamPtrWindow<GOInt8, int, nChannels>, ResamplerT>();
  else if (nBitsPerSoundItem <= 16)
    decoder
      = makeDecoder<StreamPtrWindow<GOInt16, int, nChannels>, ResamplerT>();
  else if (nBitsPerSoundItem <= 24)
    decoder
      = makeDecoder<StreamPtrWindow<GOInt24, int, nChannels>, ResamplerT>();
  else if (isFloat)
    decoder
      = makeDecoder<StreamPtrWindow<GOFloat32, float, nChannels>, ResamplerT>();
  else
    // int32 raw units of the end segments of a compressed float section
    decoder
      = makeDecoder<StreamPtrWindow<GOInt32, int, nChannels>, ResamplerT>();
  return decoder;
}

template <class ResamplerT>
GOSoundStream::Decoder GOSoundStream::getDecoder(
  uint8_t nChannels,
  uint8_t nBitsPerSoundItem,
  bool isFloat,
  bool isCompressed) {
  Decoder decoder{};

  if (nChannels == 1)
    decoder
      = getDecoder<ResamplerT, 1>(nBitsPerSoundItem, isFloat, isCompressed);
  else if (nChannels == 2)
    decoder
      = getDecoder<ResamplerT, 2>(nBitsPerSoundItem, isFloat, isCompressed);
  return decoder;
}

GOSoundStream::Decoder GOSoundStream::getDecoder(
  uint8_t nChannels,
  uint8_t nBitsPerSoundItem,
  bool isFloat,
  bool isCompressed,
  GOSoundResample::InterpolationType interpolationType) {
  using Resample = GOSoundResample;
  Decoder decoder{};

  switch (interpolationType) {
  case Resample::GO_LINEAR_INTERPOLATION:
    decoder = getDecoder<Resample::LinearResampler>(
      nChannels, nBitsPerSoundItem, isFloat, isCompressed);
    break;
  case Resample::GO_POLYPHASE_INTERPOLATION:
    decoder = getDecoder<Resample::PolyphaseResampler>(
      nChannels, nBitsPerSoundItem, isFloat, isCompressed);
    break;
  case Resample::GO_BANDLIMITED_INTERPOLATION:
    decoder = getDecoder<Resample::BandlimitedResampler>(
      nChannels, nBitsPerSoundItem, isFloat, isCompressed);
    break;
  }
  assert(decoder.fmDecodeBlock && "unsupported decoder configuration");
  return decoder;
}

GOSoundStream::Decoder GOSoundStream::getDecoderFor(
  const GOSoundAudioSection *pSection,
  bool isFloat,
  bool isCompressed,
  GOSoundResample::InterpolationType interpolationType) {
  return getDecoder(
    pSection->GetChannels(),
    pSection->GetBitsPerSample(),
    isFloat,
    isCompressed,
    interpolationType);
}

unsigned GOSoundStream::GoToStartSegment(unsigned startSegmentIndex) {
  const GOSoundAudioSection::StartSegment &startSegment
    = audio_section->GetStartSegment(startSegmentIndex);
  const GOSoundAudioSection::EndSegment &endSegment
    = audio_section->GetEndSegment(
      audio_section->PickEndSegment(startSegmentIndex));
  const unsigned char *pData = audio_section->GetData();

  // start segment
  ptr = pData;
  if (audio_section->IsCompressed()) {
    cache = startSegment.cache;
    cache.m_ptr = pData + (intptr_t)cache.m_ptr;
  }

  // end segment
  transition_position = endSegment.transition_offset;
  end_ptr = endSegment.end_ptr;
  end_pos = endSegment.end_pos;

  // next start segment
  m_NextStartSegmentIndex = endSegment.next_start_segment_index;

  assert(end_pos >= startSegment.start_offset);

  return startSegment.start_offset;
}

unsigned GOSoundStream::InitFromSection(
  const GOSoundAudioSection *pSection,
  unsigned startSegmentIndex,
  GOSoundResample::InterpolationType interpolationType) {
  const bool isFloatData = pSection->IsFloatData();

  audio_section = pSection;
  m_decoder = getDecoderFor(
    pSection, isFloatData, pSection->IsCompressed(), interpolationType);
  // End segments are never compressed: they are float exactly when the
  // section is not compressed
  m_EndDecoder = getDecoderFor(pSection, isFloatData, false, interpolationType);

  const unsigned startOffset = GoToStartSegment(startSegmentIndex);
  const unsigned centrePoint
    = GOSoundResample::getCentrePoint(interpolationType);

  assert(centrePoint <= GOSoundAudioSection::PROLOGUE_LENGTH);
  return startSegmentIndex
    ? startOffset
    : startOffset + GOSoundAudioSection::PROLOGUE_LENGTH - centrePoint;
}

void GOSoundStream::InitStream(
  const GOSoundResample *pResample,
  const GOSoundAudioSection *pSection,
  GOSoundResample::InterpolationType interpolationType,
  unsigned startSegmentIndex) {
  resample = pResample;

  const unsigned startOffset
    = InitFromSection(pSection, startSegmentIndex, interpolationType);

  m_ResamplingPos.Init(startOffset);
}

void GOSoundStream::InitAlignedStream(
  const GOSoundAudioSection *pSection,
  GOSoundResample::InterpolationType interpolationType,
  const GOSoundStream *pExistingStream) {
  // Release section
  GOSoundReleaseAlignTable *releaseAligner = pSection->GetReleaseAligner();

  resample = pExistingStream->resample;

  unsigned startOffset = InitFromSection(
    pSection, pSection->GetReleaseStartSegment(), interpolationType);

  // Alignment matches PCM at the window start. Use the natural start while
  // the attack's matching frames would include the zero prologue.
  if (
    releaseAligner
    && pExistingStream->m_ResamplingPos.GetIndex()
      >= GOSoundAudioSection::PROLOGUE_LENGTH) {
    GOSoundReleaseAlignTable::History history;

    pExistingStream->GetHistory(history);
    const unsigned alignedOffset
      = releaseAligner->GetPositionFor(history, pSection->GetChannels());

    // A short section can have an empty alignment table.
    if (alignedOffset)
      startOffset = alignedOffset;
  }
  m_ResamplingPos.Init(
    startOffset, pExistingStream->m_ResamplingPos.GetFraction());
}

unsigned GOSoundStream::GetSampleRate() const {
  return audio_section->GetSampleRate();
}

bool GOSoundStream::ReadBlock(
  unsigned resamplerPosIncrement, GOSoundBufferMutable &outBuffer) {
  float *pData = outBuffer.GetData();
  unsigned nFrames = outBuffer.GetNFrames();
  bool res = true;

  while (nFrames > 0) {
    unsigned currSrcOffset = m_ResamplingPos.GetIndex();

    if (currSrcOffset < end_pos) { // the loop has not yet fully played
      // whether we are playing the start or the end segment
      bool isToPlayMain = currSrcOffset < transition_position;
      unsigned finishPos = isToPlayMain ? transition_position : end_pos;
      unsigned targetSamples = std::min(
        m_ResamplingPos.AvailableTargetSamples(
          finishPos, resamplerPosIncrement),
        nFrames);

      assert(targetSamples > 0);
      if (isToPlayMain) {
        assert(m_decoder.fmDecodeBlock);
        (this->*m_decoder.fmDecodeBlock)(
          resamplerPosIncrement, pData, targetSamples);
      } else {
        assert(m_EndDecoder.fmDecodeBlock);

        // Setup ptr and position required by the end-block
        GoToEndSegment();
        // we continue to use the same position as before because end_ptr is a
        // "virtual" pointer: end_data - transition_offset
        (this->*m_EndDecoder.fmDecodeBlock)(
          resamplerPosIncrement, pData, targetSamples);
      }
      pData += 2 * targetSamples;
      nFrames -= targetSamples;
      assert(!nFrames || m_ResamplingPos.GetIndex() >= finishPos);
    } else if (m_NextStartSegmentIndex >= 0) {
      // switch to the start of the loop.
      // overflowOffset must be computed BEFORE GoToStartSegment(): it
      // overwrites end_pos with the new segment's end position.
      const unsigned overflowOffset = currSrcOffset - end_pos;
      const unsigned startOffset = GoToStartSegment(m_NextStartSegmentIndex);
      const unsigned newSrcOffset = startOffset + overflowOffset;

      m_ResamplingPos.SetIndex(newSrcOffset);
      if (newSrcOffset >= end_pos) { // invalid loop. Using it might cause
                                     // infinite iterations here
        wxLogError(
          "GOSoundStream::ReadBlock: Breaking invalid loop: start_offset=%d, "
          "end_pos=%d, new_pos=%d",
          startOffset,
          end_pos,
          newSrcOffset);
        // force exit at the next iteration
        m_NextStartSegmentIndex = -1;
      }
    } else { // no loop available
      outBuffer.GetSubBuffer(outBuffer.GetNFrames() - nFrames, nFrames)
        .FillWithSilence();
      nFrames = 0;
      res = false;
    }
  }
  return res;
}

void GOSoundStream::GetHistory(
  GOSoundReleaseAlignTable::History &outHistory) const {
  // The window may decode ahead. Keep the playing stream's state intact.
  GOSoundStream stream = *this;
  unsigned frameIndex = std::min(m_ResamplingPos.GetIndex(), end_pos);

  static_assert(BLOCK_HISTORY <= GOSoundAudioSection::MAX_READAHEAD);
  for (auto &frame : outHistory) {
    const bool isInEndSegment = frameIndex >= transition_position;
    const ReadFrameFunction fmReadFrame
      = (isInEndSegment ? m_EndDecoder : m_decoder).fmReadFrame;

    if (isInEndSegment)
      stream.GoToEndSegment();
    assert(fmReadFrame);
    frame = (stream.*fmReadFrame)(frameIndex++);
  }
}
