#pragma once

#include <AY2D/LipSyncTrack2D.h>
#include <AYAudio/AudioTypes.h>
#include <memory>

namespace ayt::audio { class AudioSubSystem; class AudioEngine; }
namespace ayt::resource { class Audio; }

namespace ayt::ay2d {

/// Preview transport driven by the registered AYAudio voice read head.
/// Owner-thread only. Owns its clip/voice and revokes handles on audio restart.
class LipSyncAudioPlayer2D {
public:
    LipSyncAudioPlayer2D() = default;
    ~LipSyncAudioPlayer2D();
    LipSyncAudioPlayer2D(const LipSyncAudioPlayer2D&) = delete;
    LipSyncAudioPlayer2D& operator=(const LipSyncAudioPlayer2D&) = delete;

    /// Decode the bundle's already-cropped WAV and verify its PCM checksum.
    /// Failure preserves the previous clip and playhead.
    bool load(const std::filesystem::path& manifest, const LipSyncTrack2D& track,
        std::string* error = nullptr);
    bool play();
    void pause();
    void stop();
    void seek(std::uint64_t timeUs);
    void tick();
    [[nodiscard]] bool playing() const noexcept { return _voice != audio::InvalidVoice; }
    [[nodiscard]] std::uint64_t positionUs() const noexcept { return _position; }
    const std::vector<float>& peaks() const noexcept { return _peaks; }
private:
    audio::AudioEngine* engine() const noexcept;
    void release();
    void stopVoice();

    std::shared_ptr<const resource::Audio> _audio;
    std::vector<float> _peaks;
    audio::AudioSubSystem* _subsystem = nullptr;
    std::uint64_t _generation = 0, _duration = 0, _position = 0;
    audio::AudioClipId _clip = audio::InvalidClipId;
    audio::VoiceHandle _voice = audio::InvalidVoice;
};

} // namespace ayt::ay2d
