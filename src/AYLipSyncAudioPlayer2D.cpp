#include <AY2D/LipSyncAudioPlayer2D.h>
#include <AYAudio/AudioSubSystem.h>
#include <AYCrypto.h>
#include <AYResource/Loader/AudioLoader.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace ayt::ay2d {
namespace {
std::vector<float> waveform(const resource::Audio& audio) {
    const auto frames = audio.getSampleCount();
    constexpr std::uint64_t bucketCount = 256;
    std::vector<float> peaks(bucketCount, 0);
    for (std::uint64_t frame = 0; frame < frames; ++frame) {
        const auto bucket = frame * bucketCount / frames;
        const auto start = frame * audio.getChannels();
        for (std::uint32_t channel = 0; channel < audio.getChannels(); ++channel) {
            std::int16_t sample;
            std::memcpy(&sample, audio.getData() + (start + channel) * 2, sizeof(sample));
            peaks[bucket] = std::max(peaks[bucket], std::abs(static_cast<float>(sample)) / 32768.0f);
        }
    }
    return peaks;
}

std::uint64_t positionFrames(std::uint64_t microseconds, std::uint32_t rate) {
    return microseconds / 1000000 * rate + microseconds % 1000000 * rate / 1000000;
}
} // namespace

LipSyncAudioPlayer2D::~LipSyncAudioPlayer2D() { release(); }

bool LipSyncAudioPlayer2D::load(const std::filesystem::path& manifest, const LipSyncTrack2D& track,
    std::string* error) {
    const auto fail = [&](std::string_view reason) {
        if (error) *error = reason;
        return false;
    };
    const auto& expected = track.audio();
    const auto path = resolveLipSyncAsset2D(manifest, expected.path);
    if (path.empty()) return fail("The bundled WAV is missing");
    const auto utf8 = path.u8string();
    resource::AudioLoader loader;
    auto candidate = std::dynamic_pointer_cast<resource::Audio>(
        loader.load(std::string(utf8.begin(), utf8.end())));
    if (!candidate || candidate->getBitsPerSample() != 16 ||
        candidate->getSampleRate() != expected.sampleRate || candidate->getChannels() != expected.channels ||
        candidate->getSampleCount() != expected.sourceFrameCount ||
        candidate->getDataSize() != expected.sourceFrameCount * expected.channels * 2)
        return fail("Bundled WAV layout or length does not match the lip track");
    auto hash = crypto::createHash(crypto::HashAlgo::SHA256);
    if (!hash || hash->hashString(candidate->getData(), candidate->getDataSize()) != expected.pcmSha256)
        return fail("Bundled WAV PCM checksum does not match the lip track");
    auto peaks = waveform(*candidate);
    release();
    _audio = std::move(candidate);
    _peaks = std::move(peaks);
    _duration = track.durationUs();
    _position = 0;
    if (error) error->clear();
    return true;
}

audio::AudioEngine* LipSyncAudioPlayer2D::engine() const noexcept {
    if (!_subsystem || _subsystem != audio::AudioSubSystem::findRegistered() ||
        _generation != _subsystem->lifecycleSerial())
        return nullptr;
    return _subsystem->engine();
}

void LipSyncAudioPlayer2D::stopVoice() {
    if (auto* owner = engine(); owner && _voice) owner->stop(_voice);
    _voice = audio::InvalidVoice;
}

void LipSyncAudioPlayer2D::release() {
    stopVoice();
    if (auto* owner = engine(); owner && _clip) owner->releaseClip(_clip);
    _clip = audio::InvalidClipId;
    _subsystem = nullptr;
}

bool LipSyncAudioPlayer2D::play() {
    if (!_audio) return false;
    if (!engine()) {
        release();
        _subsystem = audio::AudioSubSystem::findRegistered();
        if (!_subsystem) return false;
        _generation = _subsystem->lifecycleSerial();
    }
    auto* owner = engine();
    if (!owner || !owner->isInitialized()) return false;
    if (!_clip) {
        if (positionFrames(_duration, owner->outputSampleRate()) >= std::numeric_limits<std::uint32_t>::max())
            return false;
        _clip = _subsystem->registerClipFromResource(_audio.get());
        if (!_clip) return false;
    }
    if (_voice) return true;
    if (_position >= _duration) _position = 0;
    _voice = owner->play(_clip, audio::AudioBus::Voice);
    if (!_voice) return false;
    if (_position && !owner->setVoicePositionFrames(_voice, positionFrames(_position, owner->outputSampleRate()))) {
        stopVoice();
        return false;
    }
    return true;
}

void LipSyncAudioPlayer2D::pause() {
    tick();
    stopVoice();
}

void LipSyncAudioPlayer2D::stop() {
    stopVoice();
    _position = 0;
}

void LipSyncAudioPlayer2D::seek(std::uint64_t timeUs) {
    _position = std::min(timeUs, _duration);
    if (!_voice) return;
    if (auto* owner = engine(); owner && _position < _duration &&
        owner->setVoicePositionFrames(_voice, positionFrames(_position, owner->outputSampleRate())))
        return;
    stopVoice();
}

void LipSyncAudioPlayer2D::tick() {
    if (!_voice) return;
    auto* owner = engine();
    if (!owner) {
        release();
        return;
    }
    audio::VoiceRuntime state;
    if (!owner->voiceState(_voice, state) || !state.playing) {
        _voice = audio::InvalidVoice;
        _position = _duration;
        return;
    }
    const auto rate = owner->outputSampleRate();
    if (!rate) return;
    _position = std::min(_duration, state.positionFrames / rate * 1000000 +
        state.positionFrames % rate * 1000000 / rate);
}

} // namespace ayt::ay2d
