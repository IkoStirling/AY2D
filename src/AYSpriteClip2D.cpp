#include <AY2D/SpriteClip2D.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>

namespace ayt::ay2d {
namespace {

bool fail(std::string* error, const char* reason) {
    if (error) *error = reason;
    return false;
}

bool safePath(std::string_view path) noexcept {
    if (path.empty() || path.front() == '/' || path.back() == '/' ||
        path.find('\\') != path.npos ||
        path.find(':') != path.npos || path.find('\0') != path.npos)
        return false;
    std::size_t begin = 0;
    while (begin < path.size()) {
        const auto end = path.find('/', begin);
        const auto segment = path.substr(begin, end == path.npos ? path.npos : end - begin);
        if (segment.empty() || segment == "." || segment == "..") return false;
        if (end == path.npos) break;
        begin = end + 1;
    }
    return true;
}

bool validName(std::string_view value) noexcept {
    return !value.empty() && value.size() <= 96 &&
        value.find('\0') == value.npos;
}

std::uint64_t saturatingAdd(std::uint64_t a, std::uint64_t b) noexcept {
    return b > (std::numeric_limits<std::uint64_t>::max)() - a
        ? (std::numeric_limits<std::uint64_t>::max)() : a + b;
}

std::uint64_t timelineFingerprint(const SpriteClip2D& clip) noexcept {
    std::uint64_t value = 14695981039346656037ull;
    const auto byte = [&](std::uint8_t part) {
        value = (value ^ part) * 1099511628211ull;
    };
    const auto integer = [&](std::uint64_t number) {
        for (unsigned i = 0; i < 8; ++i) {
            byte(static_cast<std::uint8_t>(number));
            number >>= 8;
        }
    };
    byte(clip.loop ? 1 : 0);
    integer(clip.frames.size());
    for (const auto& frame : clip.frames) {
        integer(frame.durationMs);
        integer(frame.cues.size());
        for (const auto& cue : frame.cues) {
            integer(cue.size());
            for (unsigned char part : cue) byte(part);
        }
    }
    return value;
}

} // namespace

bool SpriteClipSet2D::validate(std::string* error) const {
    if (pages.empty() || pages.size() > 64)
        return fail(error, "sprite clip set requires 1..64 atlas pages");
    if (clips.empty() || clips.size() > 256)
        return fail(error, "sprite clip set requires 1..256 named clips");
    std::unordered_set<std::string> pageNames;
    for (const auto& page : pages) {
        if (!safePath(page.texturePath) || page.texturePath.size() > 512 ||
            !pageNames.insert(page.texturePath).second)
            return fail(error, "unsafe or duplicate atlas page path");
        if (page.width == 0 || page.height == 0 ||
            page.width > 8192 || page.height > 8192)
            return fail(error, "atlas page dimensions exceed 1..8192");
    }
    std::unordered_set<std::string> clipNames;
    std::uint32_t totalFrames = 0;
    for (const auto& clip : clips) {
        if (!validName(clip.name) || !clipNames.insert(clip.name).second)
            return fail(error, "empty, oversized or duplicate clip name");
        if (clip.frames.empty() || clip.frames.size() > 4096 ||
            totalFrames > 16384u - clip.frames.size())
            return fail(error, "sprite clip frame budget exceeded");
        totalFrames += static_cast<std::uint32_t>(clip.frames.size());
        std::uint64_t totalUs = 0;
        for (const auto& frame : clip.frames) {
            if (frame.page >= pages.size())
                return fail(error, "frame references missing atlas page");
            const auto& page = pages[frame.page];
            if (frame.width == 0 || frame.height == 0 ||
                frame.x > page.width || frame.y > page.height ||
                frame.width > page.width - frame.x ||
                frame.height > page.height - frame.y)
                return fail(error, "frame rectangle exceeds atlas page");
            if (frame.canvasWidth == 0 || frame.canvasHeight == 0 ||
                frame.canvasWidth > 8192 || frame.canvasHeight > 8192 ||
                frame.trimX > frame.canvasWidth ||
                frame.trimY > frame.canvasHeight ||
                frame.width > frame.canvasWidth - frame.trimX ||
                frame.height > frame.canvasHeight - frame.trimY)
                return fail(error, "trimmed frame exceeds logical canvas");
            if (frame.pivotX < -8192 || frame.pivotX > 16384 ||
                frame.pivotY < -8192 || frame.pivotY > 16384)
                return fail(error, "frame pivot exceeds supported range");
            if (frame.durationMs == 0 || frame.durationMs > 60000)
                return fail(error, "frame duration exceeds 1..60000 ms");
            totalUs += static_cast<std::uint64_t>(frame.durationMs) * 1000u;
            if (totalUs > 3600000000ULL)
                return fail(error, "clip duration exceeds one hour");
            if (frame.cues.size() > 16 || frame.sockets.size() > 16)
                return fail(error, "frame cue or socket budget exceeded");
            std::unordered_set<std::string> socketNames;
            for (const auto& cue : frame.cues) {
                if (!validName(cue)) return fail(error, "invalid frame cue name");
            }
            for (const auto& socket : frame.sockets) {
                if (!validName(socket.name) ||
                    !socketNames.insert(socket.name).second ||
                    socket.x < -8192 || socket.x > 16384 ||
                    socket.y < -8192 || socket.y > 16384)
                    return fail(error, "invalid or duplicate frame socket");
            }
        }
    }
    if (error) error->clear();
    return true;
}

const SpriteClip2D* SpriteClipSet2D::find(std::string_view name) const noexcept {
    for (const auto& clip : clips)
        if (clip.name == name) return &clip;
    return nullptr;
}

bool spriteClipArtSwapCompatible2D(const SpriteClipSet2D& source,
                                   const SpriteClipSet2D& target,
                                   std::string* error) {
    std::string detail;
    const auto reject = [&](std::string reason) {
        if (error) *error = std::move(reason);
        return false;
    };
    if (!source.validate(&detail)) return reject("source clip set: " + detail);
    if (!target.validate(&detail)) return reject("target clip set: " + detail);
    if (source.clips.size() != target.clips.size())
        return reject("clip set names differ");
    for (const auto& original : source.clips) {
        const auto* replacement = target.find(original.name);
        if (!replacement) return reject("missing clip: " + original.name);
        if (original.loop != replacement->loop ||
            original.frames.size() != replacement->frames.size())
            return reject("clip timeline differs: " + original.name);
        for (std::size_t index = 0; index < original.frames.size(); ++index) {
            const auto& before = original.frames[index];
            const auto& after = replacement->frames[index];
            if (before.durationMs != after.durationMs ||
                before.cues != after.cues)
                return reject("frame timing or cues differ: " + original.name);
            if (before.sockets.size() != after.sockets.size())
                return reject("frame socket names differ: " + original.name);
            for (const auto& socket : before.sockets) {
                const auto found = std::find_if(after.sockets.begin(),
                    after.sockets.end(), [&](const SpriteClipSocket2D& other) {
                        return other.name == socket.name;
                    });
                if (found == after.sockets.end())
                    return reject("frame socket names differ: " + original.name);
            }
        }
    }
    if (error) error->clear();
    return true;
}

bool spriteClipPose2D(const SpriteClipSet2D& set,
                      const SpriteClipFrame2D& frame,
                      float unitsPerPixel, SpriteClipPose2D& out) noexcept {
    return spriteClipPose2D(set, frame, unitsPerPixel, false, out);
}

bool spriteClipPose2D(const SpriteClipSet2D& set,
                      const SpriteClipFrame2D& frame,
                      float unitsPerPixel, bool mirrorX,
                      SpriteClipPose2D& out) noexcept {
    if (!std::isfinite(unitsPerPixel) || unitsPerPixel <= 0 ||
        frame.page >= set.pages.size()) return false;
    const auto& page = set.pages[frame.page];
    if (!page.width || !page.height || !frame.width || !frame.height ||
        frame.x > page.width || frame.y > page.height ||
        frame.width > page.width - frame.x ||
        frame.height > page.height - frame.y ||
        frame.trimX > frame.canvasWidth || frame.trimY > frame.canvasHeight ||
        frame.width > frame.canvasWidth - frame.trimX ||
        frame.height > frame.canvasHeight - frame.trimY) return false;
    SpriteClipPose2D candidate;
    candidate.texturePath = page.texturePath;
    candidate.u0 = static_cast<float>(frame.x) / page.width;
    candidate.v0 = static_cast<float>(frame.y) / page.height;
    candidate.u1 = static_cast<float>(frame.x + frame.width) / page.width;
    candidate.v1 = static_cast<float>(frame.y + frame.height) / page.height;
    candidate.centerX = (static_cast<float>(frame.trimX) +
        static_cast<float>(frame.width) * 0.5f - frame.pivotX) * unitsPerPixel;
    if (mirrorX) candidate.centerX = -candidate.centerX;
    candidate.centerY = (frame.pivotY - static_cast<float>(frame.trimY) -
        static_cast<float>(frame.height) * 0.5f) * unitsPerPixel;
    candidate.width = frame.width * unitsPerPixel;
    candidate.height = frame.height * unitsPerPixel;
    if (!std::isfinite(candidate.centerX) ||
        !std::isfinite(candidate.centerY) ||
        !std::isfinite(candidate.width) ||
        !std::isfinite(candidate.height)) return false;
    out = candidate;
    return true;
}

bool spriteClipSocket2D(const SpriteClipFrame2D& frame,
                        std::string_view name, float unitsPerPixel,
                        float& x, float& y) noexcept {
    return spriteClipSocket2D(frame, name, unitsPerPixel, false, x, y);
}

bool spriteClipSocket2D(const SpriteClipFrame2D& frame,
                        std::string_view name, float unitsPerPixel,
                        bool mirrorX, float& x, float& y) noexcept {
    if (!std::isfinite(unitsPerPixel) || unitsPerPixel <= 0) return false;
    for (const auto& socket : frame.sockets) {
        if (socket.name != name) continue;
        const float candidateX = (socket.x - frame.pivotX) *
            unitsPerPixel * (mirrorX ? -1.0f : 1.0f);
        const float candidateY = (frame.pivotY - socket.y) * unitsPerPixel;
        if (!std::isfinite(candidateX) || !std::isfinite(candidateY))
            return false;
        x = candidateX;
        y = candidateY;
        return true;
    }
    return false;
}

bool SpriteClipPlayer2D::select(const SpriteClipSet2D& set,
                                std::string_view clipName) {
    if (_set != &set && !set.validate()) return false;
    const auto* selected = set.find(clipName);
    if (!selected) return false;
    std::vector<std::uint32_t> durations;
    std::vector<std::uint64_t> ends;
    durations.reserve(selected->frames.size());
    ends.reserve(selected->frames.size());
    std::uint64_t total = 0;
    for (const auto& frame : selected->frames) {
        durations.push_back(frame.durationMs);
        total += static_cast<std::uint64_t>(frame.durationMs) * 1000u;
        ends.push_back(total);
    }
    FrameTimeline2D nextTimeline;
    if (!nextTimeline.configure(durations, selected->loop)) return false;
    _timeline = std::move(nextTimeline);
    _endsUs = std::move(ends);
    _set = &set;
    _clip = selected;
    _elapsedUs = 0;
    _playing = true;
    _pendingInitialEntry = true;
    return true;
}

bool SpriteClipPlayer2D::selectLoopPhaseMatched(
    const SpriteClipSet2D& set, std::string_view clipName) {
    if (!_clip || !_clip->loop || !_timeline.durationUs() ||
        _set != &set) return false;
    const auto* target = set.find(clipName);
    if (!target || !target->loop) return false;
    if (target == _clip) return true;
    const std::uint64_t oldLocal = _elapsedUs % _timeline.durationUs();
    const std::uint64_t oldDuration = _timeline.durationUs();
    const bool wasPlaying = _playing;
    const bool wasPendingInitialEntry = _pendingInitialEntry;
    if (!select(set, clipName)) return false;
    _elapsedUs = oldLocal * _timeline.durationUs() / oldDuration;
    _playing = wasPlaying;
    _pendingInitialEntry = wasPendingInitialEntry && _elapsedUs == 0;
    return true;
}

void SpriteClipPlayer2D::clear() noexcept {
    _set = nullptr;
    _clip = nullptr;
    _endsUs.clear();
    _elapsedUs = 0;
    _pendingInitialEntry = false;
}

FrameSample2D SpriteClipPlayer2D::sample() const noexcept {
    return _clip ? _timeline.sample(_elapsedUs) : FrameSample2D{0, 0, true};
}

const SpriteClipFrame2D* SpriteClipPlayer2D::frame() const noexcept {
    if (!_clip) return nullptr;
    return &_clip->frames[sample().frame];
}

bool SpriteClipPlayer2D::snapshot(SpriteClipPlaybackSnapshot2D& out) const {
    if (!_clip) return false;
    SpriteClipPlaybackSnapshot2D candidate;
    candidate.clipName = _clip->name;
    candidate.timelineFingerprint = timelineFingerprint(*_clip);
    candidate.elapsedUs = _elapsedUs;
    candidate.playing = _playing;
    candidate.pendingInitialEntry = _pendingInitialEntry;
    out = std::move(candidate);
    return true;
}

bool SpriteClipPlayer2D::restore(
    const SpriteClipSet2D& set, const SpriteClipPlaybackSnapshot2D& state) {
    if (state.version != 1 || !validName(state.clipName) ||
        (state.pendingInitialEntry && state.elapsedUs != 0)) return false;
    SpriteClipPlayer2D candidate;
    if (!candidate.select(set, state.clipName) ||
        timelineFingerprint(*candidate._clip) != state.timelineFingerprint ||
        (!candidate._clip->loop &&
         state.elapsedUs > candidate._timeline.durationUs())) return false;
    candidate._elapsedUs = state.elapsedUs;
    candidate._playing = state.playing;
    candidate._pendingInitialEntry = state.pendingInitialEntry;
    *this = std::move(candidate);
    return true;
}

SpriteClipAdvance2D SpriteClipPlayer2D::advanceUs(
    std::uint64_t deltaUs, const CueVisitor& onCue) {
    SpriteClipAdvance2D result;
    if (!_clip) {
        result.sample = sample();
        return result;
    }
    auto emit = [&](std::uint32_t frameIndex, std::uint64_t cycle) {
        for (const auto& cue : _clip->frames[frameIndex].cues) {
            if (onCue) onCue(cue, frameIndex, cycle);
            ++result.cueCount;
        }
    };
    if (_pendingInitialEntry) {
        emit(0, 0);
        _pendingInitialEntry = false;
    }
    if (!_playing || deltaUs == 0) {
        result.sample = sample();
        return result;
    }
    const std::uint64_t oldTime = _elapsedUs;
    const std::uint64_t duration = _timeline.durationUs();
    const std::uint64_t target = _clip->loop
        ? saturatingAdd(oldTime, deltaUs)
        : std::min(duration, saturatingAdd(oldTime, deltaUs));
    auto old = _timeline.sample(oldTime);
    std::uint32_t index = old.frame;
    std::uint64_t cycle = old.cycle;
    std::uint32_t entries = 0;
    while (true) {
        const std::uint64_t cycleBase = cycle * duration;
        if (_endsUs[index] >
            (std::numeric_limits<std::uint64_t>::max)() - cycleBase) break;
        const std::uint64_t boundary = cycleBase + _endsUs[index];
        if (boundary > target || (!_clip->loop && index + 1u == _clip->frames.size()))
            break;
        if (entries >= 4096) {
            result.cueOverflow = true;
            break;
        }
        ++entries;
        if (++index == _clip->frames.size()) {
            index = 0;
            ++cycle;
        }
        emit(index, cycle);
    }
    _elapsedUs = target;
    result.sample = sample();
    return result;
}

} // namespace ayt::ay2d
