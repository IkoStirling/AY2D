#include "AY2D/TileLockstepSession.h"

#include <algorithm>
#include <vector>

namespace ayt::ay2d {

TileLockstepSession::TileLockstepSession(TileLockstepConfig config)
    : _config(config) {
    if (_config.peerCount == 0) _config.peerCount = 1;
    if (_config.maxBufferedFrames == 0) _config.maxBufferedFrames = 1;
    if (_config.maxCommandsPerPeerFrame == 0) {
        _config.maxCommandsPerPeerFrame = 1;
    }
    _lastChecksum = _world.checksum(0);
}

TileInputSubmitResult TileLockstepSession::submit(TileInputFrame input) {
    if (input.peerId >= _config.peerCount) {
        return TileInputSubmitResult::InvalidPeer;
    }
    if (input.frame < _nextFrame) {
        return TileInputSubmitResult::PastFrame;
    }
    if (input.frame - _nextFrame >= _config.maxBufferedFrames) {
        return TileInputSubmitResult::TooFarAhead;
    }
    if (input.commands.size() > _config.maxCommandsPerPeerFrame) {
        return TileInputSubmitResult::TooManyCommands;
    }

    std::sort(input.commands.begin(), input.commands.end(),
              [](const SimTileCommand& lhs, const SimTileCommand& rhs) {
                  return lhs.sequence < rhs.sequence;
              });
    for (size_t i = 1; i < input.commands.size(); ++i) {
        if (input.commands[i - 1].sequence == input.commands[i].sequence) {
            return TileInputSubmitResult::DuplicateSequence;
        }
    }

    PeerFrames& peers = _pending[input.frame];
    if (peers.find(input.peerId) != peers.end()) {
        return TileInputSubmitResult::DuplicatePeerFrame;
    }
    peers.emplace(input.peerId, std::move(input.commands));
    return TileInputSubmitResult::Accepted;
}

bool TileLockstepSession::canAdvance() const noexcept {
    const auto it = _pending.find(_nextFrame);
    return it != _pending.end() && it->second.size() == _config.peerCount;
}

TileAdvanceResult TileLockstepSession::advance() {
    auto frameIt = _pending.find(_nextFrame);
    if (frameIt == _pending.end()
        || frameIt->second.size() != _config.peerCount) {
        return TileAdvanceResult::WaitingForPeers;
    }

    // B-1 (audit 2026-09-14): apply commands in a global
    // (sequence, peerId) order, NOT in std::map iteration order
    // (which is peer-id ascending and produces order-dependent
    // state when two peers touch the same cell with non-
    // commutative ops). Per-peer command vectors are already
    // sorted by `sequence` from `submit()`; the global sort
    // breaks ties by peerId so two peers issuing the same
    // `sequence` (which submit() forbids within a single peer
    // but allows across peers) still apply deterministically.
    std::vector<std::pair<uint32_t, const SimTileCommand*>> ordered;
    for (const auto& [peerId, commands] : frameIt->second) {
        for (const SimTileCommand& command : commands) {
            ordered.emplace_back(peerId, &command);
        }
    }
    std::sort(ordered.begin(), ordered.end(),
              [](const auto& a, const auto& b) {
                  if (a.second->sequence != b.second->sequence) {
                      return a.second->sequence < b.second->sequence;
                  }
                  return a.first < b.first;
              });
    for (const auto& [peerId, command] : ordered) {
        (void)peerId;
        _world.apply(*command);
    }

    const uint64_t completedFrame = _nextFrame;
    _pending.erase(frameIt);
    ++_nextFrame;
    _lastChecksum = _world.checksum(completedFrame);
    return TileAdvanceResult::Advanced;
}

} // namespace ayt::ay2d
