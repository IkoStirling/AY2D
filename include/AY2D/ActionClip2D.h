#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ayt::ay2d {

/// Local-space box. The owner origin is translated into world space; facing
/// left reflects X around that origin. This is authored action geometry, not a
/// Box2D body or a second writer of the owner's physics pose.
struct ActionBox2D {
    float minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
};

struct ActionFrame2D {
    // Top-left-origin texture UVs, matching SpriteComponent::sourceRect.
    ActionBox2D uv{0.0f, 0.0f, 1.0f, 1.0f};
    std::uint32_t durationTicks = 1;
    std::vector<std::uint32_t> enterEvents;
    std::vector<ActionBox2D> hitBoxes;
    std::vector<ActionBox2D> hurtBoxes;
    bool invulnerable = false;
    bool cancelable = false;
    /// When this frame is entered, begin a new hit window within the same
    /// action cycle. Each target may be hit once again in this window;
    /// repeated ticks of the frame still deduplicate that target.
    bool resetHitsOnEnter = false;
    /// Desired local-space displacement per tick. The game submits it to its
    /// movement authority; collision may produce a different actual path.
    float motionX = 0.0f, motionY = 0.0f;
};

/// Bounded authored clip. Frame durations, event edges and boxes share the
/// same fixed-tick clock; presentation reads the resulting frame and never
/// advances the authoritative action clock itself.
struct ActionClip2D {
    std::string name;
    std::vector<ActionFrame2D> frames;
    bool loop = false;
};

struct ActionLibrary2D {
    std::vector<ActionClip2D> clips;

    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] std::uint32_t find(const std::string& name) const noexcept;
};

inline constexpr std::uint32_t kInvalidActionClip2D = UINT32_MAX;

struct ActionPosition2D { float x = 0.0f, y = 0.0f; };

/// Collision-resolved origin at a normalized time within one fixed tick.
/// A path has 2..33 points, starts at t=0, ends at t=1 and strictly advances.
struct ActionPathPoint2D {
    float t = 0.0f;
    ActionPosition2D position;
};

/// World-space blocker at the final origin, translated along its actual
/// current-tick path. Its shape is fixed for this tick; the path has 2..33
/// points and may have different breakpoints from the attacker's path.
struct ActionMovingBlocker2D {
    ActionBox2D worldBox;
    std::vector<ActionPathPoint2D> path;
};

struct ActionTarget2D {
    std::uint64_t id = 0;
    std::vector<ActionBox2D> worldHurtBoxes;
    bool eligible = true;
    /// Optional resolved current-minus-previous translation for this tick.
    /// A swept hit treats the current hurt-box shape/facing as fixed along it.
    std::optional<ActionPosition2D> movement;
    /// Optional piecewise current-tick origin. The final point corresponds
    /// to worldHurtBoxes. Do not also supply movement.
    std::vector<ActionPathPoint2D> path;
};

/// A request is a one-tick edge. An empty name submits no new request.
struct ActionInput2D {
    std::string requestedClip;
    bool facingRight = true;
    /// Authoritative hit-stun/script interruption. A named clip starts even
    /// outside cancel windows; an empty name stops the action. Both discard
    /// the buffered request without rewinding the fixed-tick clock.
    bool interrupt = false;
};

struct ActionHit2D {
    std::uint64_t target = 0;
    std::uint32_t hitBox = 0;
    /// Earliest contact time in [0,1] for the selected hit box on a swept/path
    /// tick. Endpoint-only step reports 1 because no sub-tick path was supplied.
    float contactTime = 1.0f;
};

struct ActionStep2D {
    bool active = false;
    std::string clip;
    std::uint32_t frame = 0;
    std::uint64_t cycle = 0;
    /// Zero-based hit window within this action cycle. Map this to a Combat
    /// segment when a target may be struck by more than one authored window.
    std::uint32_t hitWindow = 0;
    bool facingRight = true;
    bool invulnerable = false;
    ActionBox2D uv;
    std::vector<ActionBox2D> worldHitBoxes;
    std::vector<ActionBox2D> worldHurtBoxes;
    std::vector<std::uint32_t> enterEvents;
    std::vector<ActionHit2D> hits;
    /// Authored movement intent for this tick, with X reflected by facing.
    /// This never writes a body or overrides a collision-resolved position.
    float motionX = 0.0f, motionY = 0.0f;
};

/// Copyable authority state for explicit save/replay integration. Its content
/// fingerprint prevents restoring a frame/cycle against changed authored clips.
struct ActionState2D {
    std::uint64_t contentFingerprint = 0;
    std::uint64_t nextTick = 0;
    std::uint64_t cycle = 0;
    /// Zero-based authored hit window in the active action cycle.
    std::uint32_t hitWindow = 0;
    std::uint32_t activeClip = kInvalidActionClip2D;
    std::uint32_t frame = 0;
    std::uint32_t elapsedInFrame = 0;
    bool facingRight = true;
    std::uint32_t pendingClip = kInvalidActionClip2D;
    bool pendingFacingRight = true;
    std::uint64_t pendingExpiresBefore = 0;
    /// Sorted targets hit since the last authored hit-window reset.
    std::vector<std::uint64_t> hitTargets;
};

/// Ordinary fixed-step action authority. It accepts already-resolved target
/// hurt boxes, emits at-most-once hits per target per authored hit window, and never
/// changes HP, Box2D bodies or SpriteComponent. Combat and physics adapters
/// own those effects. This is not a deterministic Session/rollback adapter.
/// The referenced library must outlive the runtime and remain immutable.
class ActionRuntime2D {
public:
    explicit ActionRuntime2D(const ActionLibrary2D& library,
                             std::uint32_t inputBufferTicks = 3);

    /// Advance one consecutive tick. Invalid clips, target IDs not in strictly
    /// ascending order and nonconsecutive ticks are rejected without mutation.
    [[nodiscard]] bool step(std::uint64_t tick, const ActionInput2D& input,
                            float ownerX, float ownerY,
                            const std::vector<ActionTarget2D>& targets,
                            ActionStep2D& out);
    /// Advance one tick and test the active hit boxes along the owner's
    /// straight path from the previous to current origin. A target with
    /// movement is tested by relative linear motion; otherwise its current
    /// hurt boxes are stationary. Current shape/facing applies through the
    /// whole sweep. Optional world-space static blockers stop a hit box's
    /// sweep at first contact; hits at or beyond that time are suppressed.
    /// Invalid input leaves state/out unchanged.
    [[nodiscard]] bool stepSwept(std::uint64_t tick, const ActionInput2D& input,
                                 float previousOwnerX, float previousOwnerY,
                                 float ownerX, float ownerY,
                                 const std::vector<ActionTarget2D>& targets,
                                 ActionStep2D& out,
                                 std::span<const ActionBox2D> blockers = {});
    /// Also stop hits at the first contact with an actual moving blocker.
    /// Static and moving blockers share the same per-hit-box stop time.
    [[nodiscard]] bool stepSwept(std::uint64_t tick, const ActionInput2D& input,
                                 float previousOwnerX, float previousOwnerY,
                                 float ownerX, float ownerY,
                                 const std::vector<ActionTarget2D>& targets,
                                 ActionStep2D& out,
                                 std::span<const ActionBox2D> blockers,
                                 std::span<const ActionMovingBlocker2D> movingBlockers);
    /// Sweep current-frame boxes over collision-resolved piecewise paths.
    /// Target paths may have different breakpoints; their positions are
    /// interpolated at each union boundary. Fixed shape/facing applies for
    /// this tick. Optional world-space static blockers use the same owner
    /// path and stop each hit box at first contact. Invalid geometry leaves
    /// state and out unchanged.
    [[nodiscard]] bool stepPath(std::uint64_t tick, const ActionInput2D& input,
                                const std::vector<ActionPathPoint2D>& ownerPath,
                                const std::vector<ActionTarget2D>& targets,
                                ActionStep2D& out,
                                std::span<const ActionBox2D> blockers = {});
    /// The moving-blocker overload uses relative piecewise sweeps against
    /// each fixed-shape blocker and rejects invalid input before publication.
    [[nodiscard]] bool stepPath(std::uint64_t tick, const ActionInput2D& input,
                                const std::vector<ActionPathPoint2D>& ownerPath,
                                const std::vector<ActionTarget2D>& targets,
                                ActionStep2D& out,
                                std::span<const ActionBox2D> blockers,
                                std::span<const ActionMovingBlocker2D> movingBlockers);
    /// Preview the frame and transformed boxes selected by this tick/input,
    /// without publishing action time or target hits. Call stepPath with the
    /// same tick/input after gathering collision candidates; failed preview
    /// leaves out unchanged. The preview is not a completed action result.
    [[nodiscard]] bool previewStep(std::uint64_t tick, const ActionInput2D& input,
                                   float ownerX, float ownerY,
                                   ActionStep2D& out) const;
    /// Preview this tick's movement intent before physics without advancing
    /// action state. Call step/stepSwept with the same tick and input after
    /// resolving movement; failed preview leaves outputs unchanged.
    [[nodiscard]] bool previewMotion(std::uint64_t tick, const ActionInput2D& input,
                                     float& motionX, float& motionY) const;
    [[nodiscard]] const ActionState2D& state() const noexcept { return state_; }
    /// Rejects state from another clip library without changing this runtime.
    [[nodiscard]] bool restore(const ActionState2D& state);
    void reset() noexcept;

private:
    const ActionLibrary2D* library_ = nullptr;
    bool libraryValid_ = false;
    std::uint64_t libraryFingerprint_ = 0;
    std::uint32_t bufferTicks_ = 0;
    ActionState2D state_;
};

/// One participant in a same-tick ordinary 2D action exchange. IDs must be
/// nonzero and strictly ascending; each runtime can appear only once.
struct ActionActor2D {
    std::uint64_t id = 0;
    ActionRuntime2D* runtime = nullptr;
    ActionInput2D input;
    float x = 0.0f, y = 0.0f;
    /// Optional previous origin for same-tick relative swept hits. Hurt boxes
    /// use this tick's current shape/facing along the linear translation.
    std::optional<ActionPosition2D> previousPosition;
    /// Optional actual current-tick path; final origin must equal x/y.
    /// Do not combine with previousPosition.
    std::vector<ActionPathPoint2D> path;
};

/// Advance 1..64 actors against the hurt boxes and invulnerability windows
/// they actually enter on this tick. All actions are staged first, so mutual
/// hits and a same-tick dodge do not depend on actor iteration order. The
/// optional pure predicate supplies game-specific team/permission filtering.
/// A false return leaves every runtime and out unchanged. The predicate must
/// not mutate these runtimes; thrown exceptions propagate before publication.
/// Optional static blockers apply to every actor's hit-box sweep.
[[nodiscard]] bool stepActionGroup2D(std::uint64_t tick,
    const std::vector<ActionActor2D>& actors,
    std::vector<ActionStep2D>& out,
    const std::function<bool(std::uint64_t source,
                             std::uint64_t target)>& canHit = {},
    std::span<const ActionBox2D> blockers = {});
/// Group exchange with the same current-tick moving blockers for all actors.
[[nodiscard]] bool stepActionGroup2D(std::uint64_t tick,
    const std::vector<ActionActor2D>& actors,
    std::vector<ActionStep2D>& out,
    const std::function<bool(std::uint64_t source,
                             std::uint64_t target)>& canHit,
    std::span<const ActionBox2D> blockers,
    std::span<const ActionMovingBlocker2D> movingBlockers);

} // namespace ayt::ay2d
