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

struct ScoreBundle {
    core::Score score;
    std::vector<core::ImageBuffer> sources;
    std::filesystem::path score_path;
    std::optional<core::ScoreTrajectoryDerivation> trajectory;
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
    const core::ScoreTrajectoryDerivation* trajectory = nullptr);

// A canonical derivation sidecar sits beside the ordinary score. Its filename
// is derived locally; every retained parent and recipe is replayed on load.
[[nodiscard]] std::filesystem::path score_trajectory_path(const std::filesystem::path& score_path);

}  // namespace faultmine::research
