#include "faultmine/temporal_analysis.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

namespace faultmine::core {
namespace {
constexpr std::size_t kFixedWorkspaceBytes = 8192U;
constexpr std::size_t kFrameRecordAllowanceBytes = 160U;
static_assert(sizeof(TemporalFrameObservation) <= kFrameRecordAllowanceBytes);
constexpr std::array<std::string_view, kTemporalMetricCount> kMetricNames{
    "motion-energy", "changed-occupancy", "damage-occupancy", "persistence",
    "propagation", "recovery", "recurrence", "colour-drift", "structural-survival",
    "instability", "reference-similarity", "alpha-motion", "phase-delta",
};
constexpr std::size_t metric_index(const TemporalMetric metric) noexcept { return static_cast<std::size_t>(metric); }
std::uint64_t difference(const std::uint64_t first, const std::uint64_t second) noexcept {
    return first > second ? first - second : second - first;
}
std::uint32_t scale(const std::uint64_t numerator, const std::uint64_t denominator) noexcept {
    return denominator == 0U ? 0U : static_cast<std::uint32_t>((numerator * 65535U + denominator / 2U) / denominator);
}
std::uint8_t luminance(const std::span<const std::uint8_t> rgba, const std::size_t pixel) noexcept {
    const auto offset = pixel * 4U;
    return static_cast<std::uint8_t>((54U * rgba[offset] + 183U * rgba[offset + 1U] + 19U * rgba[offset + 2U] + 128U) >> 8U);
}
Sha256Digest image_digest(const ImageBuffer& image) {
    constexpr std::string_view domain = "FAULTMINE-SOURCE-RGBA8-v1";
    std::array<std::uint8_t, 8U> dimensions{};
    for(std::size_t byte = 0U; byte < 4U; ++byte) {
        dimensions[byte] = static_cast<std::uint8_t>((image.width >> (byte * 8U)) & 255U);
        dimensions[byte + 4U] = static_cast<std::uint8_t>((image.height >> (byte * 8U)) & 255U);
    }
    const std::array<std::span<const std::uint8_t>, 3U> segments{
        std::span<const std::uint8_t>{reinterpret_cast<const std::uint8_t*>(domain.data()), domain.size()},
        std::span<const std::uint8_t>{dimensions}, std::span<const std::uint8_t>{image.bytes},
    };
    return sha256_segments(segments);
}
void add_summary(std::array<TemporalMetricSummary, kTemporalMetricCount>& summaries,
    std::array<std::uint64_t, kTemporalMetricCount>& sums, const TemporalFrameObservation& observation) noexcept {
    for(std::size_t index = 0U; index < kTemporalMetricCount; ++index) {
        const auto& value = observation.metrics[index]; if(!value.available) continue;
        auto& summary = summaries[index];
        if(summary.samples == 0U) summary.minimum = value.value; else summary.minimum = std::min(summary.minimum, value.value);
        summary.maximum = std::max(summary.maximum, value.value); ++summary.samples; sums[index] += value.value;
        summary.mean = static_cast<std::uint32_t>((sums[index] + summary.samples / 2U) / summary.samples);
    }
}
void validate_report(const TemporalAnalysisReport& report) {
    if(report.version != kTemporalAnalysisVersion) throw std::invalid_argument("unsupported temporal analysis report version");
    TemporalAnalysisMemory memory;
    if(const auto error = estimate_temporal_analysis_memory(report.width, report.height, report.spec, memory)) throw std::invalid_argument(*error);
    if(report.memory != memory) throw std::invalid_argument("temporal analysis report memory admission differs from its specification");
    const auto expected = report.spec.frame_end_exclusive - report.spec.frame_begin;
    if(report.frames.size() > expected || report.complete != (report.frames.size() == expected)) {
        throw std::invalid_argument("temporal analysis report completeness disagrees with observed frames");
    }
    std::array<TemporalMetricSummary, kTemporalMetricCount> summaries{};
    std::array<std::uint64_t, kTemporalMetricCount> sums{};
    std::uint64_t phase_events = 0U;
    for(std::size_t index = 0U; index < report.frames.size(); ++index) {
        const auto& frame = report.frames[index];
        if(frame.frame != report.spec.frame_begin + index) throw std::invalid_argument("temporal analysis report frames are not contiguous");
        for(const auto& metric : frame.metrics) if(metric.value > 65535U || (!metric.available && metric.value != 0U)) {
            throw std::invalid_argument("temporal analysis report has an invalid or unavailable metric value");
        }
        const auto& phase = frame.metrics[metric_index(TemporalMetric::phase_delta)];
        if(frame.phase_event != (phase.available && phase.value >= report.spec.phase_threshold)) {
            throw std::invalid_argument("temporal analysis phase event disagrees with its declared threshold");
        }
        if(frame.phase_event) ++phase_events;
        add_summary(summaries, sums, frame);
    }
    if(summaries != report.summary || phase_events != report.phase_events) {
        throw std::invalid_argument("temporal analysis summaries disagree with retained observations");
    }
}
} // namespace

std::string_view temporal_metric_name(const TemporalMetric metric) noexcept {
    const auto index = metric_index(metric); return index < kMetricNames.size() ? kMetricNames[index] : std::string_view{};
}

std::optional<std::string> estimate_temporal_analysis_memory(const std::uint32_t width,
    const std::uint32_t height, const TemporalAnalysisSpec& spec, TemporalAnalysisMemory& memory) {
    const auto image_bytes = canonical_rgba8_byte_size(width, height);
    if(!image_bytes || *image_bytes > kMaxCanonicalImageBytes) return "temporal analysis requires valid bounded RGBA8 dimensions";
    if(spec.frame_begin >= spec.frame_end_exclusive || spec.frame_end_exclusive > kMaximumTemporalAnalysisFrames) {
        return "temporal analysis requires an explicit nonempty frame range inside [0,4096)";
    }
    if(spec.recurrence_lag == 0U || spec.recurrence_lag > 8U) return "temporal analysis recurrence lag must be 1..8";
    if(spec.change_threshold == 0U || spec.change_threshold > 255U || spec.edge_threshold == 0U || spec.edge_threshold > 255U) {
        return "temporal analysis RGB-change and luminance-edge thresholds must be 1..255";
    }
    if(spec.phase_threshold == 0U || spec.phase_threshold > 65535U) return "temporal analysis phase threshold must be 1..65535";
    if(spec.maximum_memory_bytes == 0U || spec.maximum_memory_bytes > kMaximumTemporalAnalysisBytes) {
        return "temporal analysis memory ceiling must be positive and at most 64 MiB";
    }
    const auto pixels = *image_bytes / 4U;
    const auto frames = spec.frame_end_exclusive - spec.frame_begin;
    if(pixels > kMaximumTemporalAnalysisPixelFrames / frames) return "temporal analysis exceeds 512 Mi pixel-frame visits";
    const auto retained_multiplier = 10U + static_cast<std::size_t>(spec.recurrence_lag);
    if(pixels > std::numeric_limits<std::size_t>::max() / (retained_multiplier + 6U)) return "temporal analysis memory size overflow";
    TemporalAnalysisMemory candidate;
    candidate.retained_image_bytes = pixels * retained_multiplier;
    candidate.working_image_bytes = pixels * 2U; candidate.caller_input_bytes = *image_bytes;
    candidate.frame_record_bytes = static_cast<std::size_t>(frames) * kFrameRecordAllowanceBytes;
    candidate.fixed_workspace_bytes = kFixedWorkspaceBytes; candidate.limit_bytes = spec.maximum_memory_bytes;
    candidate.serialization_bytes = kMaximumTemporalAnalysisJsonBytes + 1U;
    const auto image_peak = candidate.retained_image_bytes + candidate.working_image_bytes + candidate.caller_input_bytes;
    const auto non_image = candidate.frame_record_bytes + candidate.fixed_workspace_bytes + candidate.serialization_bytes;
    if(image_peak > spec.maximum_memory_bytes || non_image > spec.maximum_memory_bytes - image_peak) {
        return "temporal analysis initial/previous frames, luminance history, working masks, records and JSON buffer exceed its memory ceiling";
    }
    candidate.peak_bytes = image_peak + non_image; memory = candidate; return std::nullopt;
}

struct TemporalAnalyzer::Impl {
    TemporalAnalysisReport report;
    std::size_t pixels{};
    std::vector<std::uint8_t> storage;
    std::size_t previous_damage_offset{}, current_damage_offset{};
    std::array<std::uint64_t, 3U> reference_channel_sums{};
    std::uint64_t reference_edge_energy{}, previous_damage_count{};
    std::array<std::uint64_t, kTemporalMetricCount> metric_sums{};
    [[nodiscard]] std::span<std::uint8_t> plane(const std::size_t offset, const std::size_t size) noexcept {
        return {storage.data() + offset, size};
    }
    void reset() noexcept {
        report.frames.clear(); report.summary = {}; report.phase_events = 0U; report.complete = false;
        reference_channel_sums = {}; reference_edge_energy = 0U; previous_damage_count = 0U; metric_sums = {};
        previous_damage_offset = (9U + report.spec.recurrence_lag) * pixels;
        current_damage_offset = previous_damage_offset + 2U * pixels;
    }
};
TemporalAnalyzer::TemporalAnalyzer(std::unique_ptr<Impl> implementation) : impl_(std::move(implementation)) {}
TemporalAnalyzer::~TemporalAnalyzer() = default;
const TemporalAnalysisReport& TemporalAnalyzer::report() const noexcept { return impl_->report; }
void TemporalAnalyzer::reset() noexcept { impl_->reset(); }

TemporalAnalysisCreateResult create_temporal_analyzer(const std::uint32_t width,
    const std::uint32_t height, const TemporalAnalysisSpec& spec) {
    TemporalAnalysisMemory memory;
    if(const auto error = estimate_temporal_analysis_memory(width, height, spec, memory)) return {nullptr, error};
    try {
        auto implementation = std::make_unique<TemporalAnalyzer::Impl>();
        implementation->report.width = width; implementation->report.height = height;
        implementation->report.spec = spec; implementation->report.memory = memory;
        implementation->pixels = memory.caller_input_bytes / 4U;
        implementation->storage.resize(memory.retained_image_bytes + memory.working_image_bytes);
        implementation->report.frames.reserve(static_cast<std::size_t>(spec.frame_end_exclusive - spec.frame_begin));
        if(implementation->storage.capacity() > implementation->storage.size() ||
            implementation->report.frames.capacity() * sizeof(TemporalFrameObservation) > memory.frame_record_bytes) {
            return {nullptr, "temporal analysis allocator reserved more payload than its admitted capacity"};
        }
        implementation->reset();
        return {std::unique_ptr<TemporalAnalyzer>{new TemporalAnalyzer{std::move(implementation)}}, std::nullopt};
    } catch(const std::exception& error) { return {nullptr, std::string{"temporal analysis allocation failed: "} + error.what()}; }
}

std::optional<std::string> TemporalAnalyzer::observe(const std::uint64_t frame, const ImageBuffer& image) {
    auto& state = *impl_; auto& report = state.report;
    if(frame != report.spec.frame_begin + report.frames.size() || frame >= report.spec.frame_end_exclusive) {
        return "temporal analysis requires each declared semantic frame exactly once in increasing order";
    }
    if(const auto error = validate_canonical_image(image)) return "temporal analysis image: " + error->message;
    if(image.width != report.width || image.height != report.height) return "temporal analysis image dimensions changed within its sequence";
    const auto observed = report.frames.size(); const bool first = observed == 0U; const auto pixels = state.pixels;
    const auto rgba = std::span<const std::uint8_t>{image.bytes};
    auto reference = state.plane(0U, pixels * 4U);
    auto previous = state.plane(pixels * 4U, pixels * 4U);
    auto reference_luma = state.plane(pixels * 8U, pixels);
    auto recurrence_luma = state.plane(pixels * (9U + observed % report.spec.recurrence_lag), pixels);
    auto previous_damage = state.plane(state.previous_damage_offset, pixels);
    auto current_damage = state.plane(state.current_damage_offset, pixels);
    auto current_luma = state.plane(pixels * (10U + report.spec.recurrence_lag), pixels);
    TemporalFrameObservation observation; observation.frame = frame; observation.output_identity = image_digest(image);
    if(first) { std::copy(rgba.begin(), rgba.end(), reference.begin()); std::fill(previous_damage.begin(), previous_damage.end(), std::uint8_t{0U}); }
    std::array<std::uint64_t, 3U> channel_sums{};
    std::uint64_t motion_sum = 0U, alpha_motion_sum = 0U, reference_difference = 0U;
    std::uint64_t changed_count = 0U, damage_count = 0U, persistent_count = 0U, new_damage_count = 0U, recurrence_difference = 0U;
    for(std::size_t pixel = 0U; pixel < pixels; ++pixel) {
        const auto offset = pixel * 4U; std::uint64_t motion_max = 0U, damage_max = 0U;
        for(std::size_t channel = 0U; channel < 3U; ++channel) {
            const auto value = rgba[offset + channel]; channel_sums[channel] += value;
            const auto damage = difference(value, reference[offset + channel]); reference_difference += damage; damage_max = std::max(damage_max, damage);
            if(!first) { const auto motion = difference(value, previous[offset + channel]); motion_sum += motion; motion_max = std::max(motion_max, motion); }
        }
        if(!first) { alpha_motion_sum += difference(rgba[offset + 3U], previous[offset + 3U]); if(motion_max >= report.spec.change_threshold) ++changed_count; }
        current_luma[pixel] = luminance(rgba, pixel); if(first) reference_luma[pixel] = current_luma[pixel];
        if(observed >= report.spec.recurrence_lag) recurrence_difference += difference(current_luma[pixel], recurrence_luma[pixel]);
        current_damage[pixel] = damage_max >= report.spec.change_threshold ? std::uint8_t{1U} : std::uint8_t{0U};
        if(current_damage[pixel] != 0U) { ++damage_count; if(previous_damage[pixel] != 0U) ++persistent_count; else ++new_damage_count; }
    }
    if(first) state.reference_channel_sums = channel_sums;
    std::uint64_t propagated_count = 0U, surviving_edge_energy = 0U;
    const auto width = static_cast<std::size_t>(report.width), height = static_cast<std::size_t>(report.height);
    const auto inspect_edge = [&](const std::size_t first_pixel, const std::size_t second_pixel) {
        const auto initial = static_cast<std::int32_t>(reference_luma[second_pixel]) - reference_luma[first_pixel];
        const auto initial_magnitude = static_cast<std::uint32_t>(initial < 0 ? -initial : initial);
        if(initial_magnitude < report.spec.edge_threshold) return;
        if(first) state.reference_edge_energy += initial_magnitude;
        const auto current = static_cast<std::int32_t>(current_luma[second_pixel]) - current_luma[first_pixel];
        if((initial > 0 && current > 0) || (initial < 0 && current < 0)) {
            const auto current_magnitude = static_cast<std::uint32_t>(current < 0 ? -current : current);
            surviving_edge_energy += std::min(initial_magnitude, current_magnitude);
        }
    };
    for(std::size_t y = 0U; y < height; ++y) for(std::size_t x = 0U; x < width; ++x) {
        const auto pixel = y * width + x;
        if(x + 1U < width) inspect_edge(pixel, pixel + 1U);
        if(y + 1U < height) inspect_edge(pixel, pixel + width);
        if(current_damage[pixel] == 0U || previous_damage[pixel] != 0U) continue;
        const bool adjacent = (x > 0U && previous_damage[pixel - 1U] != 0U) ||
            (x + 1U < width && previous_damage[pixel + 1U] != 0U) ||
            (y > 0U && previous_damage[pixel - width] != 0U) ||
            (y + 1U < height && previous_damage[pixel + width] != 0U);
        if(adjacent) ++propagated_count;
    }
    const auto put = [&](const TemporalMetric metric, const std::uint32_t value, const bool available = true) {
        observation.metrics[metric_index(metric)] = {available ? value : 0U, available};
    };
    const auto rgb_denominator = static_cast<std::uint64_t>(pixels) * 3U * 255U;
    const auto motion = scale(motion_sum, rgb_denominator), damage_occupancy = scale(damage_count, pixels);
    put(TemporalMetric::motion_energy, motion, !first);
    put(TemporalMetric::changed_occupancy, scale(changed_count, pixels), !first);
    put(TemporalMetric::damage_occupancy, damage_occupancy);
    put(TemporalMetric::persistence, scale(persistent_count, state.previous_damage_count), state.previous_damage_count != 0U);
    put(TemporalMetric::propagation, scale(propagated_count, new_damage_count), state.previous_damage_count != 0U && new_damage_count != 0U);
    put(TemporalMetric::recovery, scale(state.previous_damage_count - persistent_count, state.previous_damage_count), state.previous_damage_count != 0U);
    put(TemporalMetric::recurrence, 65535U - scale(recurrence_difference, static_cast<std::uint64_t>(pixels) * 255U), observed >= report.spec.recurrence_lag);
    std::uint64_t drift = 0U; for(std::size_t channel = 0U; channel < 3U; ++channel) drift += difference(channel_sums[channel], state.reference_channel_sums[channel]);
    put(TemporalMetric::colour_drift, scale(drift, rgb_denominator));
    put(TemporalMetric::structural_survival, scale(surviving_edge_energy, state.reference_edge_energy), state.reference_edge_energy != 0U);
    if(observed >= 2U) put(TemporalMetric::instability, static_cast<std::uint32_t>(difference(motion,
        report.frames.back().metrics[metric_index(TemporalMetric::motion_energy)].value)));
    put(TemporalMetric::reference_similarity, 65535U - scale(reference_difference, rgb_denominator));
    put(TemporalMetric::alpha_motion, scale(alpha_motion_sum, static_cast<std::uint64_t>(pixels) * 255U), !first);
    if(!first) {
        const auto phase_delta = static_cast<std::uint32_t>(difference(damage_occupancy,
            report.frames.back().metrics[metric_index(TemporalMetric::damage_occupancy)].value));
        put(TemporalMetric::phase_delta, phase_delta); observation.phase_event = phase_delta >= report.spec.phase_threshold;
    }
    // Admission preallocated every growing payload; this commit cannot grow it.
    report.frames.push_back(observation); add_summary(report.summary, state.metric_sums, observation);
    if(observation.phase_event) ++report.phase_events;
    report.complete = report.frames.size() == report.spec.frame_end_exclusive - report.spec.frame_begin;
    std::copy(rgba.begin(), rgba.end(), previous.begin());
    std::copy(current_luma.begin(), current_luma.end(), recurrence_luma.begin());
    std::swap(state.previous_damage_offset, state.current_damage_offset); state.previous_damage_count = damage_count;
    return std::nullopt;
}

std::string serialize_temporal_analysis(const TemporalAnalysisReport& report) {
    validate_report(report);
    const auto capacity = 8192U + report.frames.size() * 768U;
    if(capacity > kMaximumTemporalAnalysisJsonBytes) throw std::length_error("temporal analysis JSON exceeds 4 MiB");
    // 4 MiB minus one is already at the MSVC string allocation mask boundary.
    // Keep its terminator and any allowed capacity inside serialization_bytes.
    std::string text; text.reserve(kMaximumTemporalAnalysisJsonBytes - 1U);
    if(text.capacity() > kMaximumTemporalAnalysisJsonBytes) throw std::length_error("temporal analysis string allocator exceeds its admitted JSON allowance");
    const auto number = [&](const auto value) { text += std::to_string(value); };
    const auto field = [&](const std::string_view name, const auto value) { text += ",\""; text += name; text += "\":"; number(value); };
    text = "{\"format\":\"faultmine-temporal-analysis\",\"version\":"; number(report.version);
    field("width", report.width); field("height", report.height);
    field("frame_begin", report.spec.frame_begin); field("frame_end_exclusive", report.spec.frame_end_exclusive);
    field("reference_frame", report.spec.frame_begin); field("observed_frames", report.frames.size());
    text += ",\"complete\":"; text += report.complete ? "true" : "false";
    field("recurrence_lag", report.spec.recurrence_lag); field("change_threshold", report.spec.change_threshold);
    field("edge_threshold", report.spec.edge_threshold); field("phase_threshold", report.spec.phase_threshold); field("phase_events", report.phase_events);
    text += ",\"memory\":{\"retained_image_bytes\":"; number(report.memory.retained_image_bytes);
    field("working_image_bytes", report.memory.working_image_bytes); field("frame_record_bytes", report.memory.frame_record_bytes);
    field("fixed_workspace_bytes", report.memory.fixed_workspace_bytes); field("serialization_bytes", report.memory.serialization_bytes);
    field("caller_input_bytes", report.memory.caller_input_bytes);
    field("peak_bytes", report.memory.peak_bytes); field("limit_bytes", report.memory.limit_bytes); text += '}';
    text += ",\"summary\":{";
    for(std::size_t index = 0U; index < kTemporalMetricCount; ++index) {
        if(index != 0U) text += ',';
        text += '"'; text += kMetricNames[index]; text += "\":{\"samples\":";
        const auto& summary = report.summary[index]; number(summary.samples);
        for(const auto& item : {std::pair{"mean", summary.mean}, std::pair{"minimum", summary.minimum}, std::pair{"maximum", summary.maximum}}) {
            text += ",\""; text += item.first; text += "\":"; if(summary.samples == 0U) text += "null"; else number(item.second);
        }
        text += '}';
    }
    text += "},\"frames\":[";
    for(std::size_t frame_index = 0U; frame_index < report.frames.size(); ++frame_index) {
        if(frame_index != 0U) text += ',';
        const auto& frame = report.frames[frame_index]; text += "{\"frame\":"; number(frame.frame);
        text += ",\"output_identity\":\"" + digest_to_hex(frame.output_identity) + "\",\"metrics\":{";
        for(std::size_t index = 0U; index < kTemporalMetricCount; ++index) {
            if(index != 0U) text += ',';
            text += '"'; text += kMetricNames[index]; text += "\":";
            if(frame.metrics[index].available) number(frame.metrics[index].value); else text += "null";
        }
        text += "},\"phase_event\":"; text += frame.phase_event ? "true}" : "false}";
    }
    text += "]}\n";
    if(text.size() > kMaximumTemporalAnalysisJsonBytes) throw std::length_error("temporal analysis JSON exceeds 4 MiB");
    return text;
}
} // namespace faultmine::core
