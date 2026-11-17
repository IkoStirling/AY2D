#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d {

struct LipSyncMouth2D {
    std::string id, path;
    std::array<int, 2> pivot{};
};

struct LipSyncInterval2D {
    std::uint64_t startUs = 0, endUs = 0;
    std::uint32_t mouth = 0;
};

struct LipSyncAudio2D {
    std::string path, pcmSha256;
    std::uint64_t sourceStartFrame = 0, sourceFrameCount = 0;
    std::uint32_t sampleRate = 0, channels = 0;
};

/// Owned, clip-local mouth track decoded from the v1 exchange manifest.
/// Sampling is renderer-independent, exact at microsecond boundaries and
/// returns the default mouth outside the audio range. No playback state.
class LipSyncTrack2D {
public:
    /// Return null for an unconfigured track. Negative time samples the default.
    [[nodiscard]] const LipSyncMouth2D* sample(std::int64_t timeUs) const noexcept;
    /// Sample a cue placed at startSeconds in any presentation clock.
    [[nodiscard]] const LipSyncMouth2D* sampleAt(double positionSeconds,
        double startSeconds = 0) const noexcept;
    /// Assign one mouth to [startUs, endUs), splitting existing intervals.
    /// Invalid edits leave the track unchanged.
    bool assign(std::uint64_t startUs, std::uint64_t endUs, std::uint32_t mouth);

    const std::vector<LipSyncMouth2D>& mouths() const noexcept { return _mouths; }
    const std::vector<LipSyncInterval2D>& intervals() const noexcept { return _intervals; }
    const LipSyncAudio2D& audio() const noexcept { return _audio; }
    std::uint64_t durationUs() const noexcept { return _durationUs; }
    const std::array<int, 2>& canvas() const noexcept { return _canvas; }
    const std::array<int, 2>& anchor() const noexcept { return _anchor; }
private:
    friend bool decodeLipSyncTrack2D(std::string_view, LipSyncTrack2D&, std::string*);
    friend std::string encodeLipSyncTrack2D(const LipSyncTrack2D&);
    LipSyncAudio2D _audio;
    std::uint64_t _durationUs = 0, _frameCount = 0;
    std::array<std::uint32_t, 2> _fps{};
    std::array<int, 2> _canvas{}, _anchor{};
    std::uint32_t _rest = 0;
    std::vector<LipSyncMouth2D> _mouths;
    std::vector<LipSyncInterval2D> _intervals;
};

/// Decode bounded v1 exchange JSON. On failure, preserve output.
bool decodeLipSyncTrack2D(std::string_view text, LipSyncTrack2D& output,
    std::string* error = nullptr);
/// Load a v1 manifest and verify that its WAV and PNG paths resolve inside the bundle.
bool loadLipSyncTrack2D(const std::filesystem::path& manifest, LipSyncTrack2D& output,
    std::string* error = nullptr);
/// Resolve a validated bundle-relative path. Reject dangling and escaping paths.
std::filesystem::path resolveLipSyncAsset2D(const std::filesystem::path& manifest,
    std::string_view relativePath);
/// Encode the current v1 track without generated PNG sequence or MP4 references.
/// Save beside the source manifest to keep the same relative asset closure.
std::string encodeLipSyncTrack2D(const LipSyncTrack2D& track);

} // namespace ayt::ay2d
