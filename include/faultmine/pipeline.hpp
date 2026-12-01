#pragma once

#include "faultmine/genome.hpp"
#include "faultmine/image.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {

enum class PipelineErrorCode {
    invalid_source,
    invalid_genome,
    unknown_executor,
    invalid_parameter,
    execution_failed,
};

struct PipelineError {
    PipelineErrorCode code{PipelineErrorCode::execution_failed};
    std::size_t operator_index{};
    std::string operator_type;
    std::string message;
};

struct RenderResult {
    std::optional<ImageBuffer> image;
    std::optional<PipelineError> error;

    [[nodiscard]] bool ok() const noexcept {
        return image.has_value() && !error.has_value();
    }
};

// Explicit state retained for one temporal operator between canonical ticks.
// v1 feedback operators use the previous operator output as their state.
struct OperatorTemporalState {
    std::optional<ImageBuffer> previous_output;
    // Renaissance operators retain immutable frames newest first. Sharing
    // avoids copying all previous frames on every tick; state is still private
    // to one operator and rebuilt from frame zero, never process-global.
    std::vector<std::shared_ptr<const ImageBuffer>> history;
};

inline constexpr std::size_t kMaximumTemporalHistoryFrames = 8U;
inline constexpr std::size_t kMaximumOperatorHistoryBytes = 64U * 1024U * 1024U;
inline constexpr std::size_t kMaximumPipelineHistoryBytes = 256U * 1024U * 1024U;
inline constexpr std::uint64_t kMaximumRenaissanceReplayTicks = 4096U;
inline constexpr std::uint64_t kMaximumRenaissancePixelOperatorVisits = 512ULL * 1024ULL * 1024ULL;

using OperatorExecutor = std::optional<std::string> (*)(
    const ImageBuffer& input,
    ImageBuffer& output,
    const OperatorInstance& instance,
    RootSeed root_seed);

using TemporalOperatorExecutor = std::optional<std::string> (*)(
    const ImageBuffer& input,
    ImageBuffer& output,
    const OperatorInstance& instance,
    RootSeed root_seed,
    std::uint64_t frame_index,
    const OperatorTemporalState* previous_state,
    OperatorTemporalState& next_state);

// Optional pure preflight for additive history operators. Reports worst-case
// retained history bytes before replay/allocation begins.
using TemporalHistoryEstimator = std::optional<std::string> (*)(
    const ImageBuffer& input,
    const OperatorInstance& instance,
    std::size_t& bytes);

class FaultRegistry {
public:
    [[nodiscard]] bool register_operator(
        OperatorDescriptor descriptor,
        OperatorExecutor executor,
        std::string* error = nullptr);
    [[nodiscard]] bool register_temporal_operator(
        OperatorDescriptor descriptor,
        TemporalOperatorExecutor executor,
        std::string* error = nullptr,
        bool bounded_replay = false,
        TemporalHistoryEstimator history_estimator = nullptr);

    [[nodiscard]] OperatorRegistry& schema_registry() noexcept;
    [[nodiscard]] const OperatorRegistry& schema_registry() const noexcept;
    [[nodiscard]] OperatorExecutor find_executor(std::string_view type_id) const noexcept;
    [[nodiscard]] TemporalOperatorExecutor find_temporal_executor(std::string_view type_id) const noexcept;
    [[nodiscard]] bool requires_bounded_replay(std::string_view type_id) const noexcept;
    [[nodiscard]] TemporalHistoryEstimator find_history_estimator(std::string_view type_id) const noexcept;

private:
    struct ExecutionEntry {
        std::string type_id;
        OperatorExecutor executor{};
    };
    struct TemporalExecutionEntry {
        std::string type_id;
        TemporalOperatorExecutor executor{};
        bool bounded_replay{};
        TemporalHistoryEstimator history_estimator{};
    };

    OperatorRegistry schemas_;
    std::vector<ExecutionEntry> executions_;
    std::vector<TemporalExecutionEntry> temporal_executions_;
};

[[nodiscard]] RenderResult render_pipeline(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry);

// Canonical temporal entry point. Frame N is rendered by deterministic replay
// from the defined frame-0 state. Checkpoint acceleration may be added later
// only if byte-equivalent to this reference implementation.
[[nodiscard]] RenderResult render_pipeline_at_frame(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry,
    std::uint64_t frame_index);

struct SequenceRenderResult {
    std::uint64_t delivered_frames{};
    bool cancelled{};
    std::optional<PipelineError> error;

    [[nodiscard]] bool ok() const noexcept { return !error.has_value(); }
};

// Replay once through [0,end), delivering [begin,end) in increasing semantic
// order. The callback borrows an immutable image until it returns; false stops
// after that delivered frame. No unbounded frame array or global cache exists.
// This new API admits at most 4096 ticks, including warmup before begin.
[[nodiscard]] SequenceRenderResult render_pipeline_sequence(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry,
    std::uint64_t frame_begin,
    std::uint64_t frame_end_exclusive,
    const std::function<bool(std::uint64_t, const ImageBuffer&)>& on_frame);

}  // namespace faultmine::core
