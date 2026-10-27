#include <AY2D/SpritePixelScale2D.h>
#include <AYTest.h>

#include <limits>

using namespace ayt::ay2d;

TEST_SUITE(SpritePixelScale2DTests)

TEST_CASE(higher_resolution_halves_texel_footprint_at_fixed_world_height) {
    SpritePixelScale2D low, high;
    CHECK(evaluateSpritePixelScale2D(168, 128.0f, 320.0f, 720, low));
    CHECK(evaluateSpritePixelScale2D(336, 128.0f, 320.0f, 720, high));
    CHECK(low.worldUnitsPerSourcePixel > high.worldUnitsPerSourcePixel);
    CHECK(low.screenPixelsPerSourcePixel > 1.7f);
    CHECK(low.screenPixelsPerSourcePixel < 1.8f);
    CHECK(high.screenPixelsPerSourcePixel > 0.8f);
    CHECK(high.screenPixelsPerSourcePixel < 0.9f);
    CHECK_FALSE(low.minified);
    CHECK(high.minified);
    CHECK(low.projectedCanvasHeightPixels == high.projectedCanvasHeightPixels);
    CHECK(low.nearIntegerMagnification == 0);
}

TEST_CASE(integer_footprint_is_only_a_scale_measurement) {
    SpritePixelScale2D measured;
    CHECK(evaluateSpritePixelScale2D(192, 128.0f, 320.0f, 960, measured));
    CHECK(measured.nearIntegerMagnification == 2);
    CHECK(measured.screenPixelsPerSourcePixel == 2.0f);
    const auto original = measured.screenPixelsPerSourcePixel;
    CHECK_FALSE(evaluateSpritePixelScale2D(0, 128.0f, 320.0f, 960, measured));
    CHECK_FALSE(evaluateSpritePixelScale2D(192, 128.0f, 0.0f, 960, measured));
    CHECK_FALSE(evaluateSpritePixelScale2D(192,
        (std::numeric_limits<float>::infinity)(), 320.0f, 960, measured));
    CHECK(measured.screenPixelsPerSourcePixel == original);
}

TEST_CASE(variant_selection_tracks_viewport_density_and_gpu_budget) {
    const SpriteDensityVariant2D variants[] = {
        {168, 8'000'000}, {336, 24'000'000}, {672, 80'000'000}};
    SpriteDensityChoice2D selected;
    CHECK(selectSpriteDensityVariant2D(variants, 128, 320, 720,
                                       128'000'000, selected));
    CHECK(selected.index == 0);
    CHECK(selectSpriteDensityVariant2D(variants, 128, 320, 1080,
                                       128'000'000, selected));
    CHECK(selected.index == 1);
    CHECK_FALSE(selected.pixelScale.minified);
    CHECK(selectSpriteDensityVariant2D(variants, 128, 320, 2160,
                                       128'000'000, selected));
    CHECK(selected.index == 2);
    CHECK(selectSpriteDensityVariant2D(variants, 128, 320, 2160,
                                       30'000'000, selected));
    CHECK(selected.index == 1);
    CHECK(selectSpriteDensityVariant2D(variants, 128, 320, 100,
                                       128'000'000, selected));
    CHECK(selected.index == 0); // all candidates are minified
}

TEST_CASE(variant_selection_rejects_invalid_input_without_replacing_choice) {
    SpriteDensityChoice2D selected;
    selected.index = 17;
    const SpriteDensityVariant2D invalid[] = {{0, 1}};
    CHECK_FALSE(selectSpriteDensityVariant2D(invalid, 128, 320, 720,
                                             100, selected));
    CHECK(selected.index == 17);
    const SpriteDensityVariant2D overBudget[] = {{168, 101}};
    CHECK_FALSE(selectSpriteDensityVariant2D(overBudget, 128, 320, 720,
                                             100, selected));
    CHECK(selected.index == 17);
    const SpriteDensityVariant2D tied[] = {
        {168, 10}, {168, 8}, {168, 8}};
    CHECK(selectSpriteDensityVariant2D(tied, 128, 320, 720, 100, selected));
    CHECK(selected.index == 1);
}

TEST_SUITE_END
