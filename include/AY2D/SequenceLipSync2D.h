#pragma once

#include <AY2D/LipSyncTrack2D.h>
#include <AYSequence/Sequence.h>

namespace ayt::ay2d {

/// Sample one dialogue cue at the host-owned AYSequence playhead. Call for
/// each actor after the existing advance or seek. This never advances Sequence,
/// starts audio, or dispatches its camera, text or event outputs.
[[nodiscard]] inline const LipSyncMouth2D* sampleSequenceLipSync2D(
    const LipSyncTrack2D& track, const sequence::SequencePlayer& player, double cueStartSeconds) noexcept {
    return player.sequence() ? track.sampleAt(player.position(), cueStartSeconds) : track.sample(-1);
}

} // namespace ayt::ay2d
