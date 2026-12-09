#pragma once

#include "faultmine/image.hpp"
#include "faultmine/score.hpp"
#include "faultmine/score_trajectory.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::research {

inline constexpr std::size_t kMaximumBmpBytes = 64U * 1024U * 1024U;
enum class WriteMode { create, resume, verify };

// Physical access only: Windows absolute, normalized extended-length Unicode paths.
// Logical document/source path serialization is unchanged; POSIX paths pass through.
[[nodiscard]] std::filesystem::path filesystem_path(const std::filesystem::path& path);

// Checked BITMAPV4 adapter. Normalized RGBA8 pixels remain identity authority.
// The old R1 foundry adapter and its 4MP admission remain unchanged.
[[nodiscard]] std::string encode_bmp(const core::ImageBuffer& image);
[[nodiscard]] core::ImageBuffer decode_bmp(std::string_view bytes);
[[nodiscard]] std::string read_file(const std::filesystem::path& path, std::size_t ceiling);
[[nodiscard]] core::ImageBuffer load_bmp(const std::filesystem::path& path);
[[nodiscard]] std::string path_utf8(const std::filesystem::path& path);
void write_file(const std::filesystem::path& path, std::string_view bytes, WriteMode mode);

// Explicit replacement for a progress checkpoint owned by the current tool.
// Callers validate an existing checkpoint before authorizing replacement.
void replace_checkpoint(const std::filesystem::path& path, std::string_view bytes);

inline constexpr std::size_t kMaximumManualScoreAncestors = 8U;
inline constexpr std::size_t kMaximumManualScoreOriginBytes = 16U * 1024U * 1024U;
struct ManualScoreAncestor {
    core::Score score;
    std::optional<core::ScoreTrajectoryDerivation> trajectory;
};
struct ManualScoreOrigin {
    // Oldest to immediate parent. Explicit manual continuation, not an
    // invented deterministic mutation/crossover recipe.
    std::vector<ManualScoreAncestor> ordered_ancestors;
};
[[nodiscard]] std::optional<std::string> validate_manual_score_origin(
    const core::Score& child, const ManualScoreOrigin& origin, const core::FaultRegistry& registry);
[[nodiscard]] std::string serialize_manual_score_origin(
    const core::Score& child, const ManualScoreOrigin& origin);
[[nodiscard]] std::size_t manual_score_origin_payload_bytes(
    const core::Score& child, const ManualScoreOrigin& origin);
[[nodiscard]] std::filesystem::path manual_score_origin_path(const std::filesystem::path& score_path);
[[nodiscard]] std::filesystem::path manual_score_parent_path(const std::filesystem::path& score_path, std::size_t index);

struct ScoreBundle {
    core::Score score;
    std::vector<core::ImageBuffer> sources;
    std::filesystem::path score_path;
    std::optional<core::ScoreTrajectoryDerivation> trajectory;
    std::optional<ManualScoreOrigin> manual_origin;
};

// A .fmscore is exactly the strict canonical score. Its materialized sources
// are siblings under sources/<normalized-identity>.bmp. No stored pathname
// can redirect a source, and all identities are checked before replay.
[[nodiscard]] ScoreBundle load_score_bundle(
    const std::filesystem::path& score_path, const core::FaultRegistry& registry);
void save_score_bundle(
    const std::filesystem::path& score_path, const core::Score& score,
    std::span<const core::ImageBuffer> sources, const core::FaultRegistry& registry,
    WriteMode mode = WriteMode::create,
    const core::ScoreTrajectoryDerivation* trajectory = nullptr,
    const ManualScoreOrigin* manual_origin = nullptr);

// A canonical derivation sidecar sits beside the ordinary score. Its filename
// is derived locally; every retained parent and recipe is replayed on load.
[[nodiscard]] std::filesystem::path score_trajectory_path(const std::filesystem::path& score_path);

}  // namespace faultmine::research
