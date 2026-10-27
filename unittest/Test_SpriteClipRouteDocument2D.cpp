#include <AY2DEditor/SpriteClipRouteDocument2D.h>
#include <AYTest.h>

#include <string>
#include <vector>

using namespace ayt::ay2d;

namespace {
SpriteClipSet2D clips() {
    SpriteClipSet2D set;
    set.pages.push_back({"textures/actor.png", 4, 4});
    SpriteClipFrame2D frame;
    frame.width = frame.height = 4;
    frame.canvasWidth = frame.canvasHeight = 4;
    frame.durationMs = 100;
    set.clips.push_back({"idle", true, {frame}});
    set.clips.push_back({"walk", true, {frame}});
    return set;
}
}

TEST_SUITE(SpriteClipRouteDocument2DTests)

TEST_CASE(route_document_round_trips_with_stable_order_and_mirror) {
    const auto set = clips();
    CHECK(set.validate());
    const std::vector<SpriteClipRoute2D> routes{
        {"move", SpriteFacing2D::West, "walk", true},
        {"idle", SpriteFacing2D::Any, "idle", false},
        {"move", SpriteFacing2D::East, "walk", false}};
    std::string json;
    std::string error;
    CHECK(editor::encodeSpriteClipRouteDocument2D(routes, set, json, &error));
    CHECK(error.empty());
    CHECK(json.find("\"idle\"") < json.find("\"move\""));
    SpriteClipMap2D decoded;
    CHECK(editor::decodeSpriteClipRouteDocument2D(json, set, decoded, &error));
    CHECK(decoded.size() == 3);
    SpriteClipChoice2D choice;
    CHECK(decoded.resolve("move", SpriteFacing2D::West, choice));
    CHECK(choice.clipName == "walk");
    CHECK(choice.mirrorX);
    CHECK(decoded.resolve("idle", SpriteFacing2D::North, choice));
    CHECK(choice.clipName == "idle");
}

TEST_CASE(invalid_route_document_preserves_existing_map) {
    const auto set = clips();
    SpriteClipMap2D live;
    CHECK(live.configure(set, {{"idle", SpriteFacing2D::Any, "idle", false}}));
    const auto testInvalid = [&](const std::string& json) {
        std::string error;
        CHECK_FALSE(editor::decodeSpriteClipRouteDocument2D(json, set, live, &error));
        CHECK_FALSE(error.empty());
        SpriteClipChoice2D choice;
        CHECK(live.resolve("idle", SpriteFacing2D::South, choice));
        CHECK(choice.clipName == "idle");
        CHECK(live.size() == 1);
    };
    testInvalid(R"({"format":"AliyatSpriteClipRoutes2D","version":1,"routes":[{"action":"move","facing":"east","clip":"missing","mirrorX":false}]})");
    testInvalid(R"({"format":"AliyatSpriteClipRoutes2D","version":1,"routes":[{"action":"move","facing":"left","clip":"walk","mirrorX":false}]})");
    testInvalid(R"({"format":"AliyatSpriteClipRoutes2D","version":1,"routes":[{"action":"move","facing":"east","clip":"walk","mirrorX":false},{"action":"move","facing":"east","clip":"walk","mirrorX":true}]})");
    testInvalid(R"({"format":"AliyatSpriteClipRoutes2D","version":1,"routes":[{"action":"move","facing":"east","clip":"walk","mirrorX":false,"extra":1}]})");
    testInvalid(R"({"format":"AliyatSpriteClipRoutes2D","version":2,"routes":[]})");
    testInvalid(std::string(256u * 1024u + 1u, 'x'));

    std::string encoded = "unchanged";
    std::string error;
    CHECK_FALSE(editor::encodeSpriteClipRouteDocument2D(
        {{"move", SpriteFacing2D::East, "missing", false}},
        set, encoded, &error));
    CHECK(encoded == "unchanged");
}

TEST_CASE(bound_route_document_preserves_dependency_and_rejects_unsafe_paths) {
    const auto set = clips();
    const std::vector<SpriteClipRoute2D> routes{
        {"idle", SpriteFacing2D::Any, "idle", false}};
    std::string json;
    std::string error;
    CHECK(editor::encodeBoundSpriteClipRouteDocument2D(
        routes, set, "actors/hero.spc", json, &error));
    editor::SpriteClipRouteDocumentData2D data;
    CHECK(editor::parseSpriteClipRouteDocument2D(json, data, &error));
    CHECK(data.clipDocument == "actors/hero.spc");
    CHECK(data.routes.size() == 1);
    SpriteClipMap2D map;
    CHECK(editor::decodeSpriteClipRouteDocument2D(json, set, map, &error));
    const auto retained = data.clipDocument;
    for (const std::string path : {"../hero.spc", "/hero.spc",
                                   "actors\\hero.spc", "actors//hero.spc",
                                   "actors/hero.png"}) {
        std::string invalid = json;
        invalid.replace(invalid.find("actors/hero.spc"),
                        std::string("actors/hero.spc").size(), path);
        CHECK_FALSE(editor::parseSpriteClipRouteDocument2D(
            invalid, data, &error));
        CHECK(data.clipDocument == retained);
    }
    std::string old = "unchanged";
    CHECK_FALSE(editor::encodeBoundSpriteClipRouteDocument2D(
        routes, set, "../hero.spc", old, &error));
    CHECK(old == "unchanged");
}

TEST_SUITE_END
