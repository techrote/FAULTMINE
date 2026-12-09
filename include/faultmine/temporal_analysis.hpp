#pragma once

#include "faultmine/image.hpp"
#include "faultmine/sha256.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {

// Measurement only: no genome, renderer, existing descriptor or mutation
// policy changes. All observations are full-resolution canonical RGBA8.
inline constexpr std::uint32_t kTemporalAnalysisVersion = 1U;
inline constexpr std::size_t kMaximumTemporalAnalysisBytes = 64U * 1024U * 1024U;
inline constexpr std::size_t kMaximumTemporalAnalysisJsonBytes = 4U * 1024U * 1024U;
inline constexpr std::uint64_t kMaximumTemporalAnalysisFrames = 4096U;
inline constexpr std::uint64_t kMaximumTemporalAnalysisPixelFrames = 512ULL * 1024ULL * 1024ULL;

struct TemporalAnalysisSpec {
    std::uint64_t frame_begin{};
    std::uint64_t frame_end_exclusive{96U};
    std::uint32_t recurrence_lag{4U}; // Exact luminance recurrence, 1..8 ticks.
    std::uint32_t change_threshold{8U}; // max RGB byte difference, 1..255.
    std::uint32_t edge_threshold{16U}; // Reference luminance edge, 1..255.
    std::uint32_t phase_threshold{8192U}; // Damage-occupancy jump, 1..65535.
    std::size_t maximum_memory_bytes{kMaximumTemporalAnalysisBytes};
    bool operator==(const TemporalAnalysisSpec&) const = default;
};

enum class TemporalMetric : std::uint8_t {
    motion_energy, changed_occupancy, damage_occupancy, persistence,
    propagation, recovery, recurrence, colour_drift, structural_survival,
    instability, reference_similarity, alpha_motion, phase_delta, count,
};
inline constexpr std::size_t kTemporalMetricCount = static_cast<std::size_t>(TemporalMetric::count);
[[nodiscard]] std::string_view temporal_metric_name(TemporalMetric metric) noexcept;

struct TemporalMetricValue {
    std::uint32_t value{}; // 0..65535. Zero does not mean unavailable.
    bool available{};
    bool operator==(const TemporalMetricValue&) const = default;
};
struct TemporalMetricSummary {
    std::uint64_t samples{};
    std::uint32_t mean{}, minimum{}, maximum{};
    bool operator==(const TemporalMetricSummary&) const = default;
};
struct TemporalFrameObservation {
    std::uint64_t frame{};
    Sha256Digest output_identity{}; // Existing normalized RGBA8 image digest.
    std::array<TemporalMetricValue, kTemporalMetricCount> metrics{};
    bool phase_event{};
    bool operator==(const TemporalFrameObservation&) const = default;
};
struct TemporalAnalysisMemory {
    std::size_t retained_image_bytes{}; // Initial/previous RGB(A), luma ring, mask.
    std::size_t working_image_bytes{}; // Current luma and current damage mask.
    std::size_t frame_record_bytes{}; // Entire finite record capacity, preallocated.
    std::size_t fixed_workspace_bytes{}; // Conservative fixed control/hash allowance.
    std::size_t serialization_bytes{}; // One bounded JSON result, including its terminator.
    std::size_t caller_input_bytes{}; // One immutable caller-owned canonical frame.
    std::size_t peak_bytes{}; // Sum of all above; enforced before pixel allocation.
    std::size_t limit_bytes{};
    bool operator==(const TemporalAnalysisMemory&) const = default;
};
struct TemporalAnalysisReport {
    std::uint32_t version{kTemporalAnalysisVersion};
    std::uint32_t width{}, height{};
    TemporalAnalysisSpec spec;
    TemporalAnalysisMemory memory;
    bool complete{};
    std::uint64_t phase_events{};
    std::array<TemporalMetricSummary, kTemporalMetricCount> summary{};
    std::vector<TemporalFrameObservation> frames;
};

class TemporalAnalyzer;
struct TemporalAnalysisCreateResult {
    std::unique_ptr<TemporalAnalyzer> analyzer;
    std::optional<std::string> error;
    [[nodiscard]] bool ok() const noexcept { return analyzer != nullptr && !error.has_value(); }
};
// Non-mutating admission, useful before allocating an independent replay cursor.
[[nodiscard]] std::optional<std::string> estimate_temporal_analysis_memory(
    std::uint32_t width, std::uint32_t height, const TemporalAnalysisSpec& spec,
    TemporalAnalysisMemory& memory);

class TemporalAnalyzer {
public:
    ~TemporalAnalyzer();
    TemporalAnalyzer(const TemporalAnalyzer&) = delete;
    TemporalAnalyzer& operator=(const TemporalAnalyzer&) = delete;
    // Requires each semantic frame in the declared range exactly once, in order.
    // Invalid dimensions/stride/frame leave prior observations/state unchanged.
    // Partial reports remain explicit and inspectable after cancellation.
    [[nodiscard]] std::optional<std::string> observe(std::uint64_t frame, const ImageBuffer& image);
    [[nodiscard]] const TemporalAnalysisReport& report() const noexcept;
    // Keeps admitted allocations but discards every previous measurement.
    void reset() noexcept;
private:
    struct Impl;
    explicit TemporalAnalyzer(std::unique_ptr<Impl> implementation);
    std::unique_ptr<Impl> impl_;
    friend TemporalAnalysisCreateResult create_temporal_analyzer(
        std::uint32_t, std::uint32_t, const TemporalAnalysisSpec&);
};
[[nodiscard]] TemporalAnalysisCreateResult create_temporal_analyzer(
    std::uint32_t width, std::uint32_t height, const TemporalAnalysisSpec& spec = {});

// Fixed field/metric order, unsigned decimal, lowercase pixel digests and one
// final LF. Its one output buffer is included in admitted peak memory.
// Unavailable metrics are null with explicit sample counts. Names
// the complete observation range and every observed image. No filesystem I/O,
// implicit replay, aesthetic score or authority over pixels.
[[nodiscard]] std::string serialize_temporal_analysis(const TemporalAnalysisReport& report);

} // namespace faultmine::core
