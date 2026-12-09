#pragma once

#include "faultmine/mutation.hpp"
#include "faultmine/pipeline.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {

// Additive authored-sequence contract. Existing genomes, projects and R1
// random-access/streamed pipeline semantics are unchanged.
inline constexpr std::uint32_t kScoreSchemaVersion = 1U;
inline constexpr std::uint32_t kScorePolicyVersion = 1U;
inline constexpr std::size_t kMaximumScoreKeyframes = 64U;
inline constexpr std::size_t kMaximumScoreSources = 64U;
inline constexpr std::size_t kMaximumScoreCues = 256U;
inline constexpr std::size_t kMaximumScoreJsonBytes = 8U * 1024U * 1024U;
inline constexpr std::size_t kMaximumScoreSourceBytes = 256U * 1024U * 1024U;
inline constexpr std::size_t kMaximumScoreParameterValues = 65536U;
inline constexpr std::uint64_t kMaximumScoreGenomeByteVisits = 128ULL * 1024ULL * 1024ULL;
inline constexpr std::size_t kMaximumScoreCursorPlanBytes = 16U * 1024U * 1024U;
inline constexpr std::size_t kMaximumScoreCursorPlanOperators = 65536U;
inline constexpr std::size_t kMaximumScoreCursorPlanParameters = 262144U;

enum class ScoreTransition : std::uint8_t { morph, hold };
enum class ScoreSourceMode : std::uint8_t { hold, loop, ping_pong };

struct ScoreSource {
    std::string identity;
    std::uint32_t width{};
    std::uint32_t height{};
    bool operator==(const ScoreSource&) const = default;
};

struct ScoreKeyframe {
    std::uint64_t frame{};
    Genome genome;
    // Applies from this keyframe up to the next. The final keyframe is hold.
    // Morph uses exploration policy 1: rational ranged numeric interpolation,
    // other typed genes and enabled flags switch at the exact halfway point.
    ScoreTransition transition{ScoreTransition::hold};
    bool operator==(const ScoreKeyframe&) const = default;
};

struct ScoreSourceCue {
    std::uint64_t frame{};
    // Ordered indices into Score::sources; repeats are allowed and semantic.
    std::vector<std::uint32_t> source_indices{0U};
    std::uint32_t frames_per_source{1U};
    ScoreSourceMode mode{ScoreSourceMode::hold};
    // A cut restarts only this cue's source cursor. The global operator frame
    // remains N. Reset is explicit; false lets the previous source haunt it.
    bool reset_history{true};
    bool operator==(const ScoreSourceCue&) const = default;
};

struct ScoreResetCue {
    std::uint64_t frame{};
    // Empty means every operator; otherwise these exact instances reset.
    std::vector<InstanceId> operators;
    bool operator==(const ScoreResetCue&) const = default;
};

struct Score {
    std::uint32_t schema_version{kScoreSchemaVersion};
    std::uint32_t policy_version{kScorePolicyVersion};
    std::uint32_t engine_contract_version{kEngineContractVersion};
    std::uint64_t frame_count{1U};
    std::vector<ScoreSource> sources;
    std::vector<ScoreKeyframe> keyframes;
    MutationLocks locks;
    std::vector<ScoreSourceCue> source_cues{ScoreSourceCue{}};
    std::vector<ScoreResetCue> reset_cues;
};

enum class ScoreErrorCode : std::uint8_t {
    invalid_score, invalid_source, invalid_frame, resource_limit, execution_failed,
};

struct ScoreError {
    ScoreErrorCode code{ScoreErrorCode::invalid_score};
    std::string path;
    std::string message;
    std::optional<std::uint64_t> frame_index;
    std::optional<PipelineError> pipeline_error;
};

[[nodiscard]] std::optional<ScoreError> validate_score(
    const Score& score, const OperatorRegistry& registry);
[[nodiscard]] std::optional<ScoreError> validate_score_sources(
    const Score& score, std::span<const ImageBuffer> sources);
[[nodiscard]] std::string serialize_canonical_score(const Score& score);
[[nodiscard]] std::string score_identity_hex(const Score& score);

struct ScoreParseResult {
    std::optional<Score> score;
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept { return score.has_value() && !error.has_value(); }
};
[[nodiscard]] ScoreParseResult parse_score(std::string_view text, const OperatorRegistry& registry);

struct ScoreFramePlan {
    std::uint64_t frame_index{};
    std::size_t source_index{};
    std::uint64_t source_cue_frame{};
    Genome genome;
    bool reset_all_history{};
    std::vector<InstanceId> reset_operators;
};
struct ScoreFramePlanResult {
    std::optional<ScoreFramePlan> plan;
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept { return plan.has_value() && !error.has_value(); }
};
// Inspect the exact ordinary genome/source/reset instruction for global frame
// N. Rendering this genome alone is NOT equivalent to score history replay.
[[nodiscard]] ScoreFramePlanResult evaluate_score_frame(
    const Score& score, const OperatorRegistry& registry, std::uint64_t frame_index);

struct ScoreFrameReceipt {
    std::uint32_t policy_version{kScorePolicyVersion};
    std::string score_identity;
    std::uint64_t frame_index{};
    std::size_t source_index{};
    std::uint64_t source_cue_frame{};
    std::string source_identity;
    std::string genome_identity;
    std::string output_identity;
    std::string frame_identity;
};
[[nodiscard]] std::string serialize_score_frame_receipt(const ScoreFrameReceipt& receipt);

struct ScoreRenderResult {
    std::optional<ImageBuffer> image;
    std::optional<ScoreFrameReceipt> receipt;
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept {
        return image.has_value() && receipt.has_value() && !error.has_value();
    }
};
[[nodiscard]] ScoreRenderResult render_score_at_frame(
    const Score& score, std::span<const ImageBuffer> sources,
    const FaultRegistry& registry, std::uint64_t frame_index);

struct ScoreSequenceResult {
    std::uint64_t delivered_frames{};
    bool cancelled{};
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept { return !error.has_value(); }
};
// Replay 0..end once, carrying bounded histories across compatible keyframes.
// Deliver [begin,end); callback views expire on return. False cancels after the
// current delivered frame. No external/process-global state or retained array
// of sequence outputs is created. All source hashes and request budgets are
// checked before the first operator executes or any callback is delivered.
[[nodiscard]] ScoreSequenceResult render_score_sequence(
    const Score& score, std::span<const ImageBuffer> sources,
    const FaultRegistry& registry, std::uint64_t frame_begin,
    std::uint64_t frame_end_exclusive,
    const std::function<bool(const ScoreFrameReceipt&, const ImageBuffer&)>& on_frame);

class ScoreCursor;
struct ScoreCursorCreateResult {
    std::unique_ptr<ScoreCursor> cursor;
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept { return cursor != nullptr && !error.has_value(); }
};

struct ScoreCursorStats {
    // Nonsemantic diagnostics. Counters saturate rather than wrap.
    std::uint64_t executed_ticks{};
    std::uint64_t history_restarts{};
};

// An acceleration of reference score replay, never another definition of it.
// Owns immutable input snapshots and bounded private histories plus one cached
// output. Single-threaded, non-reentrant. A callback may inspect const getters;
// reentrant render/seek fails and reset during a callback throws logic_error.
class ScoreCursor {
public:
    ~ScoreCursor();
    ScoreCursor(const ScoreCursor&) = delete;
    ScoreCursor& operator=(const ScoreCursor&) = delete;

    [[nodiscard]] const Score& score() const noexcept;
    [[nodiscard]] std::span<const ImageBuffer> sources() const noexcept;
    [[nodiscard]] std::string_view identity() const noexcept;
    [[nodiscard]] const ScoreFramePlan* frame_plan(std::uint64_t frame_index) const noexcept;
    [[nodiscard]] std::optional<std::uint64_t> current_frame() const noexcept;
    [[nodiscard]] ScoreCursorStats stats() const noexcept;
    // Whole source bank + per-instance peak state + transient work + cached
    // output + one returned snapshot. Pixel payload, not process RSS.
    [[nodiscard]] PipelineMemoryEstimate memory_estimate() const noexcept;

    // Clears retained output/history, preserving validated immutable inputs.
    void reset();
    // Forward seeks execute missing ticks; backward seeks replay from zero.
    // Same-frame seek reuses exact cached bytes/receipt. Returned images own
    // their pixels and remain valid after later cursor calls.
    [[nodiscard]] ScoreRenderResult seek(std::uint64_t frame_index);
    [[nodiscard]] ScoreRenderResult next();
    [[nodiscard]] ScoreSequenceResult render_sequence(
        std::uint64_t frame_begin, std::uint64_t frame_end_exclusive,
        const std::function<bool(const ScoreFrameReceipt&, const ImageBuffer&)>& on_frame);

private:
    struct Impl;
    explicit ScoreCursor(std::unique_ptr<Impl> implementation);
    std::unique_ptr<Impl> impl_;
    friend ScoreCursorCreateResult create_score_cursor(Score, std::vector<ImageBuffer>, FaultRegistry);
};

// Full finite duration is preflighted once, including cursor-plan ceilings.
// Passing moved values avoids source-bank copies. Other aliases held by the
// caller cannot mutate the cursor's snapshots. Reference rendering remains
// available for affordable prefixes of scores beyond the cursor's full-score
// work/plan ceiling.
[[nodiscard]] ScoreCursorCreateResult create_score_cursor(
    Score score, std::vector<ImageBuffer> sources, FaultRegistry registry);

}  // namespace faultmine::core
