#include <AY2D/LipSyncTrack2D.h>

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace ayt::ay2d {
namespace {
using Json = nlohmann::json;
constexpr std::size_t maxJson = 64u * 1024u * 1024u;
// Up to two ordered 100k input tracks may split into 400001 output ranges.
constexpr std::size_t maxIntervals = 400001u;

bool fail(std::string* error, std::string_view reason) {
    if (error) *error = reason;
    return false;
}

std::uint64_t natural(const Json& value, std::uint64_t min, std::uint64_t max) {
    if (!value.is_number_integer() || (!value.is_number_unsigned() && value.get<std::int64_t>() < 0))
        throw std::invalid_argument("Expected a non-negative integer");
    const auto number = value.get<std::uint64_t>();
    if (number < min || number > max) throw std::invalid_argument("Integer outside bounds");
    return number;
}

std::array<int, 2> point(const Json& value, int min) {
    if (!value.is_array() || value.size() != 2) throw std::invalid_argument("Expected a coordinate pair");
    std::array<int, 2> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto& member = value.at(i);
        if (!member.is_number_integer() ||
            (member.is_number_unsigned() && member.get<std::uint64_t>() > 8192))
            throw std::invalid_argument("Invalid coordinate");
        const auto number = member.get<std::int64_t>();
        if (number < min || number > 8192) throw std::invalid_argument("Coordinate outside bounds");
        result[i] = static_cast<int>(number);
    }
    return result;
}

bool relativePath(std::string_view text) {
    if (text.empty() || text.find_first_of("\\:") != text.npos || text.find('\0') != text.npos)
        return false;
    while (true) {
        const auto separator = text.find('/');
        const auto part = text.substr(0, separator);
        if (part.empty() || part == "." || part == "..") return false;
        if (separator == text.npos) return true;
        text.remove_prefix(separator + 1);
    }
}

std::string assetPath(const Json& value, std::string_view extension) {
    auto result = value.get<std::string>();
    const auto dot = result.find_last_of('.');
    auto suffix = dot == result.npos ? std::string{} : result.substr(dot);
    std::transform(suffix.begin(), suffix.end(), suffix.begin(), [](unsigned char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : static_cast<char>(c);
    });
    if (!relativePath(result) || suffix != extension) throw std::invalid_argument("Invalid bundle asset path");
    return result;
}

std::uint64_t divideUp(std::uint64_t n, std::uint64_t d) {
    return n / d + (n % d != 0);
}

void append(std::vector<LipSyncInterval2D>& output, LipSyncInterval2D item) {
    if (item.startUs == item.endUs) return;
    if (!output.empty() && output.back().mouth == item.mouth && output.back().endUs == item.startUs)
        output.back().endUs = item.endUs;
    else
        output.push_back(item);
}
} // namespace

const LipSyncMouth2D* LipSyncTrack2D::sample(std::int64_t timeUs) const noexcept {
    if (_mouths.empty()) return nullptr;
    if (timeUs < 0 || static_cast<std::uint64_t>(timeUs) >= _durationUs) return &_mouths[_rest];
    const auto time = static_cast<std::uint64_t>(timeUs);
    const auto found = std::upper_bound(_intervals.begin(), _intervals.end(), time,
        [](std::uint64_t t, const LipSyncInterval2D& interval) { return t < interval.endUs; });
    return &_mouths[found->mouth];
}

const LipSyncMouth2D* LipSyncTrack2D::sampleAt(double positionSeconds, double startSeconds) const noexcept {
    const auto relative = (positionSeconds - startSeconds) * 1000000.0;
    if (!std::isfinite(relative) || relative < 0 || relative >= static_cast<double>(_durationUs))
        return sample(-1);
    // Comparing the reconstructed boundary in host time avoids cancellation
    // when the cue starts far into the sequence.
    const auto rounded = std::round(relative);
    const auto boundary = startSeconds + rounded / 1000000.0;
    const auto time = positionSeconds == boundary ? rounded : relative;
    return sample(static_cast<std::int64_t>(time));
}

bool LipSyncTrack2D::assign(std::uint64_t startUs, std::uint64_t endUs, std::uint32_t mouth) {
    if (startUs >= endUs || endUs > _durationUs || mouth >= _mouths.size()) return false;
    std::vector<LipSyncInterval2D> next;
    next.reserve(_intervals.size() + 2);
    for (const auto& interval : _intervals) {
        if (interval.endUs <= startUs || interval.startUs >= endUs) {
            append(next, interval);
            continue;
        }
        if (interval.startUs < startUs) append(next, {interval.startUs, startUs, interval.mouth});
        append(next, {std::max(interval.startUs, startUs), std::min(interval.endUs, endUs), mouth});
        if (interval.endUs > endUs) append(next, {endUs, interval.endUs, interval.mouth});
    }
    if (next.size() > maxIntervals) return false;
    _intervals.swap(next);
    return true;
}

bool decodeLipSyncTrack2D(std::string_view text, LipSyncTrack2D& output, std::string* error) {
    if (text.empty() || text.size() > maxJson) return fail(error, "Invalid lip sync JSON size");
    try {
        const auto document = Json::parse(text.begin(), text.end());
        if (document.at("format") != "AliyatLipSyncTrack" ||
            natural(document.at("schemaVersion"), 1, 1) != 1 || document.at("timeUnit") != "us")
            return fail(error, "Expected AliyatLipSyncTrack v1 with microsecond timestamps");
        LipSyncTrack2D candidate;
        candidate._canvas = point(document.at("canvas"), 1);
        candidate._anchor = point(document.at("anchor"), -8192);
        const auto& audio = document.at("audio");
        candidate._audio = {assetPath(audio.at("path"), ".wav"), audio.at("pcmSha256").get<std::string>(),
            natural(audio.at("sourceStartFrame"), 0, 2147483647),
            natural(audio.at("sourceFrameCount"), 1, 2147483647),
            static_cast<std::uint32_t>(natural(audio.at("sampleRate"), 1, 384000)),
            static_cast<std::uint32_t>(natural(audio.at("channels"), 1, 2))};
        const auto& info = candidate._audio;
        if (info.pcmSha256.size() != 64 || info.pcmSha256.find_first_not_of("0123456789abcdef") != std::string::npos)
            return fail(error, "Invalid PCM checksum");
        candidate._durationUs = divideUp(info.sourceFrameCount * 1000000, info.sampleRate);
        if (natural(document.at("durationUs"), 1, candidate._durationUs) != candidate._durationUs)
            return fail(error, "Duration does not match the WAV sample range");
        const auto& fps = document.at("fps");
        const auto numerator = natural(fps.at("numerator"), 1, 999999999);
        const auto denominator = natural(fps.at("denominator"), 1, 999999999);
        if (numerator < denominator || numerator > denominator * 120) return fail(error, "Invalid frame rate");
        candidate._fps = {static_cast<std::uint32_t>(numerator), static_cast<std::uint32_t>(denominator)};
        candidate._frameCount = natural(document.at("frameCount"), 1, std::numeric_limits<std::uint64_t>::max());
        if (candidate._frameCount != divideUp(info.sourceFrameCount * numerator, info.sampleRate * denominator))
            return fail(error, "Frame count does not match the WAV sample range");

        const auto& mouths = document.at("mouths");
        if (!mouths.is_object() || mouths.empty() || mouths.size() > 32)
            return fail(error, "A track must have between 1 and 32 mouth poses");
        for (const auto& [id, pose] : mouths.items()) {
            if (id.empty() || id.size() > 64 ||
                id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos)
                return fail(error, "Invalid mouth ID");
            candidate._mouths.push_back({id, assetPath(pose.at("path"), ".png"), point(pose.at("pivot"), -8192)});
        }
        const auto mouthIndex = [&](const Json& id) {
            const auto& key = id.get_ref<const std::string&>();
            const auto found = std::lower_bound(candidate._mouths.begin(), candidate._mouths.end(), key,
                [](const LipSyncMouth2D& item, const std::string& name) { return item.id < name; });
            if (found == candidate._mouths.end() || found->id != key) throw std::invalid_argument("Unknown mouth ID");
            return static_cast<std::uint32_t>(found - candidate._mouths.begin());
        };
        candidate._rest = mouthIndex(document.at("restMouthId"));
        const auto& intervals = document.at("intervals");
        if (!intervals.is_array() || intervals.empty() || intervals.size() > maxIntervals)
            return fail(error, "Invalid interval count");
        candidate._intervals.reserve(intervals.size());
        std::uint64_t previous = 0;
        for (const auto& row : intervals) {
            const auto start = natural(row.at("startUs"), 0, candidate._durationUs - 1);
            const auto end = natural(row.at("endUs"), start + 1, candidate._durationUs);
            if (start != previous) return fail(error, "Expected contiguous non-overlapping mouth intervals");
            append(candidate._intervals, {start, end, mouthIndex(row.at("mouthId"))});
            previous = end;
        }
        if (previous != candidate._durationUs) return fail(error, "Mouth track must cover the complete WAV");
        output = std::move(candidate);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        return fail(error, exception.what());
    }
}

std::filesystem::path resolveLipSyncAsset2D(const std::filesystem::path& manifest, std::string_view relative) {
    if (!relativePath(relative)) return {};
    std::error_code error;
    const auto source = std::filesystem::canonical(manifest, error);
    if (error) return {};
    const auto root = source.parent_path();
    const auto target = std::filesystem::canonical(root / std::filesystem::u8path(relative), error);
    if (error || !std::filesystem::is_regular_file(target, error)) return {};
    const auto local = target.lexically_relative(root);
    if (local.empty() || local.is_absolute() || *local.begin() == "..") return {};
    return target;
}

bool loadLipSyncTrack2D(const std::filesystem::path& manifest, LipSyncTrack2D& output, std::string* error) {
    std::error_code fsError;
    const auto size = std::filesystem::file_size(manifest, fsError);
    if (fsError || size == 0 || size > maxJson) return fail(error, "Cannot open lip sync manifest");
    std::string text(static_cast<std::size_t>(size), '\0');
    std::ifstream input(manifest, std::ios::binary);
    if (!input.read(text.data(), static_cast<std::streamsize>(text.size())))
        return fail(error, "Cannot read lip sync manifest");
    LipSyncTrack2D candidate;
    if (!decodeLipSyncTrack2D(text, candidate, error)) return false;
    if (resolveLipSyncAsset2D(manifest, candidate.audio().path).empty())
        return fail(error, "Missing WAV or WAV lies outside the bundle");
    for (const auto& mouth : candidate.mouths()) {
        if (resolveLipSyncAsset2D(manifest, mouth.path).empty())
            return fail(error, "Missing mouth PNG or PNG lies outside the bundle");
    }
    output = std::move(candidate);
    return true;
}

std::string encodeLipSyncTrack2D(const LipSyncTrack2D& track) {
    if (track._mouths.empty()) return {};
    auto mouths = Json::object();
    for (const auto& mouth : track._mouths) mouths[mouth.id] = {{"path", mouth.path}, {"pivot", mouth.pivot}};
    auto intervals = Json::array();
    for (const auto& interval : track._intervals) {
        intervals.push_back({{"startUs", interval.startUs}, {"endUs", interval.endUs},
            {"mouthId", track._mouths[interval.mouth].id}});
    }
    const auto& audio = track._audio;
    const Json document = {
        {"format", "AliyatLipSyncTrack"}, {"schemaVersion", 1}, {"timeUnit", "us"},
        {"canvas", track._canvas}, {"anchor", track._anchor}, {"durationUs", track._durationUs},
        {"restMouthId", track._mouths[track._rest].id}, {"mouths", std::move(mouths)}, {"intervals", std::move(intervals)},
        {"fps", {{"numerator", track._fps[0]}, {"denominator", track._fps[1]}}}, {"frameCount", track._frameCount},
        {"audio", {{"path", audio.path}, {"pcmSha256", audio.pcmSha256}, {"sampleRate", audio.sampleRate},
            {"channels", audio.channels}, {"sourceStartFrame", audio.sourceStartFrame}, {"sourceFrameCount", audio.sourceFrameCount}}},
        {"media", Json::object()}
    };
    return document.dump(2) + "\n";
}
} // namespace ayt::ay2d
