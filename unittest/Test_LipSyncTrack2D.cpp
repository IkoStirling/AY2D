#include <AY2D/LipSyncTrack2D.h>
#include <AYTest.h>
#ifdef AY_LIP_SYNC_TEST_AUDIO
#include <AY2D/LipSyncAudioPlayer2D.h>
#include <AYAudio/AudioSubSystem.h>
#endif
#ifdef AY_LIP_SYNC_TEST_SEQUENCE
#include <AY2D/SequenceLipSync2D.h>
#endif
#include <cmath>
#include <cstdlib>
#include <limits>

namespace {
using namespace ayt::ay2d;
constexpr std::string_view fixture = R"({
    "format":"AliyatLipSyncTrack","schemaVersion":1,"timeUnit":"us",
    "durationUs":1000000,"canvas":[640,360],"anchor":[320,180],
    "audio":{"path":"dialogue.wav","pcmSha256":"0000000000000000000000000000000000000000000000000000000000000000",
             "sampleRate":48000,"channels":1,"sourceStartFrame":280,"sourceFrameCount":48000},
    "fps":{"numerator":30000,"denominator":1001},"frameCount":30,
    "restMouthId":"X","mouths":{"X":{"path":"mouths/00.png","pivot":[23,10]},
                        "A":{"path":"mouths/01.png","pivot":[17,11]}},
    "media":{"pngPattern":"frames/frame_%08d.png"},
    "intervals":[{"startUs":0,"endUs":123,"mouthId":"X"},{"startUs":123,"endUs":1000000,"mouthId":"A"}]
})";

TEST_SUITE(LipSyncTrackTests)
TEST_CASE(ExactBoundariesAndRestOutside) {
    LipSyncTrack2D track;
    CHECK(track.sample(0) == nullptr);
    { const bool ready = decodeLipSyncTrack2D(fixture, track); CHECK(ready); if (!ready) return; }
    CHECK(track.sample(-1)->id == "X");
    CHECK(track.sample(122)->id == "X");
    CHECK(track.sample(123)->id == "A");
    CHECK(track.sample(999999)->id == "A");
    CHECK(track.sample(1000000)->id == "X");
    CHECK(track.sampleAt(2.000123, 2)->id == "A");
    CHECK(track.sampleAt(2.0001226, 2)->id == "X");
    const double lateBoundary = 7200.0 + 0.000123;
    CHECK(track.sampleAt(lateBoundary, 7200)->id == "A");
    CHECK(track.sampleAt(std::nextafter(lateBoundary, 0.0), 7200)->id == "X");
    CHECK(track.sampleAt(7201.0, 7200)->id == "X");
    CHECK(track.sampleAt(std::numeric_limits<double>::infinity())->id == "X");
}

TEST_CASE(InvalidInputPreservesTrack) {
    LipSyncTrack2D track;
    { const bool ready = decodeLipSyncTrack2D(fixture, track); CHECK(ready); if (!ready) return; }
    auto malformed = std::string(fixture);
    malformed.replace(malformed.find("mouths/00.png"), 13, "../other.png");
    CHECK(!decodeLipSyncTrack2D(malformed, track));
    malformed = std::string(fixture);
    malformed.replace(malformed.find("\"startUs\":123"), 13, "\"startUs\":124");
    CHECK(!decodeLipSyncTrack2D(malformed, track));
    CHECK(track.sample(123)->id == "A");
}

TEST_CASE(EditAndRoundTripKeepIndependentMedia) {
    LipSyncTrack2D track;
    { const bool ready = decodeLipSyncTrack2D(fixture, track); CHECK(ready); if (!ready) return; }
    { const bool ready = track.assign(200, 700, 1); CHECK(ready); if (!ready) return; }
    CHECK(track.intervals().size() == 4);
    CHECK(track.sample(199)->id == "A");
    CHECK(track.sample(200)->id == "X");
    CHECK(track.sample(700)->id == "A");
    CHECK(!track.assign(3, 1000001, 0));
    const auto text = encodeLipSyncTrack2D(track);
    CHECK(text.find("pngPattern") == text.npos);
    LipSyncTrack2D loaded;
    { const bool ready = decodeLipSyncTrack2D(text, loaded); CHECK(ready); if (!ready) return; }
    CHECK(loaded.sample(500)->id == "X");
    CHECK(loaded.audio().sourceStartFrame == 280);
}

#ifdef AY_LIP_SYNC_TEST_SEQUENCE
TEST_CASE(SequenceSeekUsesAbsoluteCueTime) {
    LipSyncTrack2D track;
    { const bool ready = decodeLipSyncTrack2D(fixture, track); CHECK(ready); if (!ready) return; }
    ayt::sequence::Sequence sequence;
    sequence.id = "dialogue";
    sequence.duration = 4;
    sequence.cameraCuts.push_back({"cut", "camera", 0, 0});
    sequence.bindings.push_back({"camera", "Camera"});
    sequence.textCues.push_back({"caption", "hello", {}, 1, 3});
    ayt::sequence::SequencePlayer player;
    player.bind(ayt::sequence::CompiledSequence::compile(sequence));
    ayt::sequence::PlaybackFrame output;
    { const bool ready = player.seek(2.1, output); CHECK(ready); if (!ready) return; }
    CHECK(sampleSequenceLipSync2D(track, player, 2)->id == "A");
    CHECK(sampleSequenceLipSync2D(track, player, 2.5)->id == "X");
    CHECK(output.evaluation.camera.has_value());
    CHECK(output.evaluation.textCues.size() == 1);
    { const bool ready = player.seek(1.5, output); CHECK(ready); if (!ready) return; }
    CHECK(sampleSequenceLipSync2D(track, player, 2)->id == "X");
}
#endif

TEST_CASE(RealExchangeBundle) {
    // Optional fixture supplied by the existing AYTool/Adobe export workflow.
    const auto* path = std::getenv("AY_LIP_SYNC_TEST_MANIFEST");
    if (!path) SKIP_TEST("AY_LIP_SYNC_TEST_MANIFEST not supplied");
    LipSyncTrack2D track;
    std::string error;
    const auto manifest = std::filesystem::u8path(path);
    { const bool ready = loadLipSyncTrack2D(manifest, track, &error); CHECK(ready); if (!ready) return; }
    CHECK(track.durationUs() > 0);
    CHECK(track.mouths().size() > 1);
    for (const auto& interval : track.intervals())
        CHECK(track.sample(static_cast<std::int64_t>(interval.startUs))->id == track.mouths()[interval.mouth].id);
#ifdef AY_LIP_SYNC_TEST_AUDIO
    ayt::audio::AudioSubSystem audio;
    { const bool ready = audio.initialize(); CHECK(ready); if (!ready) return; }
    LipSyncAudioPlayer2D preview;
    { const bool ready = preview.load(manifest, track, &error); CHECK(ready); if (!ready) return; }
    CHECK(!preview.peaks().empty());
    const auto cue = track.durationUs() / 3;
    preview.seek(cue);
    { const bool ready = preview.play(); CHECK(ready); if (!ready) return; }
    float samples[512]{};
    audio.update(0);
    audio.engine()->render(samples, 256);
    preview.tick();
    CHECK(preview.playing());
    CHECK(preview.positionUs() > cue + 1000);
    CHECK(preview.positionUs() < track.durationUs());
    preview.pause();
    CHECK(!preview.playing());
    const auto paused = preview.positionUs();
    audio.engine()->render(samples, 256);
    preview.tick();
    CHECK(preview.positionUs() == paused);
    preview.seek(track.durationUs() - 1000);
    const bool resumed = preview.play();
    CHECK(resumed);
    if (!resumed) return;
    audio.update(0);
    audio.engine()->render(samples, 256);
    preview.tick();
    CHECK(!preview.playing());
    CHECK(preview.positionUs() == track.durationUs());
    CHECK(track.sample(static_cast<std::int64_t>(preview.positionUs())) == track.sample(-1));
    preview.stop();
    CHECK(preview.positionUs() == 0);
    audio.shutdown();
    CHECK(!preview.play());
#endif
}
TEST_SUITE_END
} // namespace

int main(int argc, char** argv) { return ayt::test::runTests("AY2DLipSync", argc, argv); }
