#pragma once

#include <AY2D/ActionClip2D.h>
#include <string>

namespace ayt::ay2d::editor {

/// Versioned UTF-8 JSON interchange for action clips. Parsing is transactional:
/// an invalid document leaves the caller's library unchanged.
[[nodiscard]] bool loadActionClipDocument2D(const std::string& json,
                                            ActionLibrary2D& library,
                                            std::string& error);
[[nodiscard]] bool saveActionClipDocument2D(const ActionLibrary2D& library,
                                            std::string& json,
                                            std::string& error);

} // namespace ayt::ay2d::editor
