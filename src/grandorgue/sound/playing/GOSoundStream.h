/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDSTREAM_H
#define GOSOUNDSTREAM_H

#include <array>

#include "sound/dsp-kernels/GOSoundResample.h"

#include "GOSoundCompressionCache.h"
#include "GOSoundReleaseAlignTable.h"

class GOSoundAudioSection;
class GOSoundBufferMutable;

class GOSoundStream {
private:
  // Access for unit tests, as in GOSoundVibratoProcessor
  friend class GOTestSoundStream;

  /* Maximum number of consecutive source frames needed to resample one
   * output frame. The widest resampler determines the read-ahead capacity. */
  static constexpr unsigned MAX_WINDOW_LEN = GOSoundResample::MAX_POINTS;
  /* Maximum number of audio chanels in the source samples */
  static constexpr unsigned MAX_INPUT_CHANNELS = 2;

  const GOSoundAudioSection *audio_section;
  const GOSoundResample *resample;

  template <class SampleT, class ResItemT, uint8_t nChannels>
  class StreamPtrWindow;

  template <bool format16, uint8_t nChannels> class StreamCacheWindow;

  template <bool format16, unsigned windowLen, uint8_t nChannels>
  class StreamCacheReadAheadWindow;

  /**
   * Decodes a block from the current resampling position.
   * @param resamplerPosIncrement source advance per output frame
   * @param pOut interleaved stereo output frames
   * @param nOutSamples number of output frames
   */
  using DecodeBlockFunction = void (GOSoundStream::*)(
    unsigned resamplerPosIncrement, float *pOut, unsigned nOutSamples);

  /**
   * Reads one unscaled, unresampled source frame at its absolute index in
   * the audio section. For a compressed window, indices must be at or ahead
   * of the current position and must not decrease between calls. The window
   * may decode ahead, so use this on a copy of a playing stream. For the end
   * segment, first switch to its data with GoToEndSegment().
   * @param frameIndex index of the source frame to read
   * @return one item per channel, with unused channels zeroed
   */
  using ReadFrameFunction = std::array<int, MAX_OUTPUT_CHANNELS> (
    GOSoundStream::*)(unsigned frameIndex);

  /** Pairs the block decoder and frame reader of the same window. */
  struct Decoder {
    DecodeBlockFunction fmDecodeBlock;
    ReadFrameFunction fmReadFrame;
  };

  /** Decoder of the main audio section data. */
  Decoder m_decoder;
  /** Decoder of the uncompressed end segment. */
  Decoder m_EndDecoder;

  /* Current pointer. Used in the DecodeBlock functions. May be a real pointer
   * to the audio section data or an end segment vir tual pointer */
  const unsigned char *ptr;

  // A virtual pointer to the end segment. An real pointer has the
  // transition_position offset from this
  const unsigned char *end_ptr;

  // when to switch to the end segment
  unsigned transition_position;
  // loop end pos, when to switch to the next start segment
  unsigned end_pos;
  // -1 means it is not looped sample, otherwise the index of the start segment
  int m_NextStartSegmentIndex;

  GOSoundResample::ResamplingPosition m_ResamplingPos;

  /* The cache and ring are initialized so the stream can be copied before
   * any compressed data has been decoded. */
  GOSoundCompressionCache cache{};

  /* A ring buffer for resampling of compressed samples. It has double
   * MAX_WINDOW_LEN length for having a continous memory region of
   * MAX_WINDOW_LEN samples */
  int m_ReadAheadBuffer[MAX_INPUT_CHANNELS * MAX_WINDOW_LEN * 2]{};

  /* The block decode functions should provide whatever the normal resolution of
   * the audio is. The fade engine should ensure that this data is always
   * brought into the correct range. */
  template <class ResamplerT, class WindowT>
  void DecodeBlock(
    unsigned resamplerPosIncrement, float *pOut, unsigned nOutSamples);

  /**
   * DecodeBlock() for compressed data and the AVX2 filter. It decompresses all
   * the frames of a chunk to a linear buffer and only then filters them:
   * reading a whole SIMD window right after writing its items one by one stalls
   * the CPU. Between the calls the last window is kept in m_ReadAheadBuffer, in
   * the layout of StreamCacheReadAheadWindow.
   * @tparam format16 the compression format, see GOSoundCompressionCache
   * @tparam nChannels number of input channels, 1 or 2
   * @param resampler the resampler created for resamplerPosIncrement
   * @param resamplerPosIncrement source advance per output frame, > 0
   * @param pOut interleaved stereo output frames
   * @param nOutSamples number of output frames
   */
  template <class ResamplerT, bool format16, uint8_t nChannels>
  void DecodeCompressedBlock(
    const ResamplerT &resampler,
    unsigned resamplerPosIncrement,
    float *pOut,
    unsigned nOutSamples);

  /**
   * Reads a source frame through the same window type as its block decoder.
   * @tparam WindowT source frame vector type
   * @param frameIndex absolute source frame index
   * @return the stored items of the frame with unused channels zeroed
   */
  template <class WindowT>
  std::array<int, MAX_OUTPUT_CHANNELS> ReadFrame(unsigned frameIndex);

  /**
   * Pairs decoding and frame reading for one window.
   * @tparam WindowT source frame vector type for both functions
   * @tparam ResamplerT resampler used for block decoding
   */
  template <class WindowT, class ResamplerT> static Decoder makeDecoder();

  /**
   * Returns the decoder for a resampler and a compile-time channel count.
   * @tparam ResamplerT resampler used by the block decoder
   * @tparam nChannels number of input channels, 1 or 2
   * @param nBitsPerSoundItem bit depth of the audio data
   * @param isFloat whether the uncompressed items above 24 bits are IEEE
   *   floats, otherwise int32; false if isCompressed
   * @param isCompressed whether the audio data is compressed
   * @return the decoder for that format
   */
  template <class ResamplerT, uint8_t nChannels>
  static Decoder getDecoder(
    uint8_t nBitsPerSoundItem, bool isFloat, bool isCompressed);

  /**
   * Selects the mono or stereo decoder for a resampler.
   * @tparam ResamplerT resampler used by the block decoder
   * @param nChannels number of input channels, 1 or 2
   * @param nBitsPerSoundItem bit depth of the audio data
   * @param isFloat whether the uncompressed items above 24 bits are IEEE
   *   floats, otherwise int32; false if isCompressed
   * @param isCompressed whether the audio data is compressed
   * @return the decoder for that format
   */
  template <class ResamplerT>
  static Decoder getDecoder(
    uint8_t nChannels,
    uint8_t nBitsPerSoundItem,
    bool isFloat,
    bool isCompressed);

  /**
   * Returns the decoder for a source format and interpolation type.
   * It is a static class member because it uses the private Decoder type and
   * the private window classes.
   * @param nChannels number of channels, 1 or 2
   * @param nBitsPerSoundItem bit depth of the audio data
   * @param isFloat whether the uncompressed items above 24 bits are IEEE
   *   floats, otherwise int32; false if isCompressed
   * @param isCompressed whether the audio data is compressed
   * @param interpolationType resampler to use
   * @return the decoder, with both functions null for an unsupported format
   */
  static Decoder getDecoder(
    uint8_t nChannels,
    uint8_t nBitsPerSoundItem,
    bool isFloat,
    bool isCompressed,
    GOSoundResample::InterpolationType interpolationType);

  /**
   * Returns the decoder for the audio data of a section.
   * @param pSection section providing the channel count and bit depth
   * @param isFloat whether the uncompressed items above 24 bits are IEEE
   *   floats, otherwise int32; false if isCompressed
   * @param isCompressed whether the data is compressed, false for end segments
   * @param interpolationType resampler to use
   * @return the decoder for the given section and interpolation type
   */
  static Decoder getDecoderFor(
    const GOSoundAudioSection *pSection,
    bool isFloat,
    bool isCompressed,
    GOSoundResample::InterpolationType interpolationType);

  /**
   * Reads BLOCK_HISTORY source frames for release alignment on a copy of the
   * stream. An overshoot at the section end starts in the end-segment padding.
   * @param outHistory frames starting at the current source index, clamped
   *   to the section end, with unused channels zeroed
   */
  void GetHistory(GOSoundReleaseAlignTable::History &outHistory) const;

  /**
   * Switches the stream to the start segment with the given index.
   * Sets up ptr, cache, end segment fields and next segment index.
   * Returns start_offset of the start segment.
   */
  unsigned GoToStartSegment(unsigned startSegmentIndex);

  /** Switches the stream to the end segment. */
  void GoToEndSegment() { ptr = end_ptr; }

  /**
   * Initializes audio_section, sets up decode functions and switches
   * to the start segment with the given index.
   * @param pSection the section to play
   * @param startSegmentIndex the index of the start segment
   * @param interpolationType the resampler to use
   * @return the first window start. For segment 0 this centres the window on
   *   the first PCM frame. Other segments use their stored start offset.
   */
  unsigned InitFromSection(
    const GOSoundAudioSection *pSection,
    unsigned startSegmentIndex,
    GOSoundResample::InterpolationType interpolationType);

public:
  /**
   * Initializes a stream to play this audio section from the beginning of a
   * start segment. The resampling rate is not stored in the stream: the owner
   * passes it to ReadBlock().
   * @param startSegmentIndex the start segment to begin in: 0 starts at the
   *   beginning of the file (the default, as for a pipe), 1 starts at the
   *   first loop, the next ones at the next loops, see
   *   GOSoundAudioSection::Setup(). For the segment 0 the first output frame
   *   is the first frame of the file. For the other segments the window of the
   *   interpolation starts at the first frame of the segment (the decoder
   *   state of a compressed section is stored for this position), so the first
   *   output frame is the one GOSoundResample::getCentrePoint(
   *   interpolationType) frames after it (0 for the linear interpolation)
   */
  void InitStream(
    const GOSoundResample *pResample,
    const GOSoundAudioSection *pSection,
    GOSoundResample::InterpolationType interpolationType,
    unsigned startSegmentIndex = 0);

  /**
   * Initializes a release stream aligned to the existing attack stream.
   * Uses release alignment table if available. The fractional part of the
   * position is taken from the existing stream.
   */
  void InitAlignedStream(
    const GOSoundAudioSection *pSection,
    GOSoundResample::InterpolationType interpolationType,
    const GOSoundStream *pExistingStream);

  /**
   * @return the sample rate of the audio section the stream plays. It is
   *   used for computing the resampling increment of a stream that takes over
   *   the rate of another one
   */
  unsigned GetSampleRate() const;

  /**
   * Reads an audio buffer from an audio section stream.
   * One-shot playback reads until the window start passes the last PCM frame.
   * The final windows can contain a short filter tail or silence.
   * The output is in the raw units of the audio section, not normalised: the
   * caller must multiply it by GOSoundAudioSection::GetNormGain() (2^-7 for 8
   * bits, 2^-15 for 16 bits, 2^-23 for 24 bits and a compressed float, 1.0 for
   * an uncompressed float) to get the full scale of 1.0.
   * @param resamplerPosIncrement the constant resampling increment, see
   *   GOSoundResample::rateToFractionIncrement(); must be non-zero
   * @param outBuffer the buffer to fill
   * @return whether the requested frames could all be rendered
   */
  bool ReadBlock(
    unsigned resamplerPosIncrement, GOSoundBufferMutable &outBuffer);
};

#endif /* GOSOUNDSTREAM_H */
