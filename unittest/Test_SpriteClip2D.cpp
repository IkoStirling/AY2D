#include <AY2D/SpriteClip2D.h>
#include <AY2D/SpriteClipMap2D.h>
#include <AY2D/SpriteClipSequence2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>

#include <AYTest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using ayt::ay2d::SpriteClip2D;
using ayt::ay2d::SpriteClipFrame2D;
using ayt::ay2d::SpriteClipPage2D;
using ayt::ay2d::SpriteClipPlayer2D;
using ayt::ay2d::SpriteClipPlaybackSnapshot2D;
using ayt::ay2d::SpriteClipPose2D;
using ayt::ay2d::SpriteClipSet2D;
using ayt::ay2d::SpriteClipSequence2D;
using ayt::ay2d::SpriteClipSequenceCue2D;
using ayt::ay2d::SpriteClipSequenceSnapshot2D;

namespace {
SpriteClipSet2D fixture() {
    SpriteClipSet2D set;
    set.pages.push_back(SpriteClipPage2D{"textures/actor.png", 32, 32});
    SpriteClipFrame2D first;
    first.page = 0;
    first.x = 0; first.y = 0; first.width = 10; first.height = 10;
    first.canvasWidth = 10; first.canvasHeight = 10;
    first.pivotX = 5; first.pivotY = 9;
    first.durationMs = 100;
    first.cues = {"start"};
    first.sockets = {{"hand", 7, 4}};
    SpriteClipFrame2D second = first;
    second.x = 10; second.y = 0;
    second.width = 6; second.height = 6;
    second.trimX = 2; second.trimY = 3;
    second.durationMs = 200;
    second.cues = {"step"};
    set.clips.push_back(SpriteClip2D{"walk/south", true, {first, second}});
    return set;
}
} // namespace

TEST_SUITE(AY2DSpriteClip)

TEST_CASE(validated_trimmed_frame_keeps_one_logical_anchor) {
    const auto set = fixture();
    CHECK(set.validate());
    SpriteClipPose2D first, second;
    CHECK(ayt::ay2d::spriteClipPose2D(set, set.clips[0].frames[0], 1.0f, first));
    CHECK(ayt::ay2d::spriteClipPose2D(set, set.clips[0].frames[1], 1.0f, second));
    CHECK_FLOAT_EQ(first.centerX, 0.0f, 1e-6f);
    CHECK_FLOAT_EQ(first.centerY, 4.0f, 1e-6f);
    CHECK_FLOAT_EQ(second.centerX, 0.0f, 1e-6f);
    CHECK_FLOAT_EQ(second.centerY, 3.0f, 1e-6f);
    CHECK_FLOAT_EQ(second.width, 6.0f, 1e-6f);
    CHECK_FLOAT_EQ(second.u0, 10.0f / 32.0f, 1e-6f);
    float x = 0, y = 0;
    CHECK(ayt::ay2d::spriteClipSocket2D(set.clips[0].frames[1],
                                         "hand", 1.0f, x, y));
    CHECK_FLOAT_EQ(x, 2.0f, 1e-6f);
    CHECK_FLOAT_EQ(y, 5.0f, 1e-6f);
}

TEST_CASE(art_variants_keep_timeline_and_named_sockets_while_geometry_changes) {
    const auto original = fixture();
    auto variant = original;
    variant.pages[0] = {"skins/blue.png", 64, 64};
    for (auto& frame : variant.clips[0].frames) {
        frame.x *= 2; frame.y *= 2;
        frame.width *= 2; frame.height *= 2;
        frame.canvasWidth *= 2; frame.canvasHeight *= 2;
        frame.trimX *= 2; frame.trimY *= 2;
        frame.pivotX *= 2; frame.pivotY *= 2;
        frame.sockets[0].x *= 2; frame.sockets[0].y *= 2;
    }
    std::string error;
    CHECK(ayt::ay2d::spriteClipArtSwapCompatible2D(original, variant, &error));
    CHECK(error.empty());
    SpriteClipPlayer2D player;
    CHECK(player.select(original, "walk/south"));
    CHECK(player.advanceUs(150000).sample.frame == 1);
    SpriteClipPlaybackSnapshot2D snapshot;
    CHECK(player.snapshot(snapshot));
    CHECK(player.restore(variant, snapshot));
    CHECK(player.sample().frame == 1);
    CHECK(player.elapsedUs() == 150000);

    variant.clips[0].frames[1].durationMs++;
    CHECK_FALSE(ayt::ay2d::spriteClipArtSwapCompatible2D(original, variant, &error));
    CHECK(error.find("timing") != std::string::npos);
    variant.clips[0].frames[1].durationMs--;
    variant.clips[0].frames[0].sockets[0].name = "weapon";
    CHECK_FALSE(ayt::ay2d::spriteClipArtSwapCompatible2D(original, variant, &error));
    CHECK(error.find("socket") != std::string::npos);
    variant.clips[0].frames[0].sockets[0].name = "hand";
    variant.clips[0].name = "run/south";
    CHECK_FALSE(ayt::ay2d::spriteClipArtSwapCompatible2D(original, variant, &error));
    CHECK(error.find("missing clip") != std::string::npos);
}

TEST_CASE(mirroring_uses_logical_pivot_for_quad_and_sockets) {
    auto set = fixture();
    auto& frame = set.clips[0].frames[1];
    frame.pivotX = 4;
    CHECK(set.validate());
    SpriteClipPose2D normal, mirrored;
    CHECK(ayt::ay2d::spriteClipPose2D(set, frame, 2.0f, normal));
    CHECK(ayt::ay2d::spriteClipPose2D(set, frame, 2.0f, true, mirrored));
    CHECK_FLOAT_EQ(normal.centerX, 2.0f, 1e-6f);
    CHECK_FLOAT_EQ(mirrored.centerX, -2.0f, 1e-6f);
    CHECK_FLOAT_EQ(mirrored.centerY, normal.centerY, 1e-6f);
    CHECK_FLOAT_EQ(mirrored.u0, normal.u0, 1e-6f);
    CHECK_FLOAT_EQ(mirrored.u1, normal.u1, 1e-6f);
    float x = 0, y = 0, mx = 0, my = 0;
    CHECK(ayt::ay2d::spriteClipSocket2D(frame, "hand", 2.0f, x, y));
    CHECK(ayt::ay2d::spriteClipSocket2D(frame, "hand", 2.0f,
                                        true, mx, my));
    CHECK_FLOAT_EQ(mx, -x, 1e-6f);
    CHECK_FLOAT_EQ(my, y, 1e-6f);
}

TEST_CASE(explicit_action_facing_routes_use_exact_then_any_and_commit_atomically) {
    auto set = fixture();
    set.clips.push_back({"idle/south", true, {set.clips[0].frames[0]}});
    ayt::ay2d::SpriteClipMap2D map;
    std::string error;
    CHECK(map.configure(set, {
        {"walk", ayt::ay2d::SpriteFacing2D::West, "walk/south", true},
        {"idle", ayt::ay2d::SpriteFacing2D::Any, "idle/south", false},
        {"walk", ayt::ay2d::SpriteFacing2D::East, "walk/south", false},
    }, &error));
    CHECK(error.empty());
    CHECK(map.size() == 3);
    ayt::ay2d::SpriteClipMap2D reordered;
    CHECK(reordered.configure(set, {
        {"idle", ayt::ay2d::SpriteFacing2D::Any, "idle/south", false},
        {"walk", ayt::ay2d::SpriteFacing2D::East, "walk/south", false},
        {"walk", ayt::ay2d::SpriteFacing2D::West, "walk/south", true},
    }));
    CHECK(map.sameRoutes(reordered));
    CHECK(reordered.sameRoutes(map));
    CHECK(reordered.configure(set, {
        {"idle", ayt::ay2d::SpriteFacing2D::Any, "idle/south", false},
        {"walk", ayt::ay2d::SpriteFacing2D::East, "walk/south", false},
        {"walk", ayt::ay2d::SpriteFacing2D::West, "walk/south", false},
    }));
    CHECK_FALSE(map.sameRoutes(reordered));
    ayt::ay2d::SpriteClipChoice2D choice;
    CHECK(map.resolve("walk", ayt::ay2d::SpriteFacing2D::West, choice));
    CHECK(choice.clipName == "walk/south");
    CHECK(choice.mirrorX);
    CHECK(map.resolve("idle", ayt::ay2d::SpriteFacing2D::North, choice));
    CHECK(choice.clipName == "idle/south");
    CHECK_FALSE(choice.mirrorX);
    CHECK_FALSE(map.resolve("walk", ayt::ay2d::SpriteFacing2D::North, choice));
    CHECK(choice.clipName == "idle/south");
    CHECK_FALSE(map.configure(set, {
        {"walk", ayt::ay2d::SpriteFacing2D::East, "walk/south", false},
        {"walk", ayt::ay2d::SpriteFacing2D::East, "walk/south", true},
    }, &error));
    CHECK(map.size() == 3);
    CHECK(map.resolve("walk", ayt::ay2d::SpriteFacing2D::West, choice));
    CHECK(choice.mirrorX);
    CHECK_FALSE(map.configure(set, {
        {"missing", ayt::ay2d::SpriteFacing2D::Any, "unknown", false},
    }));
    CHECK(map.size() == 3);
}

TEST_CASE(variable_duration_loop_emits_initial_and_crossed_cues) {
    const auto set = fixture();
    SpriteClipPlayer2D player;
    CHECK(player.select(set, "walk/south"));
    std::vector<std::string> cues;
    auto visit = [&](std::string_view name, std::uint32_t, std::uint64_t cycle) {
        cues.push_back(std::string(name) + ":" + std::to_string(cycle));
    };
    auto result = player.advanceUs(0, visit);
    CHECK(result.sample.frame == 0);
    CHECK(result.cueCount == 1);
    result = player.advanceUs(100000, visit);
    CHECK(result.sample.frame == 1);
    result = player.advanceUs(500000, visit);
    CHECK(result.sample.frame == 0);
    CHECK(result.sample.cycle == 2);
    CHECK(cues == std::vector<std::string>({"start:0", "step:0",
        "start:1", "step:1", "start:2"}));
    CHECK_FALSE(result.cueOverflow);
}

TEST_CASE(loop_direction_switch_preserves_phase_pause_and_cue_boundary) {
    auto set = fixture();
    auto variant = set.clips.front();
    variant.name = "walk/north";
    variant.frames[0].durationMs = 50;
    variant.frames[1].durationMs = 100;
    variant.frames[0].cues = {"north-start"};
    variant.frames[1].cues = {"north-step"};
    set.clips.push_back(std::move(variant));
    auto once = set.clips.front();
    once.name = "walk/once";
    once.loop = false;
    set.clips.push_back(std::move(once));
    CHECK(set.validate());
    SpriteClipPlayer2D player;
    CHECK_FALSE(player.selectLoopPhaseMatched(set, "walk/north"));
    CHECK(player.select(set, "walk/south"));
    CHECK(player.advanceUs(150000).sample.frame == 1);
    player.setPlaying(false);
    CHECK(player.selectLoopPhaseMatched(set, "walk/north"));
    CHECK(player.elapsedUs() == 75000);
    CHECK(player.sample().frame == 1);
    CHECK_FALSE(player.playing());
    std::vector<std::string> cues;
    auto visit = [&](std::string_view name, std::uint32_t,
                     std::uint64_t cycle) {
        cues.push_back(std::string(name) + ":" + std::to_string(cycle));
    };
    CHECK(player.advanceUs(0, visit).cueCount == 0);
    player.setPlaying(true);
    CHECK(player.advanceUs(75000, visit).sample.frame == 0);
    CHECK(cues == std::vector<std::string>({"north-start:1"}));
    CHECK(player.selectLoopPhaseMatched(set, "walk/north"));
    CHECK(player.elapsedUs() == 150000);
    CHECK_FALSE(player.selectLoopPhaseMatched(set, "walk/once"));
    CHECK(player.elapsedUs() == 150000);
}

TEST_CASE(pause_once_and_failed_switch_preserve_state) {
    auto set = fixture();
    set.clips[0].loop = false;
    SpriteClipPlayer2D player;
    CHECK(player.select(set, "walk/south"));
    player.setPlaying(false);
    CHECK(player.advanceUs(500000).sample.frame == 0);
    CHECK(player.elapsedUs() == 0);
    player.setPlaying(true);
    auto result = player.advanceUs(500000);
    CHECK(result.sample.frame == 1);
    CHECK(result.sample.finished);
    CHECK(player.elapsedUs() == 300000);
    CHECK_FALSE(player.select(set, "missing"));
    CHECK(player.elapsedUs() == 300000);
    CHECK(player.frame() == &set.clips[0].frames[1]);
}

TEST_CASE(playback_snapshot_restores_clock_without_repeating_cues) {
    auto set = fixture();
    SpriteClipPlayer2D original;
    SpriteClipPlaybackSnapshot2D state;
    state.clipName = "sentinel";
    CHECK_FALSE(original.snapshot(state));
    CHECK(state.clipName == "sentinel");
    CHECK(original.select(set, "walk/south"));
    CHECK(original.snapshot(state));
    SpriteClipPlayer2D restored;
    CHECK(restored.restore(set, state));
    CHECK(restored.advanceUs(0).cueCount == 1);
    CHECK(restored.advanceUs(0).cueCount == 0);

    CHECK(original.advanceUs(150000).sample.frame == 1);
    original.setPlaying(false);
    CHECK(original.snapshot(state));
    CHECK(restored.restore(set, state));
    CHECK(restored.elapsedUs() == 150000);
    CHECK(restored.sample().frame == 1);
    CHECK_FALSE(restored.playing());
    CHECK(restored.advanceUs(100000).cueCount == 0);
    CHECK(restored.elapsedUs() == 150000);
    restored.setPlaying(true);
    CHECK(restored.advanceUs(150000).sample.cycle == 1);
    CHECK(restored.elapsedUs() == 300000);

    auto changedTiming = set;
    changedTiming.clips[0].frames[1].durationMs = 201;
    CHECK_FALSE(restored.restore(changedTiming, state));
    CHECK(restored.elapsedUs() == 300000);
    auto changedCue = set;
    changedCue.clips[0].frames[1].cues = {"different"};
    CHECK_FALSE(restored.restore(changedCue, state));
    CHECK(restored.clip() == &set.clips[0]);
    auto changedArt = set;
    changedArt.pages[0].texturePath = "textures/repainted.png";
    SpriteClipPlayer2D repainted;
    CHECK(repainted.restore(changedArt, state));
    CHECK(repainted.elapsedUs() == 150000);
    CHECK(repainted.frame() == &changedArt.clips[0].frames[1]);
    state.version = 2;
    CHECK_FALSE(repainted.restore(set, state));
    CHECK(repainted.elapsedUs() == 150000);
}

TEST_CASE(one_shot_sequence_returns_to_latest_loop_with_remaining_time) {
    auto set = fixture();
    auto oneShot = set.clips.front();
    oneShot.name = "pickup";
    oneShot.loop = false;
    oneShot.frames[0].durationMs = 100;
    oneShot.frames[1].durationMs = 100;
    oneShot.frames[0].cues = {"reach"};
    oneShot.frames[1].cues = {"hold"};
    set.clips.push_back(oneShot);
    auto idle = set.clips.front();
    idle.name = "idle/north";
    set.clips.push_back(idle);
    CHECK(set.validate());
    SpriteClipSequence2D sequence;
    CHECK_FALSE(sequence.playOnce("pickup"));
    CHECK(sequence.setBase(set, "walk/south"));
    CHECK_FALSE(sequence.setBase(set, "pickup"));
    CHECK(sequence.playOnce("pickup", true));
    CHECK(sequence.oneShotActive());
    CHECK(sequence.mirrorX());
    CHECK_FALSE(sequence.playOnce("pickup"));
    CHECK_FALSE(sequence.playOnce("walk/south", false, true));
    CHECK(sequence.player().clip()->name == "pickup");
    std::vector<std::string> cues;
    auto visit = [&](std::string_view name, std::uint32_t,
                     std::uint64_t cycle) {
        cues.push_back(std::string(name) + ":" + std::to_string(cycle));
    };
    const auto returned = sequence.advanceUs(350000, visit);
    CHECK(returned.returnedToBase);
    CHECK_FALSE(sequence.oneShotActive());
    CHECK_FALSE(sequence.mirrorX());
    CHECK(sequence.player().clip()->name == "walk/south");
    CHECK(sequence.player().elapsedUs() == 150000);
    CHECK(cues == std::vector<std::string>({"reach:0", "hold:0",
                                            "start:0", "step:0"}));

    CHECK(sequence.playOnce("pickup"));
    CHECK(sequence.setBase(set, "idle/north", true));
    sequence.setPlaying(false);
    CHECK_FALSE(sequence.advanceUs(500000).returnedToBase);
    CHECK(sequence.oneShotActive());
    sequence.setPlaying(true);
    CHECK(sequence.advanceUs(200000).returnedToBase);
    CHECK(sequence.player().clip()->name == "idle/north");
    CHECK(sequence.mirrorX());
    CHECK(sequence.baseClipName() == "idle/north");
}

TEST_CASE(sequence_snapshot_restores_mid_one_shot_and_return_route) {
    auto set = fixture();
    auto oneShot = set.clips.front();
    oneShot.name = "pickup";
    oneShot.loop = false;
    oneShot.frames[0].durationMs = 100;
    oneShot.frames[1].durationMs = 100;
    set.clips.push_back(oneShot);
    auto idle = set.clips.front();
    idle.name = "idle/north";
    set.clips.push_back(idle);
    SpriteClipSequence2D original;
    SpriteClipSequenceSnapshot2D state;
    state.baseClipName = "sentinel";
    CHECK_FALSE(original.snapshot(state));
    CHECK(state.baseClipName == "sentinel");
    CHECK(original.setBase(set, "walk/south"));
    CHECK(original.playOnce("pickup"));
    CHECK(original.advanceUs(100000).playback.sample.frame == 1);
    CHECK(original.setBase(set, "idle/north", true));
    CHECK(original.snapshot(state));
    SpriteClipSequence2D restored;
    CHECK(restored.restore(set, state));
    CHECK(restored.oneShotActive());
    CHECK(restored.baseClipName() == "idle/north");
    CHECK(restored.player().elapsedUs() == 100000);
    std::vector<std::string> cues;
    auto visit = [&](std::string_view name, std::uint32_t,
                     std::uint64_t) { cues.emplace_back(name); };
    CHECK(restored.advanceUs(100000, visit).returnedToBase);
    CHECK(cues == std::vector<std::string>({"start"}));
    CHECK(restored.player().clip()->name == "idle/north");
    CHECK(restored.mirrorX());

    auto changedBase = set;
    changedBase.clips[2].frames[0].durationMs = 101;
    CHECK_FALSE(restored.restore(changedBase, state));
    CHECK(restored.player().clip()->name == "idle/north");
    auto invalid = state;
    invalid.oneShotActive = false;
    CHECK_FALSE(restored.restore(set, invalid));
    CHECK(restored.player().clip()->name == "idle/north");
    auto changedArt = set;
    changedArt.pages[0].texturePath = "textures/new-art.png";
    SpriteClipSequence2D repainted;
    CHECK(repainted.restore(changedArt, state));
    CHECK(repainted.player().clip()->name == "pickup");
}

TEST_CASE(sequence_queues_one_followup_before_returning_to_latest_base) {
    auto set = fixture();
    auto pickup = set.clips.front();
    pickup.name = "pickup";
    pickup.loop = false;
    pickup.frames[0].durationMs = 100;
    pickup.frames[1].durationMs = 100;
    pickup.frames[0].cues = {"reach"};
    pickup.frames[1].cues = {"hold"};
    set.clips.push_back(pickup);
    auto turn = pickup;
    turn.name = "turn";
    turn.frames[0].cues = {"turn-start"};
    turn.frames[1].cues = {"turn-end"};
    set.clips.push_back(turn);
    CHECK(set.validate());
    SpriteClipSequence2D sequence;
    CHECK(sequence.setBase(set, "walk/south"));
    CHECK_FALSE(sequence.queueOnce("turn"));
    CHECK(sequence.playOnce("pickup"));
    CHECK(sequence.queueOnce("turn", true));
    CHECK_FALSE(sequence.queueOnce("pickup"));
    CHECK(sequence.queuedClipName() == "turn");
    std::vector<std::string> cues;
    auto visit = [&](const SpriteClipSequenceCue2D& cue) {
        cues.push_back(std::string(cue.clipName) + ":" +
                       std::string(cue.cueName) + ":" +
                       std::to_string(cue.frameIndex) + ":" +
                       (cue.mirrorX ? "mirror" : "normal"));
    };
    const auto result = sequence.advanceTaggedUs(450000, visit);
    CHECK(result.startedQueuedOneShot);
    CHECK(result.returnedToBase);
    CHECK(result.playback.cueCount == 5);
    CHECK(sequence.queuedClipName().empty());
    CHECK_FALSE(sequence.oneShotActive());
    CHECK(sequence.player().clip()->name == "walk/south");
    CHECK(sequence.player().elapsedUs() == 50000);
    CHECK(cues == std::vector<std::string>({
        "pickup:reach:0:normal", "pickup:hold:1:normal",
        "turn:turn-start:0:mirror", "turn:turn-end:1:mirror",
        "walk/south:start:0:normal"}));

    CHECK(sequence.playOnce("pickup"));
    CHECK(sequence.queueOnce("turn"));
    CHECK(sequence.playOnce("turn", true, true));
    CHECK(sequence.queuedClipName().empty());
}

TEST_CASE(sequence_snapshot_checks_queued_followup_timeline) {
    auto set = fixture();
    auto once = set.clips.front();
    once.name = "pickup";
    once.loop = false;
    set.clips.push_back(once);
    once.name = "turn";
    set.clips.push_back(once);
    SpriteClipSequence2D sequence;
    CHECK(sequence.setBase(set, "walk/south"));
    CHECK(sequence.playOnce("pickup"));
    CHECK(sequence.queueOnce("turn", true));
    SpriteClipSequenceSnapshot2D state;
    CHECK(sequence.snapshot(state));
    CHECK(state.version == 2);
    CHECK(state.queuedClipName == "turn");
    SpriteClipSequence2D restored;
    CHECK(restored.restore(set, state));
    CHECK(restored.queuedClipName() == "turn");
    CHECK(restored.advanceUs(300000).startedQueuedOneShot);
    CHECK(restored.player().clip()->name == "turn");
    CHECK(restored.mirrorX());
    auto repaintedArt = set;
    repaintedArt.pages[0].texturePath = "textures/repainted.png";
    CHECK(ayt::ay2d::spriteClipArtSwapCompatible2D(set, repaintedArt));
    SpriteClipSequence2D repainted;
    CHECK(repainted.restore(repaintedArt, state));
    CHECK(repainted.queuedClipName() == "turn");
    CHECK(repainted.advanceUs(300000).startedQueuedOneShot);
    CHECK(repainted.player().clip()->name == "turn");
    CHECK(repainted.mirrorX());
    CHECK(repainted.advanceUs(300000).returnedToBase);
    CHECK(repainted.player().clip()->name == "walk/south");
    auto changed = set;
    changed.clips.back().frames[0].durationMs += 1;
    CHECK_FALSE(restored.restore(changed, state));
    CHECK(restored.queuedClipName().empty());
    CHECK(restored.player().clip()->name == "turn");
    auto old = state;
    old.version = 1;
    old.queuedClipName.clear();
    old.queuedTimelineFingerprint = 0;
    old.queuedMirrorX = false;
    CHECK(restored.restore(set, old));
    CHECK(restored.queuedClipName().empty());
}

TEST_CASE(invalid_data_and_json_failure_do_not_replace_live_set) {
    auto set = fixture();
    std::string encoded;
    CHECK(ayt::ay2d::editor::encodeSpriteClipDocument2D(set, encoded));
    SpriteClipSet2D loaded;
    CHECK(ayt::ay2d::editor::decodeSpriteClipDocument2D(encoded, loaded));
    CHECK(loaded.clips.size() == 1);
    CHECK(loaded.clips[0].frames[1].trimY == 3);
    CHECK(loaded.clips[0].frames[1].cues[0] == "step");
    CHECK_FALSE(ayt::ay2d::editor::decodeSpriteClipDocument2D(
        "{\"format\":\"AliyatSpriteClips2D\",\"version\":2}", loaded));
    CHECK(loaded.clips.size() == 1);
    auto negative = encoded;
    const auto page = negative.find("\"page\": 0");
    CHECK(page != std::string::npos);
    negative.replace(page, 9, "\"page\": -4294967296");
    CHECK_FALSE(ayt::ay2d::editor::decodeSpriteClipDocument2D(negative, loaded));
    CHECK(loaded.clips.size() == 1);
    set.pages[0].texturePath = "../escape.png";
    CHECK_FALSE(set.validate());
    set.pages[0].texturePath = "textures/";
    CHECK_FALSE(set.validate());
    set = fixture();
    set.clips[0].frames[1].trimX = 8;
    CHECK_FALSE(set.validate());
}

TEST_CASE(cue_budget_reports_long_update_overflow) {
    auto set = fixture();
    set.clips[0].frames[0].durationMs = 1;
    set.clips[0].frames[1].durationMs = 1;
    SpriteClipPlayer2D player;
    CHECK(player.select(set, "walk/south"));
    const auto result = player.advanceUs(10000000);
    CHECK(result.cueOverflow);
    CHECK(result.sample.frame == 0);
    CHECK(result.sample.cycle == 5000);
    const auto saturated = player.advanceUs((std::numeric_limits<std::uint64_t>::max)());
    CHECK(saturated.cueOverflow);
    CHECK(player.elapsedUs() == (std::numeric_limits<std::uint64_t>::max)());
    CHECK(player.advanceUs(1).cueCount == 0);
}

TEST_SUITE_END
