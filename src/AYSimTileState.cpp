#include "AY2D/SimTileState.h"

namespace ayt::ay2d {

const SimTileState* SimTileWorld::findState(TileCoord cell) const noexcept {
    const auto it = _states.find(cell);
    return it == _states.end() ? nullptr : &it->second;
}

SimTileState SimTileWorld::stateAt(TileCoord cell) const noexcept {
    const SimTileState* state = findState(cell);
    return state ? *state : SimTileState{};
}

void SimTileWorld::setState(TileCoord cell, SimTileState state) {
    if (state.isDefault()) {
        _states.erase(cell);
        return;
    }
    _states[cell] = state;
}

bool SimTileWorld::eraseState(TileCoord cell) noexcept {
    return _states.erase(cell) != 0;
}

void SimTileWorld::apply(const SimTileCommand& command) {
    if (command.operation == SimTileCommandOp::EraseState) {
        _states.erase(command.cell);
        return;
    }

    SimTileState state = stateAt(command.cell);
    switch (command.operation) {
        case SimTileCommandOp::ReplaceState:
            state.scalar = command.scalar;
            state.stateBits = command.stateBits;
            state.tileOverride = command.tileOverride;
            break;
        case SimTileCommandOp::AddScalar:
            state.scalar += command.scalar;
            break;
        case SimTileCommandOp::SetBits:
            state.stateBits |= command.stateBits;
            break;
        case SimTileCommandOp::ClearBits:
            state.stateBits &= ~command.stateBits;
            break;
        case SimTileCommandOp::SetTileOverride:
            state.tileOverride = command.tileOverride;
            break;
        case SimTileCommandOp::ClearTileOverride:
            state.tileOverride = kNoSimTileOverride;
            break;
        case SimTileCommandOp::EraseState:
            break;
    }
    setState(command.cell, state);
}

uint64_t SimTileWorld::checksum(uint64_t completedFrame) const noexcept {
    constexpr uint64_t kOffset = 14695981039346656037ull;
    constexpr uint64_t kPrime = 1099511628211ull;
    uint64_t hash = kOffset;

    auto appendByte = [&](uint8_t byte) {
        hash ^= byte;
        hash *= kPrime;
    };
    auto append32 = [&](uint32_t value) {
        for (uint32_t shift = 0; shift < 32; shift += 8) {
            appendByte(static_cast<uint8_t>((value >> shift) & 0xFFu));
        }
    };
    auto append64 = [&](uint64_t value) {
        for (uint32_t shift = 0; shift < 64; shift += 8) {
            appendByte(static_cast<uint8_t>((value >> shift) & 0xFFu));
        }
    };

    append64(completedFrame);
    append64(static_cast<uint64_t>(_states.size()));
    for (const auto& [cell, state] : _states) {
        append32(static_cast<uint32_t>(cell.x));
        append32(static_cast<uint32_t>(cell.y));
        append32(static_cast<uint32_t>(state.scalar.raw()));
        append32(state.stateBits);
        append32(state.tileOverride);
    }
    return hash;
}

} // namespace ayt::ay2d
