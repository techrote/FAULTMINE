#include "faultmine/pipeline.hpp"

#include <utility>
#include <vector>

namespace faultmine::core {
namespace {

[[nodiscard]] std::optional<PipelineError> validate_output(
    const ImageBuffer& output,
    const ImageBuffer& source,
    const std::size_t index,
    const OperatorInstance& instance) {
    if (const auto image_error = validate_canonical_image(output); image_error.has_value()) {
        return PipelineError{
            PipelineErrorCode::execution_failed,
            index,
            instance.type_id,
            "operator returned an invalid canonical image: " + image_error->message};
    }
    if (output.width != source.width || output.height != source.height || output.format != source.format) {
        return PipelineError{
            PipelineErrorCode::execution_failed,
            index,
            instance.type_id,
            "FM-003 starter operators must preserve canonical image dimensions and format"};
    }
    return std::nullopt;
}

}  // namespace

bool FaultRegistry::register_operator(
    OperatorDescriptor descriptor,
    const OperatorExecutor executor,
    std::string* error) {
    if (executor == nullptr) {
        if (error != nullptr) {
            *error = "operator executor must not be null";
        }
        return false;
    }

    const std::string type_id = descriptor.type_id;
    if (!schemas_.register_operator(std::move(descriptor), error)) {
        return false;
    }
    executions_.push_back(ExecutionEntry{type_id, executor});
    return true;
}

bool FaultRegistry::register_temporal_operator(
    OperatorDescriptor descriptor,
    const TemporalOperatorExecutor executor,
    std::string* error,
    const bool bounded_replay,
    const TemporalHistoryEstimator history_estimator) {
    if (executor == nullptr) {
        if (error != nullptr) {
            *error = "temporal operator executor must not be null";
        }
        return false;
    }

    const std::string type_id = descriptor.type_id;
    if (!schemas_.register_operator(std::move(descriptor), error)) {
        return false;
    }
    temporal_executions_.push_back(TemporalExecutionEntry{type_id, executor, bounded_replay, history_estimator});
    return true;
}

OperatorRegistry& FaultRegistry::schema_registry() noexcept {
    return schemas_;
}

const OperatorRegistry& FaultRegistry::schema_registry() const noexcept {
    return schemas_;
}

OperatorExecutor FaultRegistry::find_executor(const std::string_view type_id) const noexcept {
    for (const ExecutionEntry& entry : executions_) {
        if (entry.type_id == type_id) {
            return entry.executor;
        }
    }
    return nullptr;
}

TemporalOperatorExecutor FaultRegistry::find_temporal_executor(const std::string_view type_id) const noexcept {
    for (const TemporalExecutionEntry& entry : temporal_executions_) {
        if (entry.type_id == type_id) {
            return entry.executor;
        }
    }
    return nullptr;
}

bool FaultRegistry::requires_bounded_replay(const std::string_view type_id) const noexcept {
    for (const TemporalExecutionEntry& entry : temporal_executions_) {
        if (entry.type_id == type_id) return entry.bounded_replay;
    }
    return false;
}

TemporalHistoryEstimator FaultRegistry::find_history_estimator(const std::string_view type_id) const noexcept {
    for (const TemporalExecutionEntry& entry : temporal_executions_) {
        if (entry.type_id == type_id) return entry.history_estimator;
    }
    return nullptr;
}

RenderResult render_pipeline(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry) {
    return render_pipeline_at_frame(source, genome, registry, 0U);
}

namespace {

RenderResult replay_frames(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry,
    const std::uint64_t frame_index,
    const std::uint64_t delivery_begin,
    const std::function<bool(std::uint64_t, const ImageBuffer&)>& on_frame,
    const bool bounded_sequence) {
    if (const auto source_error = validate_canonical_image(source); source_error.has_value()) {
        return RenderResult{
            std::nullopt,
            PipelineError{PipelineErrorCode::invalid_source, 0U, {}, source_error->message}};
    }

    if (const auto genome_error = validate_genome(genome, registry.schema_registry()); genome_error.has_value()) {
        return RenderResult{
            std::nullopt,
            PipelineError{
                PipelineErrorCode::invalid_genome,
                0U,
                {},
                genome_error->path + ": " + genome_error->message}};
    }

    bool bounded_replay = bounded_sequence;
    std::uint64_t enabled_count = 0U;
    for (const auto& instance : genome.operators) {
        if (!instance.enabled) continue;
        ++enabled_count;
        bounded_replay = bounded_replay || registry.requires_bounded_replay(instance.type_id);
    }
    if (bounded_replay) {
        const std::uint64_t pixels = source.bytes.size() / 4U;
        const std::uint64_t work_units = enabled_count == 0U ? 1U : enabled_count;
        if (frame_index >= kMaximumRenaissanceReplayTicks ||
            pixels > kMaximumRenaissancePixelOperatorVisits / work_units / (frame_index + 1U)) {
            return RenderResult{std::nullopt, PipelineError{
                PipelineErrorCode::execution_failed, 0U, {},
                "renaissance temporal replay exceeds 4096 ticks or 512 Mi pixel-operator visits; reduce frame, source size, or stack length"}};
        }
        std::size_t estimated_history = 0U;
        for (std::size_t index = 0U; index < genome.operators.size(); ++index) {
            const auto& instance = genome.operators[index];
            if (!instance.enabled) continue;
            const auto estimator = registry.find_history_estimator(instance.type_id);
            std::size_t required = 0U;
            if (estimator != nullptr) {
                if (const auto error = estimator(source, instance, required); error) {
                    return RenderResult{std::nullopt, PipelineError{
                        PipelineErrorCode::invalid_parameter, index, instance.type_id, *error}};
                }
            } else if (registry.find_temporal_executor(instance.type_id) != nullptr) {
                // Legacy temporal executors have at most one previous output.
                // In mixed stacks reserve it conservatively, including signal
                // operators, rather than omit old feedback from the ceiling.
                required = source.bytes.size();
            }
            if (required > kMaximumPipelineHistoryBytes - estimated_history) {
                return RenderResult{std::nullopt, PipelineError{
                    PipelineErrorCode::execution_failed, index, instance.type_id,
                    "aggregate temporal history exceeds 256 MiB; reduce source dimensions or history depths"}};
            }
            estimated_history += required;
        }
    }
    std::vector<std::optional<OperatorTemporalState>> temporal_state(genome.operators.size());
    std::size_t history_bytes = 0U;

    for (std::uint64_t frame = 0U;; ++frame) {
        ImageBuffer current = source;

        for (std::size_t index = 0U; index < genome.operators.size(); ++index) {
            const OperatorInstance& instance = genome.operators[index];
            if (!instance.enabled) {
                continue;
            }

            ImageBuffer output;
            if (const TemporalOperatorExecutor temporal = registry.find_temporal_executor(instance.type_id);
                temporal != nullptr) {
                OperatorTemporalState next_state;
                const OperatorTemporalState* previous =
                    temporal_state[index].has_value() ? &*temporal_state[index] : nullptr;
                const auto execution_error = temporal(
                    current,
                    output,
                    instance,
                    genome.root_seed,
                    frame,
                    previous,
                    next_state);
                if (execution_error.has_value()) {
                    return RenderResult{
                        std::nullopt,
                        PipelineError{
                            PipelineErrorCode::invalid_parameter,
                            index,
                            instance.type_id,
                            *execution_error}};
                }
                if (const auto output_error = validate_output(output, source, index, instance);
                    output_error.has_value()) {
                    return RenderResult{std::nullopt, output_error};
                }
                const auto& history = next_state.history;
                if (history.size() > kMaximumTemporalHistoryFrames ||
                    (!history.empty() && source.bytes.size() > kMaximumOperatorHistoryBytes / history.size())) {
                    return RenderResult{std::nullopt, PipelineError{
                        PipelineErrorCode::execution_failed, index, instance.type_id,
                        "temporal operator history exceeds 8 frames or 64 MiB"}};
                }
                for (const auto& retained : history) {
                    if (!retained || validate_output(*retained, source, index, instance).has_value()) {
                        return RenderResult{std::nullopt, PipelineError{
                            PipelineErrorCode::execution_failed, index, instance.type_id,
                            "temporal history contains an invalid canonical frame"}};
                    }
                }
                const std::size_t old_frames = previous == nullptr ? 0U : previous->history.size() +
                    (bounded_replay && previous->previous_output.has_value() ? 1U : 0U);
                const std::size_t next_frames = history.size() +
                    (bounded_replay && next_state.previous_output.has_value() ? 1U : 0U);
                const std::size_t old_bytes = old_frames * source.bytes.size();
                const std::size_t next_bytes = next_frames * source.bytes.size();
                history_bytes -= old_bytes;
                if (next_bytes > kMaximumPipelineHistoryBytes - history_bytes) {
                    return RenderResult{std::nullopt, PipelineError{
                        PipelineErrorCode::execution_failed, index, instance.type_id,
                        "aggregate temporal history exceeds 256 MiB; reduce source dimensions or history depths"}};
                }
                history_bytes += next_bytes;
                temporal_state[index] = std::move(next_state);
                current = std::move(output);
                continue;
            }

            const OperatorExecutor executor = registry.find_executor(instance.type_id);
            if (executor == nullptr) {
                return RenderResult{
                    std::nullopt,
                    PipelineError{
                        PipelineErrorCode::unknown_executor,
                        index,
                        instance.type_id,
                        "validated operator has no registered executor"}};
            }

            const auto execution_error = executor(current, output, instance, genome.root_seed);
            if (execution_error.has_value()) {
                return RenderResult{
                    std::nullopt,
                    PipelineError{
                        PipelineErrorCode::invalid_parameter,
                        index,
                        instance.type_id,
                        *execution_error}};
            }
            if (const auto output_error = validate_output(output, source, index, instance);
                output_error.has_value()) {
                return RenderResult{std::nullopt, output_error};
            }
            current = std::move(output);
        }

        if (on_frame && frame >= delivery_begin && !on_frame(frame, current)) {
            return RenderResult{std::move(current), std::nullopt};
        }
        if (frame == frame_index) {
            return RenderResult{std::move(current), std::nullopt};
        }
    }
}

}  // namespace

RenderResult render_pipeline_at_frame(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry,
    const std::uint64_t frame_index) {
    return replay_frames(source, genome, registry, frame_index, frame_index, {}, false);
}

SequenceRenderResult render_pipeline_sequence(
    const ImageBuffer& source,
    const Genome& genome,
    const FaultRegistry& registry,
    const std::uint64_t frame_begin,
    const std::uint64_t frame_end_exclusive,
    const std::function<bool(std::uint64_t, const ImageBuffer&)>& on_frame) {
    SequenceRenderResult result;
    if (!on_frame || frame_begin >= frame_end_exclusive || frame_end_exclusive > kMaximumRenaissanceReplayTicks) {
        result.error = PipelineError{PipelineErrorCode::invalid_parameter, 0U, {},
            "sequence requires a callback and 0 <= begin < end <= 4096"};
        return result;
    }
    const auto rendered = replay_frames(source, genome, registry, frame_end_exclusive - 1U, frame_begin,
        [&](const std::uint64_t frame, const ImageBuffer& image) {
            ++result.delivered_frames;
            if (!on_frame(frame, image)) { result.cancelled = true; return false; }
            return true;
        }, true);
    result.error = rendered.error;
    return result;
}

}  // namespace faultmine::core
