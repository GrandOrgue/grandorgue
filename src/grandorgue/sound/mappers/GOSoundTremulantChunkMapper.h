/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#ifndef GOSOUNDTREMULANTCHUNKMAPPER_H
#define GOSOUNDTREMULANTCHUNKMAPPER_H

#include "sound/processing/GOSoundProcessingPrmMapper.h"
#include "sound/tasks/GOSoundTremulantTask.h"

/**
 * Drives one processor from one GOSoundTremulantTask: once per round it
 * passes the chunk that the task publishes to the processor (issue #709).
 * Lives in sound/mappers/ (not sound/processing/) because it depends on
 * tasks/; the model is not touched at all - the task already took its values
 * from the tremulant. Instantiated as GOSoundTremulantVibratoMapper.
 *
 * Call order contract: EnsureParametersUpToDate() must be called after the
 * task's DoRun() of the same round and before the chain's Process() calls;
 * GOSoundWindchestTask::DoRun() guarantees this. The chunk stays valid until
 * the task's next DoRun(), i.e. for all the Process() calls of the round.
 *
 * After a wave form swap (GOSoundOrganEngine::CommitTremulantWaveForms()) the
 * chunk left in the processor points into the replaced form and is stale
 * until the next EnsureParametersUpToDate(). It is never dereferenced: the
 * chain's Process() runs only after that call in every round.
 *
 * There is no last-value cache: the chunk moves every round and passing it
 * copies at most three fields. The task's getter asserts that it is done.
 *
 * @tparam TProcessor the processor type
 * @tparam fmGetChunk a const member function of GOSoundTremulantTask that
 *   returns the chunk of the round
 * @tparam fmSetChunk a member function of TProcessor that takes it
 */
template <class TProcessor, auto fmGetChunk, auto fmSetChunk>
class GOSoundTremulantChunkMapper : public GOSoundProcessingPrmMapper {
private:
  /* The task whose chunk is passed on; must outlive this mapper (the engine
   * destroys the windchest tasks, with their chains, before the tremulant
   * tasks) */
  const GOSoundTremulantTask &r_task;

public:
  /**
   * @param task the source of the chunk
   * @param processor the target; must outlive this mapper
   */
  GOSoundTremulantChunkMapper(
    const GOSoundTremulantTask &task, TProcessor &processor)
    : GOSoundProcessingPrmMapper(processor), r_task(task) {}

  /** Passes the task's chunk to the processor; see the class comment */
  void EnsureParametersUpToDate() override {
    (static_cast<TProcessor &>(r_processor)
     .*fmSetChunk)((r_task.*fmGetChunk)());
  }
};

#endif /* GOSOUNDTREMULANTCHUNKMAPPER_H */
