#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace ayt::ay2d::detail {

inline constexpr std::size_t kMaxEncodedAtlasPageBytes = 16u * 1024u * 1024u;
inline constexpr std::size_t kMaxEncodedAtlasSetBytes = 64u * 1024u * 1024u;
inline constexpr std::uint64_t kMaxDecodedAtlasPageBytes = 128ull * 1024 * 1024;
inline constexpr std::uint64_t kMaxDecodedAtlasSetBytes = 256ull * 1024 * 1024;

inline bool hasAtlasPngExtension(const std::filesystem::path& path)
{
    const auto extension = path.extension().native();
    return extension.size() == 4 && extension[0] == '.'
        && (extension[1] == 'p' || extension[1] == 'P')
        && (extension[2] == 'n' || extension[2] == 'N')
        && (extension[3] == 'g' || extension[3] == 'G');
}

} // namespace ayt::ay2d::detail
