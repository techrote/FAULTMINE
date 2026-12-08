#include "faultmine/temporal_analysis.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/score.hpp"
#include "faultmine/source_lab.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace faultmine::core;
int failures{};
void expect(const bool condition, const char* message) {
    if(!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer gray(const std::vector<std::uint8_t>& values, const std::uint8_t alpha = 255U) {
    auto made = make_rgba8_image(static_cast<std::uint32_t>(values.size()), 1U);
    if(!made.ok()) throw std::runtime_error("fixture allocation failed");
    for(std::size_t pixel = 0U; pixel < values.size(); ++pixel) {
        for(std::size_t channel = 0U; channel < 3U; ++channel) made.image->bytes[pixel * 4U + channel] = values[pixel];
        made.image->bytes[pixel * 4U + 3U] = alpha;
    }
    return std::move(*made.image);
}
const TemporalMetricValue& metric(const TemporalAnalysisReport& report, const std::size_t frame, const TemporalMetric name) {
    return report.frames.at(frame).metrics[static_cast<std::size_t>(name)];
}
void exact_metric(const TemporalAnalysisReport& report, const std::size_t frame,
    const TemporalMetric name, const std::uint32_t expected, const char* message) {
    const auto& value = metric(report, frame, name); expect(value.available && value.value == expected, message);
}
std::unique_ptr<TemporalAnalyzer> analyze(const std::vector<ImageBuffer>& frames,
    const std::uint32_t lag = 2U, const std::uint64_t first_frame = 0U) {
    TemporalAnalysisSpec spec; spec.frame_begin = first_frame; spec.frame_end_exclusive = first_frame + frames.size(); spec.recurrence_lag = lag;
    auto made = create_temporal_analyzer(frames.front().width, frames.front().height, spec);
    if(!made.ok()) throw std::runtime_error(*made.error);
    for(std::size_t index = 0U; index < frames.size(); ++index) {
        if(const auto error = made.analyzer->observe(first_frame + index, frames[index])) throw std::runtime_error(*error);
    }
    return std::move(made.analyzer);
}
std::unique_ptr<TemporalAnalyzer> propagation_fixture() {
    return analyze({gray({0U, 0U, 0U}), gray({255U, 0U, 0U}), gray({255U, 255U, 0U}), gray({0U, 0U, 0U})});
}
void analytic_dynamics() {
    auto analyzer = propagation_fixture(); const auto& report = analyzer->report();
    expect(report.complete && report.frames.size() == 4U, "all declared frames produce a complete analysis");
    expect(!metric(report, 0U, TemporalMetric::motion_energy).available, "initial motion unavailable, not zero motion evidence");
    expect(!metric(report, 0U, TemporalMetric::recurrence).available && !metric(report, 1U, TemporalMetric::recurrence).available, "unavailable lag explicit at startup");
    exact_metric(report, 1U, TemporalMetric::motion_energy, 21845U, "one white pixel of three has exact one-third RGB motion");
    exact_metric(report, 1U, TemporalMetric::damage_occupancy, 21845U, "initial defect occupies one-third");
    exact_metric(report, 2U, TemporalMetric::damage_occupancy, 43690U, "propagated defect occupies two-thirds");
    exact_metric(report, 2U, TemporalMetric::persistence, 65535U, "existing damage persists into expansion");
    exact_metric(report, 2U, TemporalMetric::propagation, 65535U, "new damage adjacent to the prior front");
    exact_metric(report, 2U, TemporalMetric::recovery, 0U, "expansion has zero recovery");
    exact_metric(report, 3U, TemporalMetric::recovery, 65535U, "reference return recovers every damaged pixel");
    exact_metric(report, 3U, TemporalMetric::persistence, 0U, "complete recovery leaves no previous damage");
    exact_metric(report, 2U, TemporalMetric::recurrence, 21845U, "lag-two recurrence uses actual earlier frame");
    exact_metric(report, 3U, TemporalMetric::recurrence, 43690U, "lag history rotates chronologically");
    exact_metric(report, 3U, TemporalMetric::reference_similarity, 65535U, "reconstructed reference exactly similar");
    exact_metric(report, 2U, TemporalMetric::colour_drift, 43690U, "full-resolution RGB mean drift exact");
    exact_metric(report, 2U, TemporalMetric::instability, 0U, "constant motion energy has no variation");
    exact_metric(report, 3U, TemporalMetric::instability, 21845U, "larger recovery exposes energy variation");
    expect(report.phase_events == 3U, "phase events are declared occupancy jumps");
    expect(!metric(report, 1U, TemporalMetric::persistence).available, "persistence requires prior damage");
    expect(!metric(report, 3U, TemporalMetric::propagation).available, "propagation requires newly damaged pixels");
    expect(report.summary[static_cast<std::size_t>(TemporalMetric::structural_survival)].samples == 0U, "flat reference has no invented structural survival");
    expect(report.summary[static_cast<std::size_t>(TemporalMetric::motion_energy)].samples == 3U, "summary count excludes startup");
    expect(report.summary[static_cast<std::size_t>(TemporalMetric::motion_energy)].mean == 29127U, "summary exact rounded available mean");
    auto distant = analyze({gray({0U, 0U, 0U}), gray({255U, 0U, 0U}), gray({255U, 0U, 255U})});
    exact_metric(distant->report(), 2U, TemporalMetric::propagation, 0U, "clipped boundaries do not wrap a damage front");
    auto diagonal_frames = std::vector<ImageBuffer>{*make_rgba8_image(2U, 2U).image};
    for(std::size_t pixel = 0U; pixel < 4U; ++pixel) diagonal_frames[0U].bytes[pixel * 4U + 3U] = 255U;
    diagonal_frames.push_back(diagonal_frames.front()); std::fill_n(diagonal_frames.back().bytes.begin(), 3U, std::uint8_t{255U});
    diagonal_frames.push_back(diagonal_frames.back()); std::fill_n(diagonal_frames.back().bytes.begin() + 12, 3U, std::uint8_t{255U});
    auto diagonal = analyze(diagonal_frames);
    exact_metric(diagonal->report(), 2U, TemporalMetric::propagation, 0U, "diagonal contact is not four-connected propagation");
}
void structure_and_stationarity() {
    const auto reference = gray({0U, 255U, 0U});
    auto collapse = analyze({reference, gray({128U, 128U, 128U}), reference, gray({255U, 0U, 255U})});
    exact_metric(collapse->report(), 0U, TemporalMetric::structural_survival, 65535U, "initial edges survive exactly");
    exact_metric(collapse->report(), 1U, TemporalMetric::structural_survival, 0U, "uniform collapse removes edge energy");
    exact_metric(collapse->report(), 2U, TemporalMetric::structural_survival, 65535U, "reconstruction restores signed edges");
    exact_metric(collapse->report(), 3U, TemporalMetric::structural_survival, 0U, "inverted edges do not count as original structure");
    auto weakened = analyze({gray({0U, 200U}), gray({0U, 100U})});
    exact_metric(weakened->report(), 1U, TemporalMetric::structural_survival, 32768U, "half-strength edge has rounded half energy");
    auto stationary = analyze(std::vector<ImageBuffer>(9U, reference), 8U); const auto& report = stationary->report();
    exact_metric(report, 8U, TemporalMetric::recurrence, 65535U, "maximum-lag recurrence has genuine evidence");
    exact_metric(report, 1U, TemporalMetric::motion_energy, 0U, "stationary motion is known zero");
    expect(report.summary[static_cast<std::size_t>(TemporalMetric::persistence)].samples == 0U, "stationarity does not prove persistence of absent damage");
    const auto text = serialize_temporal_analysis(report); stationary->reset();
    expect(stationary->report().frames.empty() && !stationary->report().complete, "reset clears stale observations");
    for(std::uint64_t frame = 0U; frame < 9U; ++frame) expect(!stationary->observe(frame, reference), "reset permits exact replay");
    expect(text == serialize_temporal_analysis(stationary->report()), "reset/replay analysis byte-identical");
}
void alpha_and_luminance() {
    auto alpha = analyze({gray({35U}, 0U), gray({35U}, 255U)}, 1U);
    exact_metric(alpha->report(), 1U, TemporalMetric::motion_energy, 0U, "alpha-only change not RGB motion");
    exact_metric(alpha->report(), 1U, TemporalMetric::alpha_motion, 65535U, "raw alpha measured separately");
    expect(alpha->report().frames[0U].output_identity != alpha->report().frames[1U].output_identity, "identities bind alpha");
    auto invisible = analyze({gray({0U}, 0U), gray({255U}, 0U)}, 1U);
    exact_metric(invisible->report(), 1U, TemporalMetric::motion_energy, 65535U, "RGB beneath zero alpha retained");
    auto red = gray({0U}); red.bytes = {255U, 0U, 0U, 255U};
    auto green = gray({0U}); green.bytes = {0U, 75U, 0U, 255U};
    auto chroma = analyze({red, green}, 1U);
    exact_metric(chroma->report(), 1U, TemporalMetric::recurrence, 65535U, "recurrence explicitly luminance-only");
    expect(metric(chroma->report(), 1U, TemporalMetric::motion_energy).value > 0U, "equal luminance can have RGB motion");
    for(std::size_t index = 0U; index < chroma->report().frames.size(); ++index) {
        expect(digest_to_hex(chroma->report().frames[index].output_identity) == source_identity_hex(index == 0U ? red : green), "digest matches canonical image identity");
    }
}
void transactional_input_and_limits() {
    TemporalAnalysisSpec spec; spec.frame_begin = 7U; spec.frame_end_exclusive = 10U;
    auto made = create_temporal_analyzer(3U, 1U, spec);
    expect(made.ok(), "nonzero measurement range admitted"); if(!made.ok()) return;
    const auto original = gray({0U, 5U, 10U}); const auto initial = serialize_temporal_analysis(made.analyzer->report());
    expect(made.analyzer->observe(0U, original).has_value(), "nonzero range does not invent warmup");
    expect(initial == serialize_temporal_analysis(made.analyzer->report()), "wrong initial frame transactionally rejected");
    expect(!made.analyzer->observe(7U, original), "first declared frame accepted");
    const auto checkpoint = serialize_temporal_analysis(made.analyzer->report());
    expect(made.analyzer->observe(7U, original).has_value(), "duplicate frame rejected");
    expect(made.analyzer->observe(9U, original).has_value(), "missing intermediate frame rejected");
    auto corrupt = original; corrupt.row_stride += 1U;
    expect(made.analyzer->observe(8U, corrupt).has_value(), "invalid stride rejected");
    corrupt = original; corrupt.bytes.pop_back(); expect(made.analyzer->observe(8U, corrupt).has_value(), "short storage rejected");
    expect(made.analyzer->observe(8U, gray({0U})).has_value(), "changed dimensions rejected");
    expect(checkpoint == serialize_temporal_analysis(made.analyzer->report()), "malformed observations preserve partial report");
    expect(!made.analyzer->observe(8U, original) && !made.analyzer->observe(9U, original), "resume completes interrupted range");
    const auto completed = serialize_temporal_analysis(made.analyzer->report());
    expect(made.analyzer->observe(10U, original).has_value(), "post-range observation cannot grow history");
    expect(completed == serialize_temporal_analysis(made.analyzer->report()), "complete identity remains unchanged");
    TemporalAnalysisMemory memory; spec = {}; spec.recurrence_lag = 8U;
    expect(!estimate_temporal_analysis_memory(1920U, 1080U, spec, memory), "1080p eight-frame luma analysis fits");
    expect(memory.peak_bytes == memory.retained_image_bytes + memory.working_image_bytes + memory.frame_record_bytes + memory.fixed_workspace_bytes + memory.serialization_bytes + memory.caller_input_bytes, "peak includes all bounded payloads");
    expect(memory.serialization_bytes == kMaximumTemporalAnalysisJsonBytes + 1U, "JSON output and terminator are inside admission");
    spec.maximum_memory_bytes = memory.peak_bytes;
    expect(!estimate_temporal_analysis_memory(1920U, 1080U, spec, memory), "exact inclusive memory boundary admitted");
    --spec.maximum_memory_bytes; const auto unchanged = memory;
    expect(estimate_temporal_analysis_memory(1920U, 1080U, spec, memory).has_value() && memory == unchanged, "one-byte short limit rejects before allocation");
    spec = {}; spec.frame_end_exclusive = 4096U;
    expect(estimate_temporal_analysis_memory(1920U, 1080U, spec, memory).has_value(), "oversized duration work rejected");
    expect(!estimate_temporal_analysis_memory(1U, 1U, spec, memory), "4096 small frames retain finite records");
    expect(!create_temporal_analyzer(0U, 1U).ok() && !create_temporal_analyzer(std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max()).ok(), "zero and overflowing dimensions rejected");
    for(const auto invalid : {0U, 9U}) { spec = {}; spec.recurrence_lag = invalid; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "invalid lag rejected"); }
    spec = {}; spec.frame_end_exclusive = 4097U; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "duration ceiling preserved");
    spec = {}; spec.frame_begin = spec.frame_end_exclusive; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "empty range rejected");
    spec = {}; spec.change_threshold = 0U; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "zero threshold rejected");
    spec = {}; spec.edge_threshold = 256U; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "oversized edge threshold rejected");
    spec = {}; spec.phase_threshold = 0U; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "zero phase threshold rejected");
    spec = {}; spec.maximum_memory_bytes = kMaximumTemporalAnalysisBytes + 1U; expect(!create_temporal_analyzer(1U, 1U, spec).ok(), "analysis ceiling cannot be raised");
}
void serialized_reports() {
    auto made = propagation_fixture(); const auto text = serialize_temporal_analysis(made->report());
    expect(text.ends_with("}\n") && text.find("\"recurrence\":null") != std::string::npos, "JSON final LF and unavailable nulls");
    auto invalid = made->report(); invalid.frames[0U].metrics[0U] = {1U, false};
    bool rejected = false; try { (void)serialize_temporal_analysis(invalid); } catch(const std::invalid_argument&) { rejected = true; }
    expect(rejected, "fabricated unavailable measurement rejected");
    invalid = made->report(); invalid.summary[0U].mean ^= 1U;
    rejected = false; try { (void)serialize_temporal_analysis(invalid); } catch(const std::invalid_argument&) { rejected = true; }
    expect(rejected, "altered aggregate rejected");
    invalid = made->report(); invalid.complete = false;
    rejected = false; try { (void)serialize_temporal_analysis(invalid); } catch(const std::invalid_argument&) { rejected = true; }
    expect(rejected, "completion must match observations");
    expect(temporal_metric_name(TemporalMetric::count).empty(), "invalid metric has no invented name");
}
void real_cpu_sequences() {
    const auto registry = make_default_fault_registry(); GeneratedSourceSpec source_spec; source_spec.width = 32U; source_spec.height = 24U;
    auto generated = generate_source(source_spec); const auto genome = expand_fault_macro("memory-ghost", RootSeed{123U});
    expect(generated.ok() && genome.has_value(), "actual temporal fixture exists"); if(!generated.ok() || !genome) return;
    TemporalAnalysisSpec spec; spec.frame_end_exclusive = 12U;
    auto streamed = create_temporal_analyzer(32U, 24U, spec), reference = create_temporal_analyzer(32U, 24U, spec), cursor_analysis = create_temporal_analyzer(32U, 24U, spec);
    const auto run = render_pipeline_sequence(*generated.image, *genome, registry, 0U, 12U,
        [&](const std::uint64_t frame, const ImageBuffer& image) {
            if(const auto error = streamed.analyzer->observe(frame, image)) throw std::runtime_error(*error);
            return true;
        });
    expect(run.ok() && run.delivered_frames == 12U, "actual finite-history sequence renders");
    Score score; score.frame_count = 12U; score.sources = {{source_identity_hex(*generated.image), 32U, 24U}};
    score.keyframes = {{0U, *genome, ScoreTransition::hold}};
    auto cursor = create_score_cursor(score, {*generated.image}, registry);
    expect(cursor.ok(), "independent score cursor admits sequence"); if(!cursor.ok()) return;
    for(std::uint64_t frame = 0U; frame < 12U; ++frame) {
        auto replay = render_pipeline_at_frame(*generated.image, *genome, registry, frame); auto advanced = cursor.cursor->seek(frame);
        expect(replay.ok() && advanced.ok(), "reference and cursor render exact frame"); if(!replay.ok() || !advanced.ok()) return;
        expect(!reference.analyzer->observe(frame, *replay.image) && !cursor_analysis.analyzer->observe(frame, *advanced.image), "fresh CPU observations accepted");
    }
    const auto text = serialize_temporal_analysis(streamed.analyzer->report());
    expect(text == serialize_temporal_analysis(reference.analyzer->report()) && text == serialize_temporal_analysis(cursor_analysis.analyzer->report()), "stream/prefix/cursor analyses byte-identical");
    expect(streamed.analyzer->report().summary[static_cast<std::size_t>(TemporalMetric::motion_energy)].maximum > 0U, "actual sequence motion measured");
}
} // namespace
int main(const int argc, char** argv) {
    try {
        if(argc == 2 && std::string_view{argv[1]} == "--fixture-json") { std::cout << serialize_temporal_analysis(propagation_fixture()->report()); return 0; }
        analytic_dynamics(); structure_and_stationarity(); alpha_and_luminance(); transactional_input_and_limits(); serialized_reports(); real_cpu_sequences();
    } catch(const std::exception& error) { ++failures; std::cerr << "FAIL: " << error.what() << '\n'; }
    if(failures == 0) std::cout << "Temporal analysis arithmetic, availability, propagation/recovery, memory and CPU replay contracts passed\n";
    return failures == 0 ? 0 : 1;
}
