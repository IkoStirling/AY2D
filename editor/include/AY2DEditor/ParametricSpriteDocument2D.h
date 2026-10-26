#pragma once

#include <AY2D/ParametricSpriteRig2D.h>
#include <string>

namespace ayt::ay2d::editor {

/// Strict version-1/2/3/4 authoring JSON; saves version 4 with layer parents,
/// parameter-selected texture variants and named partial parameter presets.
/// Texture paths are project-relative.
/// Parsing validates a complete candidate and preserves the previous rig on
/// error. The current runtime parameter values are not serialized.
bool loadParametricSpriteDocument2D(const std::string& json,
                                    ParametricSpriteRig2D& rig,
                                    std::string& error);
bool saveParametricSpriteDocument2D(const ParametricSpriteRig2D& rig,
                                    std::string& json,
                                    std::string& error);

} // namespace ayt::ay2d::editor
