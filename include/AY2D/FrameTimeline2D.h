#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {
struct FrameSample2D {
    std::uint32_t frame = 0;
    std::uint64_t cycle = 0;
    bool finished = false;
};
/// Renderer-independent variable-duration sequence sampler. Owns timing only;
/// the caller owns images, transitions and a monotonic microsecond clock. Pause
/// by freezing that clock. Once playback holds its final frame at/after duration.
class FrameTimeline2D {
public:
    /// Atomically replace 1..4096 durations (1..60000 ms each, total <=1 hour).
    /// Invalid input preserves the previous timeline. Allocation may throw.
    [[nodiscard]] bool configure(std::span<const std::uint32_t> milliseconds,bool loop) {
        if(milliseconds.empty()||milliseconds.size()>4096)return false;
        std::vector<std::uint64_t> ends;ends.reserve(milliseconds.size());std::uint64_t total=0;
        for(auto ms:milliseconds){if(ms<1||ms>60000)return false;total+=std::uint64_t(ms)*1000;if(total>3600000000ULL)return false;ends.push_back(total);}
        ends_.swap(ends);loop_=loop;return true;
    }
    [[nodiscard]] std::uint64_t durationUs()const noexcept{return ends_.empty()?0:ends_.back();}
    [[nodiscard]] FrameSample2D sample(std::uint64_t elapsedUs)const noexcept {
        if(ends_.empty())return {0,0,true};const auto duration=durationUs();
        if(!loop_&&elapsedUs>=duration)return {static_cast<std::uint32_t>(ends_.size()-1),0,true};
        const auto local=loop_?elapsedUs%duration:elapsedUs;
        return {static_cast<std::uint32_t>(std::upper_bound(ends_.begin(),ends_.end(),local)-ends_.begin()),loop_?elapsedUs/duration:0,false};
    }
private:std::vector<std::uint64_t> ends_;bool loop_=false;
};
}
