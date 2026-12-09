#pragma once
#include "faultmine/research_io.hpp"
#include "faultmine/source_provenance.hpp"
#include <functional>
#include <optional>
namespace faultmine::research {
struct ScoreReviewRequest {
    std::filesystem::path directory;
    std::uint64_t frame_begin{},frame_end_exclusive{};
    WriteMode mode{WriteMode::create};
    std::uint64_t maximum_output_bytes{256ULL*1024U*1024U};
    std::uint64_t stop_after{512U};
    const GeneratedSourceProvenance* source_provenance{};
    const core::ScoreTrajectoryDerivation* trajectory{};
    const ManualScoreOrigin* manual_origin{};
};
struct ScoreReviewResult {
    std::uint64_t delivered_frames{};
    bool complete{},cancelled{};
    std::optional<std::string> error;
    [[nodiscard]] bool ok() const noexcept { return !error.has_value(); }
};
// Shared by the native score viewer and headless exporter. Each output is the
// reference CPU replay with a whole-score receipt. Verify is read-only; resume
// compares every existing byte and never accepts a cache in place of replay.
[[nodiscard]] ScoreReviewResult export_score_review(
    const core::Score& score,std::span<const core::ImageBuffer> sources,
    const core::FaultRegistry& registry,const ScoreReviewRequest& request,
    const std::function<bool(std::uint64_t,const core::ScoreFrameReceipt&)>& on_frame={});
}
