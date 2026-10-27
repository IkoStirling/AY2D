#include "AY2D/MixtureRegionAdvance2D.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace ayt::ay2d {

MixtureRegionAdvanceResult2D advanceMixtureRegions2D(
    std::span<const MixtureRegionAdvanceRequest2D> requests,
    std::uint64_t maxCellTicks, std::uint32_t maxStepsPerRegion) noexcept {
    MixtureRegionAdvanceResult2D result;
    if (requests.size()>256 || maxCellTicks==0 ||
        maxCellTicks>10'000'000 || maxStepsPerRegion==0 ||
        maxStepsPerRegion>64) {
        result.error=MixtureRegionAdvanceError2D::Invalid;
        return result;
    }
    for (std::size_t i=0;i<requests.size();++i) {
        const auto& request=requests[i];
        if (!request.id || !request.grid || !request.grid->cols() ||
            !request.grid->rows() ||
            request.desiredTick<request.grid->tick()) {
            result.error=MixtureRegionAdvanceError2D::Invalid;
            result.failingRegionId=request.id;
            return result;
        }
        for (std::size_t j=0;j<i;++j)
            if (requests[j].id==request.id || requests[j].grid==request.grid) {
                result.error=MixtureRegionAdvanceError2D::Invalid;
                result.failingRegionId=request.id;
                return result;
            }
    }
    try {
        std::vector<std::size_t> order(requests.size());
        std::iota(order.begin(),order.end(),0);
        std::sort(order.begin(),order.end(),[&](std::size_t a,std::size_t b) {
            const auto& lhs=requests[a];
            const auto& rhs=requests[b];
            return lhs.priority==rhs.priority ? lhs.id<rhs.id
                : lhs.priority>rhs.priority;
        });
        struct Selection { std::size_t index; std::uint32_t steps; };
        std::vector<Selection> selected;
        selected.reserve(requests.size());
        auto budget=maxCellTicks;
        bool anyDue=false;
        for (const auto index:order) {
            const auto& request=requests[index];
            const auto due=request.desiredTick-request.grid->tick();
            if (!due) continue;
            anyDue=true;
            const auto cost=std::uint64_t(request.grid->cols())*
                request.grid->rows();
            const auto steps=std::min({due,std::uint64_t(maxStepsPerRegion),
                budget/cost});
            if (!steps) {
                ++result.deferredRegions;
                continue;
            }
            selected.push_back({index,static_cast<std::uint32_t>(steps)});
            budget-=cost*steps;
            if (steps<due) ++result.deferredRegions;
        }
        if (selected.empty()) {
            result.error=anyDue ? MixtureRegionAdvanceError2D::Budget
                : MixtureRegionAdvanceError2D::None;
            return result;
        }
        struct Stage {
            MatterMixture2D* target;
            MatterMixture2D candidate;
        };
        std::vector<Stage> stages;
        stages.reserve(selected.size());
        std::vector<MixtureRegionAdvanceItem2D> reports;
        reports.reserve(selected.size());
        for (const auto& selection:selected) {
            const auto& request=requests[selection.index];
            stages.push_back({request.grid,*request.grid});
            auto& candidate=stages.back().candidate;
            MixtureRegionAdvanceItem2D item;
            item.id=request.id;
            item.fromTick=candidate.tick();
            item.steps=selection.steps;
            for (std::uint32_t stepIndex=0;stepIndex<selection.steps;++stepIndex) {
                const auto step=candidate.step(candidate.tick()+1,request.gravity,
                    request.phaseRules,request.membranes,request.reactions,
                    request.gasFlow,request.heatAdvection);
                if (step.error!=MatterError2D::None) {
                    MixtureRegionAdvanceResult2D failed;
                    failed.error=MixtureRegionAdvanceError2D::StepFailed;
                    failed.stepError=step.error;
                    failed.failingRegionId=request.id;
                    return failed;
                }
                item.changedCells+=step.changedCells;
                item.dirtyChunks.insert(item.dirtyChunks.end(),
                    step.dirtyChunks.begin(),step.dirtyChunks.end());
            }
            item.toTick=candidate.tick();
            std::sort(item.dirtyChunks.begin(),item.dirtyChunks.end(),
                [](ChunkCoord a,ChunkCoord b) {
                    return a.y==b.y ? a.x<b.x : a.y<b.y;
                });
            item.dirtyChunks.erase(std::unique(item.dirtyChunks.begin(),
                item.dirtyChunks.end(),[](ChunkCoord a,ChunkCoord b) {
                    return a.x==b.x && a.y==b.y;
                }),item.dirtyChunks.end());
            reports.push_back(std::move(item));
        }
        result.advanced=std::move(reports);
        result.spentCellTicks=maxCellTicks-budget;
        for (auto& stage:stages) stage.target->swapState(stage.candidate);
        return result;
    } catch (...) {
        MixtureRegionAdvanceResult2D failed;
        failed.error=MixtureRegionAdvanceError2D::Capacity;
        return failed;
    }
}

} // namespace ayt::ay2d
