#pragma once

#include <AY2D/TileCoord.h>
#include <AY2D/TileCollision.h>
#include <AY2D/TileRect.h>
#include <AY2D/TileEditJournal2D.h>
#include <AY2D/Tilemap.h>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ayt::ay2d {

/// Generic authored content anchor inside one room. The game interprets kind
/// and creates its own object; the assembler only validates a reachable floor
/// cell and gives every generated instance a stable identity.
struct RoomMarkerTemplate2D {
    std::string id;
    std::string kind;
    TileCoord cell{};
    /// Optional game-interpreted authoring parameters, at most 16 entries.
    /// Keys are marker-style IDs (1..64 bytes); values are printable strings
    /// of at most 256 bytes. The assembler never interprets their meaning.
    std::map<std::string, std::string> properties;
};

/// Row-major authored room: 0=floor, 1=wall. All boundary cells are walls;
/// connector offsets name potential openings on the four sides. The assembler
/// cuts only graph-selected openings and verifies interior connectivity.
struct RoomTemplate2D {
    std::string id;
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint8_t> cells;
    std::uint32_t northCol = 0, eastRow = 0, southCol = 0, westRow = 0;
    /// Up to 32 uniquely named, reachable interior floor anchors.
    std::vector<RoomMarkerTemplate2D> markers;
    /// Optional reachable interior floor cells for a generated start, reward
    /// or exit when this template is selected for that role. Unset uses center.
    /// Authored anchors enter the content identity and cannot host a marker.
    std::optional<TileCoord> startCell, rewardCell, exitCell;
    /// Integer weight for unpinned seeded selection, 0..1000. Zero means the
    /// template can only appear through fixedTemplates. Default preserves the
    /// original uniform selection and generation identity.
    std::uint32_t selectionWeight = 1;
    /// Optional authored occurrence bounds across the whole generated level.
    /// A zero maximum is unlimited; zero minimum keeps legacy selection.
    /// Fixed placements count toward both bounds. Zero-weight templates may
    /// satisfy a minimum only through fixed placements.
    std::uint32_t minInstances = 0, maxInstances = 0;
};

/// A logical transition between authored markers in pinned room slots. The
/// game supplies transport and portal rendering; this recipe only binds stable
/// endpoints. Crossing the generated gate cut is reported at assembly time.
struct RoomPortalTemplate2D {
    std::string id;
    std::uint32_t fromRoom = 0, toRoom = 0;
    std::string fromMarker, toMarker;
    bool bidirectional = true;
    /// Clockwise quarter turns from source to destination in Y-down space.
    /// Zero preserves older authored documents and generation identity.
    std::uint32_t clockwiseQuarterTurns = 0;
};

struct RoomAssemblyConfig2D {
    std::string worldId;
    std::uint32_t version = 1;
    std::uint64_t seed = 0;
    /// 1..16 on each axis, with 3..256 total rooms.
    std::uint32_t roomColumns = 2, roomRows = 2;
    /// Optional row-major start and exit slots. Unset means first and last.
    /// Slots must differ and be nonadjacent so the reward path has an
    /// intermediate room. Nondefault choices enter generation identity.
    std::optional<std::uint32_t> startRoom, exitRoom;
    std::uint32_t floorTileId = 0, wallTileId = 1, gateTileId = 2;
    std::vector<RoomTemplate2D> templates;
    /// Optional row-major room index -> authored template ID. Unlisted rooms
    /// remain seeded selections. The placements enter generation identity.
    std::map<std::uint32_t, std::string> fixedTemplates;
    /// Up to 64 sorted unique IDs. Both endpoint slots must be pinned to
    /// templates that contain the named marker, so every seed can resolve them.
    std::vector<RoomPortalTemplate2D> portalLinks;
    /// Optional closed seams between adjacent row-major room slots.
    /// Each pair is (lower slot, higher slot); pairs are sorted and unique.
    /// The remaining room adjacency graph must stay connected. An empty
    /// mask preserves the previous seed sequence and generation identity.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> blockedConnections;
    /// Optional authored seams that must appear in the spanning tree. Sorted
    /// unique adjacent pairs, disjoint from blockedConnections and acyclic.
    /// Empty preserves the original seeded tree and generation identity.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> requiredConnections;
    /// Add up to this many seeded alternate links without crossing the
    /// locked gate's cut, so the gate remains mandatory for reaching exit.
    /// Zero preserves the original tree layout and generation identity.
    std::uint32_t extraConnections = 0;
};

/// Capture a room template from an authored Tilemap. Supply id and connector
/// offsets in inOut; this fills dimensions and floor/wall cells. Only the two
/// named tile IDs are accepted. Failure leaves inOut unchanged.
[[nodiscard]] bool captureRoomTemplateFromTilemap2D(const Tilemap& source,
                                                    std::uint32_t floorTileId,
                                                    std::uint32_t wallTileId,
                                                    RoomTemplate2D& inOut,
                                                    std::string* error = nullptr);

struct RoomInstance2D {
    std::string templateId;
    std::string persistentId;
    TileCoord grid{};
    TileCoord origin{};
};

struct RoomConnection2D {
    std::uint32_t first = 0, second = 0;
    TileCoord doorway{};
};

struct RoomMarker2D {
    std::string persistentId;
    std::string kind;
    TileCoord cell{};
    std::uint32_t room = 0;
    /// Copied from the authored marker for game-owned object creation.
    std::map<std::string, std::string> properties;
};

struct RoomPortalLink2D {
    std::string persistentId;
    std::uint32_t fromRoom = 0, toRoom = 0;
    std::string fromMarkerId, toMarkerId;
    TileCoord fromCell{}, toCell{};
    bool bidirectional = true;
    /// A link crossing the locked gate's physical cut must stay unavailable
    /// until the game opens that gate, or it would bypass progression.
    bool requiresGateOpen = false;
    std::uint32_t clockwiseQuarterTurns = 0;
};

struct RoomPortalTransition2D {
    std::string portalId;
    std::string sourceMarkerId, destinationMarkerId;
    std::uint32_t sourceRoom = 0, destinationRoom = 0;
    TileCoord sourceCell{}, destinationCell{};
    /// Reverse traversals carry the inverse of the authored turn.
    std::uint32_t clockwiseQuarterTurns = 0;
};

/// World-space mapping for one resolved portal traversal. Positive quarter
/// turns rotate clockwise in the usual 2D screen coordinates (Y down).
/// Reuse this one value for actor movement, view placement and spatial queries.
struct RoomPortalTransform2D {
    float m00 = 1.0f, m01 = 0.0f, m10 = 0.0f, m11 = 1.0f;
    float tx = 0.0f, ty = 0.0f;
};

struct RoomPortalPoint2D {
    float x = 0.0f, y = 0.0f;
};

/// One resolved, resident, single-hop connection shared by movement, view and
/// spatial-query requests. The destination version is supplied by the host's
/// published room content, not inferred from the generated level.
struct RoomPortalStep2D {
    std::string generationId;
    RoomPortalTransition2D transition;
    RoomPortalTransform2D transform;
    std::uint64_t destinationContentVersion = 0;
};

struct RoomPortalPose2D {
    RoomPortalPoint2D position{}, direction{};
    std::uint32_t room = 0;
    std::uint64_t contentVersion = 0;
};

struct RoomPortalView2D {
    RoomPortalPose2D camera;
    /// Source marker cell rectangle in world coordinates, for a one-hop clip.
    RoomPortalPoint2D apertureMin{}, apertureMax{};
};

struct RoomPortalRaycast2D {
    RoomPortalPose2D ray;
    RaycastHit2D hit;
    std::string portalId;
};

/// Rebuild recipe identity is world/version/seed/content fingerprint.
/// Generated marker IDs can be registered with the game-owned save ledger.
/// Cells are 0=floor, 1=wall, 2=locked gate; gate is Solid until gameplay
/// changes its Tilemap cell to floor after collecting the reward.
struct RoomLevel2D {
    std::uint32_t width = 0, height = 0;
    std::uint32_t floorTileId = 0, wallTileId = 1, gateTileId = 2;
    std::uint32_t version = 1;
    std::uint64_t seed = 0;
    std::string generationId;
    std::vector<std::uint8_t> cells;
    std::vector<RoomInstance2D> rooms;
    std::vector<RoomConnection2D> connections;
    /// Stable generated content anchors; no Entity or gameplay objects are made.
    std::vector<RoomMarker2D> markers;
    /// Logical links never carve Tilemap cells or count as physical corridors.
    std::vector<RoomPortalLink2D> portalLinks;
    TileCoord start{}, reward{}, gate{}, exit{};
    std::string startId, rewardId, gateId, exitId;
    bool usedFallback = false;
    std::string diagnostic;
};

/// Save alongside the level generation ID. Removed anchors do not respawn
/// when their room is activated again; object-specific state stays with the
/// game's World state ledger. IDs are sorted and unique.
struct RoomMarkerState2D {
    std::string generationId;
    std::vector<std::string> removedMarkerIds;
};

/// Apply creates/removals to game-owned objects, then replace the caller's
/// published ID set with desiredMarkerIds only after that operation succeeds.
struct RoomMarkerActivationPlan2D {
    std::vector<RoomMarker2D> create;
    std::vector<std::string> retireMarkerIds;
    std::vector<std::string> desiredMarkerIds;
};

/// Validate saved tombstones against the rebuilt level before restoring them.
/// Reject changed content, unknown IDs and unsorted/duplicate IDs.
[[nodiscard]] bool validateRoomMarkerState2D(const RoomLevel2D& level,
                                             const RoomMarkerState2D& state);

/// Persist one consumed/cleared anchor. Repeating the same ID succeeds without
/// changing state. Invalid input leaves state unchanged.
[[nodiscard]] bool removeRoomMarker2D(const RoomLevel2D& level,
                                      std::string_view markerId,
                                      RoomMarkerState2D& state);

/// Compute a deterministic room activation diff. activeRooms and
/// publishedMarkerIds must be sorted unique; the latter describes objects
/// actually published by the game. Failure leaves out unchanged.
[[nodiscard]] bool planRoomMarkerActivation2D(
    const RoomLevel2D& level, const RoomMarkerState2D& state,
    std::span<const std::uint32_t> activeRooms,
    std::span<const std::string> publishedMarkerIds,
    RoomMarkerActivationPlan2D& out);

/// Resolve one authored logical traversal by the exact link and entered
/// marker. Respects direction and the generated locked-gate cut. The level
/// must be a validated immutable generation; false leaves out unchanged.
/// Callers own proximity, physics position, rendering and any game permission.
[[nodiscard]] bool resolveRoomPortal2D(
    const RoomLevel2D& level, std::string_view portalId,
    std::string_view enteredMarkerId, bool gateOpen,
    RoomPortalTransition2D& out);

/// Runtime traversal variant that also rejects consumed portal anchors in a
/// generation-bound marker state. Validate that state after restore; this
/// query checks generation identity and endpoint membership without repeating
/// the full level audit on each crossing. Failure leaves out unchanged.
[[nodiscard]] bool resolveActiveRoomPortal2D(
    const RoomLevel2D& level, const RoomMarkerState2D& markerState,
    std::string_view portalId, std::string_view enteredMarkerId,
    bool gateOpen, RoomPortalTransition2D& out);

/// Enumerate currently traversable outgoing links from one room for AI,
/// spatial queries or view planning. Results are ordered by authored link ID,
/// then forward before reverse for a self-link. Failure leaves out unchanged.
[[nodiscard]] bool listActiveRoomPortals2D(
    const RoomLevel2D& level, const RoomMarkerState2D& markerState,
    std::uint32_t sourceRoom, bool gateOpen,
    std::vector<RoomPortalTransition2D>& out);

/// Distance-filtered outgoing links for a view planner. Distance is measured
/// in world units from the observer to each source marker cell center; zero
/// includes an observer exactly at the center. This is a radial budget only:
/// callers own occlusion, recursive views and their own rendering limits.
/// Failure leaves out unchanged.
[[nodiscard]] bool listNearbyRoomPortals2D(
    const RoomLevel2D& level, const RoomMarkerState2D& markerState,
    std::uint32_t sourceRoom, bool gateOpen, RoomPortalPoint2D observer,
    float cellWidth, float cellHeight, float maxRenderDistance,
    std::vector<RoomPortalTransition2D>& out);

/// Construct one rigid transform between portal marker cell centers. Cell
/// dimensions are positive world units. Orientation comes from the resolved
/// link, including the inverse turn on reverse traversal. Failure leaves out
/// unchanged.
[[nodiscard]] bool makeRoomPortalTransform2D(
    const RoomPortalTransition2D& transition, float cellWidth,
    float cellHeight, RoomPortalTransform2D& out);

/// Transform a world-space position, preserving its offset from the marker.
/// A direction or velocity uses the linear part without translation.
/// Non-finite input/result leaves out unchanged.
[[nodiscard]] bool mapRoomPortalPoint2D(
    const RoomPortalTransform2D& transform, RoomPortalPoint2D point,
    RoomPortalPoint2D& out);
[[nodiscard]] bool mapRoomPortalVector2D(
    const RoomPortalTransform2D& transform, RoomPortalPoint2D vector,
    RoomPortalPoint2D& out);

/// Resolve one active connection against a published destination room. This
/// does not trigger entry or rendering. Failure leaves out unchanged.
[[nodiscard]] bool prepareRoomPortalStep2D(
    const RoomLevel2D& level, const RoomMarkerState2D& markerState,
    std::string_view portalId, std::string_view enteredMarkerId, bool gateOpen,
    float cellWidth, float cellHeight, bool destinationResident,
    std::uint64_t destinationContentVersion, RoomPortalStep2D& out);

/// Recheck gate/marker state and target version before consuming a prepared
/// step at the fixed simulation or render/query boundary.
[[nodiscard]] bool validateRoomPortalStep2D(
    const RoomLevel2D& level, const RoomMarkerState2D& markerState,
    bool gateOpen, bool destinationResident,
    std::uint64_t destinationContentVersion, const RoomPortalStep2D& step);

/// Map an actor pose or one ray origin/direction through exactly one hop.
/// The host commits an Entity/physics move or continues the ray query itself.
[[nodiscard]] bool projectRoomPortalPose2D(
    const RoomPortalStep2D& step, RoomPortalPoint2D position,
    RoomPortalPoint2D direction, RoomPortalPose2D& out);

/// A distance-limited, one-hop camera request using the same step. Distance
/// only controls the view; it never restricts projectRoomPortalPose2D.
[[nodiscard]] bool projectRoomPortalView2D(
    const RoomPortalStep2D& step, RoomPortalPoint2D observer,
    RoomPortalPoint2D cameraPosition, RoomPortalPoint2D cameraDirection,
    float cellWidth, float cellHeight, float maxRenderDistance,
    RoomPortalView2D& out);

/// Revalidate an explicit single hop and run the ray against the caller's
/// published destination collision surface. The same content version must
/// describe that surface; false leaves out unchanged. The caller chooses
/// whether to request another hop and owns cycle/recursion limits.
[[nodiscard]] bool raycastRoomPortal2D(
    const RoomLevel2D& level, const RoomMarkerState2D& markerState,
    bool gateOpen, bool destinationResident,
    std::uint64_t destinationContentVersion, const RoomPortalStep2D& step,
    const ITileCollisionQuery& destinationQuery, RoomPortalPoint2D origin,
    RoomPortalPoint2D direction, float maxDistance, CollisionFlags mask,
    RoomPortalRaycast2D& out);

/// One explicit seed's generated content inspection. Template counts follow
/// the order of RoomAssemblyConfig2D::templates.
struct RoomAssemblySeedAudit2D {
    std::uint64_t seed = 0;
    std::string generationId;
    std::vector<std::uint32_t> templateCounts;
    bool valid = false;
    std::string diagnostic;
};

struct RoomAssemblyAudit2D {
    bool valid = false;
    std::string diagnostic;
    std::vector<RoomAssemblySeedAudit2D> seeds;
};

/// Validate authored templates, fixed placements and occurrence bounds before
/// assembly. Failure reports the first structural issue without using fallback.
[[nodiscard]] bool validateRoomAssemblyConfig2D(
    const RoomAssemblyConfig2D& config, std::string* error = nullptr);

/// Offline preflight for 1..256 distinct, caller-selected seeds. Every seed
/// uses the ordinary assembly path, then checks fallback and level validity.
/// The report records generated identity and per-template counts. This is a
/// bounded content sample, not a proof for every possible seed.
[[nodiscard]] RoomAssemblyAudit2D auditRoomAssemblySeeds2D(
    const RoomAssemblyConfig2D& config, std::span<const std::uint64_t> seeds);

/// Build a bounded room graph and tile grid. Invalid authored content yields
/// a built-in three-room fallback with a diagnostic, never a partial layout.
/// Generation identity uses fixed ASCII hexadecimal independent of the locale.
/// This ordinary Tilemap path does not alter deterministic Level2D formats.
[[nodiscard]] RoomLevel2D assembleRoomLevel2D(const RoomAssemblyConfig2D& config);

/// Rebuild against saved generation identity before applying game-owned
/// records. A changed seed, version or template set rejects without changing
/// out; the caller can then run a deliberate content migration.
[[nodiscard]] bool restoreRoomLevel2D(const RoomAssemblyConfig2D& config,
                                      std::string_view savedGenerationId,
                                      RoomLevel2D& out,
                                      std::string* error = nullptr);

/// Checks unique room identity/placement, adjacent connected topology
/// (including optional same-side loops) and the actual cell path with reward
/// acquired before the gate. It also
/// rejects a reachable exit while the gate remains locked.
[[nodiscard]] bool validateRoomLevel2D(const RoomLevel2D& level,
                                       std::string* error = nullptr);

/// Replace a quiescent Tilemap's dense grid and collision flags atomically
/// with respect to allocation failure. Existing queries/bodies must be
/// rebuilt after replacement. Gate and wall are Solid; floor is Empty.
[[nodiscard]] bool applyRoomLevelToTilemap2D(const RoomLevel2D& level,
                                             Tilemap& map,
                                             std::uint32_t tileWidth,
                                             std::uint32_t tileHeight);

/// Edit one already-applied room cell and report its half-open dirty TileRect
/// for a chunked collision/nav consumer. An unchanged cell reports an empty
/// rect. Only this level's floor/wall/gate tile IDs are accepted. Failure
/// leaves both map and dirty output unchanged; callers retain generationId
/// separately and verify it before applying saved game edits.
[[nodiscard]] bool editRoomTile2D(const RoomLevel2D& level, Tilemap& map,
                                  TileCoord cell, std::uint32_t tileId,
                                  TileRect& dirty);

/// Edit an applied room through the exclusive TileEditJournal2D writer.
/// The caller supplies the expected current tile ID and journal token;
/// stale edits are rejected without changing dirty. On success, consumers
/// use changesSince(token) at their own safe boundaries. The legacy direct
/// editRoomTile2D path must not be used while a journal owns the Tilemap.
[[nodiscard]] TileEditStatus2D editRoomTileWithJournal2D(
    const RoomLevel2D& level, TileEditJournal2D& journal,
    TileEditToken2D token, TileCoord cell, std::uint32_t expectedTileId,
    std::uint32_t replacementTileId, TileRect& dirty);

} // namespace ayt::ay2d
