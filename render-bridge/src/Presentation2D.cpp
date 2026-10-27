#include <AY2DRenderBridge/Presentation2D.h>
#include <AYRenderer/TilemapShaderSources.h>

#include <cmath>
#include <limits>

namespace ayt::ay2d::renderbridge {

const std::string* activePuppetMeshTexture2D(
    const ParametricSpriteRig2D& rig, std::size_t layerIndex,
    const PuppetLayerPose2D& pose) noexcept {
    if (layerIndex >= rig.layerCount() ||
        pose.variantIndex < -1) return nullptr;
    const auto& layer = rig.layer(layerIndex);
    if (!layer.mesh ||
        (pose.variantIndex >= 0 &&
         static_cast<std::size_t>(pose.variantIndex) >= layer.variants.size()))
        return nullptr;
    return pose.variantIndex < 0 ? &layer.texturePath
        : &layer.variants[static_cast<std::size_t>(pose.variantIndex)].texturePath;
}

render::MaterialHandle createPuppetMaskedMaterial2D(
    render::Renderer& renderer, render::TextureHandle albedo,
    render::TextureHandle mask) {
    if (!albedo.isValid() || !mask.isValid()) return {};
    auto material=renderer.createMaterialFromPhoskia(
        render::kPuppetMasked2DPhoskiaSource);
    if (!material.isValid()) return {};
    renderer.setMaterialTexture(material,"albedoMap",albedo);
    renderer.setMaterialTexture(material,"maskMap",mask);
    return material;
}

bool syncPuppetMeshGpuLayer2D(
    render::Renderer& renderer, const ParametricSpriteRig2D& rig,
    std::size_t layerIndex, PuppetMeshGpuLayer2D& state) {
    if (layerIndex >= rig.layerCount()) return false;
    const auto& authored = rig.layer(layerIndex).mesh;
    if (!authored) return false;
    std::vector<PuppetMeshVertex2D> evaluated;
    if (!rig.evaluateMesh(layerIndex,evaluated) ||
        evaluated.size()!=authored->vertices.size()) return false;
    std::vector<render::DynamicVertex2D> upload;
    upload.reserve(evaluated.size());
    for (const auto& vertex : evaluated)
        upload.push_back({vertex.x,vertex.y,vertex.u,vertex.v});
    if (state.mesh.isValid() && state.layerIndex==layerIndex &&
        state.indices==authored->indices &&
        renderer.updateDynamicMesh2D(state.mesh,upload.data(),
            static_cast<std::uint32_t>(upload.size()))) return true;
    auto nextIndices=authored->indices;
    auto replacement=renderer.createDynamicMesh2D(upload.data(),
        static_cast<std::uint32_t>(upload.size()),nextIndices.data(),
        static_cast<std::uint32_t>(nextIndices.size()));
    if (!replacement.isValid()) return false;
    auto old=state.mesh;
    state.mesh=replacement;
    state.layerIndex=layerIndex;
    state.indices.swap(nextIndices);
    renderer.destroyMesh(old);
    return true;
}

void releasePuppetMeshGpuLayer2D(render::Renderer& renderer,
                                 PuppetMeshGpuLayer2D& state) {
    renderer.destroyMesh(state.mesh);
    state.layerIndex=static_cast<std::size_t>(-1);
    state.indices.clear();
}

bool makePuppetMeshDraw2D(
    const ParametricSpriteRig2D& rig, std::size_t layerIndex,
    const PuppetLayerPose2D& pose, const PuppetMeshGpuLayer2D& state,
    render::MaterialHandle material, const math::Float4x4& world,
    std::uint32_t sortBase, render::DrawPayload2D& payload,
    render::DrawItem& item) noexcept {
    if (!state.mesh.isValid() || !material.isValid() ||
        state.layerIndex!=layerIndex ||
        !activePuppetMeshTexture2D(rig,layerIndex,pose) ||
        state.indices!=rig.layer(layerIndex).mesh->indices ||
        !std::isfinite(pose.opacity) || pose.opacity<0 || pose.opacity>1 ||
        layerIndex>0x00FFFFFFu ||
        sortBase>0x00FFFFFFu-layerIndex) return false;
    render::DrawPayload2D nextPayload;
    nextPayload.uvMapping=render::UvMapping2D::BakedAtlas;
    nextPayload.renderDomain=render::RenderDomain2D::SceneOverlay;
    nextPayload.packedSortKey=
        (std::uint32_t(rig.layer(layerIndex).renderLayer)<<24) |
        (sortBase+std::uint32_t(layerIndex));
    nextPayload.tintRGBA.w=pose.opacity;
    render::DrawItem nextItem;
    nextItem.mesh=state.mesh;
    nextItem.material=material;
    nextItem.world=world;
    nextItem.shadowFlags=render::ShadowFlags::None;
    payload=nextPayload;
    item=nextItem;
    item.payload=&payload;
    return true;
}

bool uploadMixtureChunkImage2D(
    render::Renderer& renderer, const MixtureChunkImage2D& image,
    render::TextureHandle& texture) {
    if (image.chunk.x<0 || image.chunk.y<0 ||
        image.validCols==0 || image.validCols>32 ||
        image.validRows==0 || image.validRows>32) return false;
    if (texture.isValid() &&
        renderer.updateTextureFromRgba8(texture,image.rgba.data())) return true;
    auto replacement=renderer.createDynamicTextureRgba8(32,32);
    if (!replacement.isValid()) return false;
    if (!renderer.updateTextureFromRgba8(replacement,image.rgba.data())) {
        renderer.destroyTexture(replacement);
        return false;
    }
    auto old=texture;
    texture=replacement;
    renderer.destroyTexture(old);
    return true;
}

} // namespace ayt::ay2d::renderbridge
