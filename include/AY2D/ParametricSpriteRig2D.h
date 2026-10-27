#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ayt::ay2d {

/// One authored scalar control. Its default must lie inside [minimum, maximum].
struct PuppetParameter2D {
    std::string name;
    float minimum = -1.0f;
    float defaultValue = 0.0f;
    float maximum = 1.0f;
};

/// Linear contribution at either end of a parameter's authored range.
struct PuppetLayerDelta2D {
    float x = 0.0f, y = 0.0f, rotation = 0.0f;
    float scaleX = 0.0f, scaleY = 0.0f, opacity = 0.0f;
};

struct PuppetLayerBinding2D {
    std::uint16_t parameter = 0;
    PuppetLayerDelta2D atMinimum{};
    PuppetLayerDelta2D atMaximum{};
};

/// Discrete texture/atlas replacement when one parameter reaches a threshold.
/// Matching entries are evaluated in authored order; the last match wins.
struct PuppetLayerVariant2D {
    std::uint16_t parameter = 0;
    float threshold = 0.0f;
    std::string texturePath;
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
};

/// Local layer vertex. UV is normalized inside the active base/variant rect.
struct PuppetMeshVertex2D {
    float x = 0.0f, y = 0.0f, u = 0.0f, v = 0.0f;
};
struct PuppetMeshDisplacement2D { float x = 0.0f, y = 0.0f; };
struct PuppetMeshBinding2D {
    std::uint16_t parameter = 0;
    std::vector<PuppetMeshDisplacement2D> atMinimum, atMaximum;
};
/// Optional CPU deformation geometry for one textured layer. The host keeps
/// stable topology and uploads evaluated vertices through its render backend.
struct PuppetLayerMesh2D {
    std::vector<PuppetMeshVertex2D> vertices;
    std::vector<std::uint16_t> indices;
    std::vector<PuppetMeshBinding2D> bindings;
};

/// One textured quad. Layers are authored in stable back-to-front order.
struct PuppetLayer2D {
    std::string name;
    std::string texturePath;
    /// Optional alpha coverage texture sharing the active albedo UV layout.
    /// Empty keeps the ordinary unmasked Sprite material.
    std::string maskTexturePath;
    float x = 0.0f, y = 0.0f, rotation = 0.0f;
    float scaleX = 1.0f, scaleY = 1.0f, opacity = 1.0f;
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    std::uint8_t renderLayer = 0;
    std::vector<PuppetLayerBinding2D> bindings;
    /// Optional authored parent layer; independent of back-to-front draw order.
    std::string parentName;
    std::vector<PuppetLayerVariant2D> variants;
    std::optional<PuppetLayerMesh2D> mesh;
};

struct PuppetParameterValue2D { std::uint16_t parameter = 0; float value = 0.0f; };

/// Named authored pose. Unlisted parameters return to their authored defaults.
struct PuppetPreset2D {
    std::string name;
    std::vector<PuppetParameterValue2D> values;
};

struct PuppetLayerPose2D {
    float x = 0.0f, y = 0.0f, rotation = 0.0f;
    float scaleX = 1.0f, scaleY = 1.0f, opacity = 1.0f;
    std::int16_t variantIndex = -1;
};

/// CPU parameter evaluator for a bounded layered Sprite avatar.
/// Owner-thread only. Host creates one Sprite Entity per layer and applies the
/// evaluated local pose before SpriteRenderSystem builds the presentation scene.
/// Optional mesh layers evaluate bounded per-vertex displacement on the CPU;
/// the host chooses its mesh upload and draw path.
class ParametricSpriteRig2D {
public:
    /// Atomic authoring load. A rejection preserves the previous rig and pose.
    bool load(std::vector<PuppetParameter2D> parameters,
              std::vector<PuppetLayer2D> layers,
              std::vector<PuppetPreset2D> presets = {});
    /// Apply one live override batch atomically. Values outside the authored
    /// range clamp; the current preset baseline is not changed.
    bool setParameters(std::span<const PuppetParameterValue2D> values);
    /// Replace the full live pose with a named preset; unknown names preserve it.
    bool applyPreset(const std::string& name);
    /// Blend two complete authored poses. Empty name denotes all defaults.
    /// Weight must be finite in [0, 1]; failure preserves the live pose.
    bool blendPresets(const std::string& from, const std::string& to,
                      float weight);
    /// Clear the preset baseline and live overrides to authored defaults.
    void resetParameters() noexcept;
    /// Evaluate into a candidate vector; invalid arithmetic preserves out.
    bool evaluate(std::vector<PuppetLayerPose2D>& out) const;
    /// Evaluate one authored mesh's local vertices and active texture UVs.
    /// Returns false for a rigid layer or invalid arithmetic, preserving out.
    /// Indices remain in layer(i).mesh and do not change with parameters.
    bool evaluateMesh(std::size_t layerIndex,
                      std::vector<PuppetMeshVertex2D>& out) const;

    std::size_t parameterCount() const noexcept { return _parameters.size(); }
    std::size_t layerCount() const noexcept { return _layers.size(); }
    std::size_t presetCount() const noexcept { return _presets.size(); }
    const PuppetParameter2D& parameter(std::size_t i) const { return _parameters.at(i); }
    const PuppetLayer2D& layer(std::size_t i) const { return _layers.at(i); }
    const PuppetPreset2D& preset(std::size_t i) const { return _presets.at(i); }
    /// -1 means attach to the avatar root. Host creates the matching Entity
    /// hierarchy; evaluated poses remain local to each authored parent.
    std::int32_t layerParentIndex(std::size_t i) const { return _parentIndices.at(i); }
    float parameterValue(std::size_t i) const { return _values.at(i); }
    /// Baseline selected by reset/applyPreset/blendPresets, before live writes.
    float parameterBaselineValue(std::size_t i) const {
        return _baselineValues.at(i);
    }

private:
    std::vector<PuppetParameter2D> _parameters;
    std::vector<PuppetLayer2D> _layers;
    std::vector<PuppetPreset2D> _presets;
    std::vector<std::int32_t> _parentIndices;
    std::vector<float> _values;
    std::vector<float> _baselineValues;
};

} // namespace ayt::ay2d
