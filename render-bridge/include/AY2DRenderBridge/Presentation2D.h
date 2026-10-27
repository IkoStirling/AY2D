#pragma once

#include <AY2D/MixtureChunkImage2D.h>
#include <AY2D/ParametricSpriteRig2D.h>
#include <AYRenderer.h>
#include <AYRenderer/RenderScene.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ayt::ay2d::renderbridge {

/// One host-owned dynamic mesh for one authored puppet layer. Keep it with the
/// presentation entity and release it before shutting down its Renderer.
struct PuppetMeshGpuLayer2D {
    render::MeshHandle mesh{};
    std::size_t layerIndex = static_cast<std::size_t>(-1);
    std::vector<std::uint16_t> indices;
};

/// Evaluate CPU deformation and publish it to the overlay mesh. Equal
/// topology updates in place; a changed topology builds a replacement before
/// releasing the old handle. On failure, state keeps its previous mesh.
[[nodiscard]] bool syncPuppetMeshGpuLayer2D(
    render::Renderer& renderer, const ParametricSpriteRig2D& rig,
    std::size_t layerIndex, PuppetMeshGpuLayer2D& state);

/// Explicit ownership release. The state may be reused after this call.
void releasePuppetMeshGpuLayer2D(render::Renderer& renderer,
                                 PuppetMeshGpuLayer2D& state);

/// Build a SceneOverlay draw from an evaluated mesh. The caller binds the
/// active base/variant texture to material, retains payload through render(),
/// and supplies the same local layer transform used for rigid Sprite layers.
/// On failure both outputs remain unchanged.
[[nodiscard]] bool makePuppetMeshDraw2D(
    const ParametricSpriteRig2D& rig, std::size_t layerIndex,
    const PuppetLayerPose2D& pose, const PuppetMeshGpuLayer2D& state,
    render::MaterialHandle material, const math::Float4x4& world,
    std::uint32_t sortBase, render::DrawPayload2D& payload,
    render::DrawItem& item) noexcept;

/// Return the active authored texture path after validating the pose.
/// The pointer borrows rig storage and is invalid after rig replacement.
[[nodiscard]] const std::string* activePuppetMeshTexture2D(
    const ParametricSpriteRig2D& rig, std::size_t layerIndex,
    const PuppetLayerPose2D& pose) noexcept;

/// Create one exclusive SceneOverlay material for a mesh layer with an
/// authored alpha mask. Both textures sample the same active UV layout.
/// The caller destroys the returned material and owns both texture handles.
[[nodiscard]] render::MaterialHandle createPuppetMaskedMaterial2D(
    render::Renderer& renderer, render::TextureHandle albedo,
    render::TextureHandle mask);

/// Upload one 32x32 rasterized mixture chunk to a host-owned dynamic texture.
/// Existing dynamic handles update in place. An incompatible old handle is
/// replaced only after a complete new upload succeeds. The handle must be
/// exclusively owned by the caller; destroy it before Renderer shutdown.
/// Invalid images keep it.
[[nodiscard]] bool uploadMixtureChunkImage2D(
    render::Renderer& renderer, const MixtureChunkImage2D& image,
    render::TextureHandle& texture);

} // namespace ayt::ay2d::renderbridge
