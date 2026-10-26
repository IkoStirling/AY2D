#include <AY2D/FrameTimeline2D.h>
#include <AYTest.h>
#include <array>
#include <limits>
using namespace ayt::ay2d;
TEST_SUITE(FrameTimelineTests)
TEST_CASE(VariableDurationsAndOnceCompletion){
 FrameTimeline2D clock;CHECK(clock.sample(0).finished);CHECK(clock.configure(std::array<std::uint32_t,3>{30,100,50},false));
 CHECK(clock.sample(29999).frame==0);CHECK(clock.sample(30000).frame==1);CHECK(clock.sample(129999).frame==1);CHECK(clock.sample(130000).frame==2);CHECK(!clock.sample(179999).finished);CHECK(clock.sample(180000).finished);CHECK(clock.sample(UINT64_MAX).frame==2);
}
TEST_CASE(LoopBoundariesAndFrozenOwnerClock){
 FrameTimeline2D clock;CHECK(clock.configure(std::array<std::uint32_t,2>{10,20},true));CHECK(clock.sample(30000).frame==0);CHECK(clock.sample(30000).cycle==1);CHECK(!clock.sample(UINT64_MAX).finished);const auto paused=clock.sample(25000);CHECK(clock.sample(25000).frame==paused.frame);CHECK(clock.sample(25000).cycle==paused.cycle);
}
TEST_CASE(InvalidReplacementPreservesTimeline){
 FrameTimeline2D clock;CHECK(clock.configure(std::array<std::uint32_t,2>{10,20},false));CHECK(!clock.configure({},true));CHECK(!clock.configure(std::array<std::uint32_t,1>{0},true));CHECK(!clock.configure(std::array<std::uint32_t,1>{60001},true));CHECK(clock.durationUs()==30000);CHECK(clock.sample(30000).finished);
}
TEST_SUITE_END
int main(int argc,char** argv){return ayt::test::runTests("AY2DFrameSequence",argc,argv);}
