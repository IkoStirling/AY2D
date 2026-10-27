#include "AY2D/MixtureChunkImage2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;
namespace {
MixtureVisualStyle2D style() {
    MixtureVisualStyle2D value;
    value.speciesIds={1,2,0,0};
    value.gas[0]={200,0,0,128};
    value.liquid[1]={0,0,200,255};
    value.opaqueAtMass=200;
    return value;
}
}

TEST_SUITE(MixtureChunkImage2D)

TEST_CASE(mixed_mass_solid_and_edge_pixels_have_exact_rgba) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{1,2};
    CHECK(grid.initialize(2,2,ids)==MatterError2D::None);
    MixtureCell2D mixed;
    mixed.gas[0]=100; mixed.liquid[1]=100;
    CHECK(grid.setCell({0,0},mixed)==MatterError2D::None);
    MixtureCell2D solid; solid.solid=true;
    CHECK(grid.setCell({1,0},solid)==MatterError2D::None);
    const std::array chunks{ChunkCoord{0,0}};
    std::vector<MixtureChunkImage2D> images;
    CHECK(rasterizeMixtureChunks2D(grid,chunks,style(),images)==
          MixtureVisualError2D::None);
    CHECK(images.size()==1);
    CHECK(images[0].validCols==2 && images[0].validRows==2);
    CHECK(images[0].rgba[0]==100 && images[0].rgba[1]==0 &&
          images[0].rgba[2]==100 && images[0].rgba[3]==192);
    CHECK(images[0].rgba[4]==80 && images[0].rgba[5]==80 &&
          images[0].rgba[6]==80 && images[0].rgba[7]==255);
    CHECK(images[0].rgba[8]==0 && images[0].rgba[9]==0 &&
          images[0].rgba[10]==0 && images[0].rgba[11]==0);
    CHECK(images[0].rgba[32*4+3]==0 && images[0].rgba.back()==0);

    mixed.heat=100;
    CHECK(grid.setCell({0,0},mixed)==MatterError2D::None);
    CHECK(rasterizeMixtureChunks2D(grid,chunks,style(),images)==
          MixtureVisualError2D::None);
    CHECK(images[0].rgba[0]==139 && images[0].rgba[1]==16 &&
          images[0].rgba[2]==75 && images[0].rgba[3]==192);
}

TEST_CASE(step_dirty_chunks_drive_sorted_minimal_texture_updates) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{1,2};
    CHECK(grid.initialize(33,1,ids)==MatterError2D::None);
    MixtureCell2D source; source.gas[0]=80;
    CHECK(grid.setCell({31,0},source)==MatterError2D::None);
    const auto step=grid.step(1,{0,1});
    CHECK(step.error==MatterError2D::None);
    CHECK(step.dirtyChunks.size()==2);
    const std::array requested{ChunkCoord{1,0},ChunkCoord{0,0},ChunkCoord{1,0}};
    std::vector<MixtureChunkImage2D> images;
    CHECK(rasterizeMixtureChunks2D(grid,requested,style(),images)==
          MixtureVisualError2D::None);
    CHECK(images.size()==2);
    CHECK(images[0].chunk.x==0 && images[1].chunk.x==1);
    CHECK(images[1].validCols==1 && images[1].validRows==1);
    CHECK(images[0].rgba[(31*4)+3]>0);
    CHECK(images[1].rgba[3]>0 && images[1].rgba[7]==0);

    const auto retained=images;
    auto invalidStyle=style(); invalidStyle.speciesIds[1]=3;
    CHECK(rasterizeMixtureChunks2D(grid,step.dirtyChunks,invalidStyle,images)==
          MixtureVisualError2D::Invalid);
    CHECK(images.size()==retained.size() &&
          images[0].rgba==retained[0].rgba &&
          images[1].rgba==retained[1].rgba);
    const std::array bad{ChunkCoord{2,0}};
    CHECK(rasterizeMixtureChunks2D(grid,bad,style(),images)==
          MixtureVisualError2D::Invalid);
    CHECK(images[0].rgba==retained[0].rgba);
}

TEST_SUITE_END
