#include "faultmine/score.hpp"
#include "faultmine/exploration.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/sha256.hpp"
#include "faultmine/temporal.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
int failures{};
int executor_calls{};
void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer solid(const std::uint8_t value, const std::uint32_t width = 1U, const std::uint32_t height = 1U) {
    auto made = make_rgba8_image(width, height);
    if (!made.ok()) throw std::runtime_error(made.error->message);
    for (std::size_t i = 0U; i < made.image->bytes.size(); i += 4U) {
        made.image->bytes[i] = value; made.image->bytes[i + 1U] = value;
        made.image->bytes[i + 2U] = value; made.image->bytes[i + 3U] = 255U;
    }
    return std::move(*made.image);
}
ImageBuffer patterned(const std::uint32_t phase) {
    auto result = solid(0U, 17U, 11U);
    for (std::uint32_t y = 0U; y < result.height; ++y) for (std::uint32_t x = 0U; x < result.width; ++x) {
        const auto offset = (static_cast<std::size_t>(y) * result.width + x) * 4U;
        result.bytes[offset] = static_cast<std::uint8_t>((x * 29U + y * 7U + phase * 41U) % 256U);
        result.bytes[offset + 1U] = static_cast<std::uint8_t>((x * 11U + y * 37U + phase * 19U) % 256U);
        result.bytes[offset + 2U] = static_cast<std::uint8_t>((x * 53U + y * 17U + phase * 67U) % 256U);
        result.bytes[offset + 3U] = static_cast<std::uint8_t>(128U + (x + y + phase) % 128U);
    }
    return result;
}
Score score_for(const std::span<const ImageBuffer> sources, const Genome& genome, const std::uint64_t count) {
    Score result; result.frame_count = count;
    for (const auto& source : sources) result.sources.push_back({source_identity_hex(source), source.width, source.height});
    result.keyframes.push_back({0U, genome, ScoreTransition::hold});
    return result;
}
OperatorInstance temporal(const char* type, const std::uint64_t ordinal) {
    const auto made = make_renaissance_temporal_operator(type, InstanceId{0x73636f72652d7631ULL, ordinal});
    if (!made) throw std::runtime_error("missing Renaissance temporal factory");
    return *made;
}
OperatorInstance feedback(const std::uint64_t ordinal, const std::uint64_t weight = 128U) {
    OperatorInstance op; op.instance_id = {0x73636f72652d7631ULL, ordinal}; op.type_id = kFaultFeedbackBlend;
    op.parameters["amount_256"] = weight; return op;
}
std::optional<std::string> passthrough(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance&, RootSeed) {
    ++executor_calls; output = input; return std::nullopt;
}
std::optional<std::string> invalid_history(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance&,
    RootSeed, std::uint64_t, const OperatorTemporalState*, OperatorTemporalState& next) {
    ++executor_calls; output = input; next.history.push_back(nullptr); return std::nullopt;
}
std::optional<std::string> oversized_estimate(const ImageBuffer&, const OperatorInstance&, std::size_t& bytes) {
    bytes = kMaximumOperatorHistoryBytes + 4U; return std::nullopt;
}
std::string replace_one(std::string text, const std::string_view from, const std::string_view to) {
    const auto position = text.find(from);
    if (position == std::string::npos) throw std::runtime_error("test replacement did not find its target");
    text.replace(position, from.size(), to); return text;
}

void test_source_sampling(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{solid(10U), solid(30U), solid(50U)};
    auto score = score_for(sources, Genome{}, 14U);
    score.source_cues.front().source_indices = {0U, 1U, 2U}; score.source_cues.front().frames_per_source = 2U;
    const std::array<std::array<std::size_t, 7U>, 3U> answers{{
        {0U, 1U, 2U, 2U, 2U, 2U, 2U}, {0U, 1U, 2U, 0U, 1U, 2U, 0U}, {0U, 1U, 2U, 1U, 0U, 1U, 2U}}};
    const std::array<ScoreSourceMode, 3U> modes{ScoreSourceMode::hold, ScoreSourceMode::loop, ScoreSourceMode::ping_pong};
    for (std::size_t mode = 0U; mode < modes.size(); ++mode) {
        score.source_cues.front().mode = modes[mode];
        const auto rendered = render_score_sequence(score, sources, registry, 0U, 14U,
            [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
                const auto expected = answers[mode][static_cast<std::size_t>(receipt.frame_index / 2U)];
                expect(receipt.source_index == expected && image == sources[expected], "source cursor follows exact hold/loop/ping-pong sequence");
                expect(receipt.source_cue_frame == 0U, "receipt retains source cue origin"); return true;
            });
        expect(rendered.ok() && rendered.delivered_frames == 14U, "finite source sequence streams");
    }
    score.source_cues.push_back({5U, {2U, 2U, 0U}, 2U, ScoreSourceMode::loop, false});
    const auto cut = evaluate_score_frame(score, registry.schema_registry(), 5U);
    const auto later = evaluate_score_frame(score, registry.schema_registry(), 9U);
    expect(cut.ok() && cut.plan->source_index == 2U && cut.plan->source_cue_frame == 5U && !cut.plan->reset_all_history,
        "source cut restarts cursor and preserves history when requested");
    expect(later.ok() && later.plan->source_index == 0U, "repeated source indices remain semantic");
    score.source_cues.front().source_indices = {1U}; score.source_cues.resize(1U);
    const auto singleton = render_score_at_frame(score, sources, registry, 13U);
    expect(singleton.ok() && *singleton.image == sources[1U], "singleton ping-pong never divides by zero");
}

void test_carried_feedback_known_answers(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{solid(0U), solid(40U), solid(80U), solid(120U), solid(160U)};
    Genome a; a.root_seed = RootSeed{0x0123456789abcdefULL}; a.operators.push_back(feedback(1U, 0U));
    Genome b = a; b.operators[0U].parameters["amount_256"] = std::uint64_t{256U};
    auto score = score_for(sources, a, 5U); score.keyframes.front().transition = ScoreTransition::morph;
    score.keyframes.push_back({4U, b, ScoreTransition::hold}); score.source_cues.front().source_indices = {0U, 1U, 2U, 3U, 4U};
    const std::array<std::uint8_t, 5U> expected{0U, 30U, 55U, 71U, 71U};
    const auto rendered = render_score_sequence(score, sources, registry, 0U, 5U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            expect(image.bytes[0U] == expected[static_cast<std::size_t>(receipt.frame_index)], "feedback uses evolving parameters with carried historical output");
            expect(image.bytes[3U] == 255U, "authored feedback preserves opaque alpha"); return true;
        });
    expect(rendered.ok(), "authored morph feedback renders");
    const auto frame = render_score_at_frame(score, sources, registry, 4U);
    const auto isolated = render_pipeline_at_frame(sources[4U], b, registry, 4U);
    expect(frame.ok() && isolated.ok() && *frame.image != *isolated.image,
        "score's carried history differs from independently replaying its final genome");
    if (frame.ok()) {
        expect(frame.receipt->score_identity == score_identity_hex(score) && frame.receipt->genome_identity == genome_identity_hex(b), "receipt binds score and evaluated ordinary genome");
        expect(frame.receipt->source_identity == score.sources[4U].identity && frame.receipt->output_identity == source_identity_hex(*frame.image), "receipt binds actual selected source and exact pixels");
        expect(frame.receipt->frame_identity.size() == 64U, "score frame has separate canonical identity");
        // Independently computed with Python hashlib and the scalar byte71
        // above; not harvested from a C++ score render.
        expect(frame.receipt->score_identity == "bc12808c3e4658e5aec96cec064e62b22c2d9a9266b6dcd2f12a4aa11c2323d2", "authored feedback score identity golden");
        expect(frame.receipt->frame_identity == "ea037231bb219db507cb024844e17949cdb24b5ab5124f4bd2ea6e9ccff380e7", "authored feedback frame identity golden");
        expect(frame.receipt->output_identity == "97f7fd77727245eb1a6a624038ba32da60d9ddd6aa6c70d2481f49c228f5813a", "independently predicted frame bytes bind output identity");
    }
    score.source_cues.push_back({3U, {4U}, 1U, ScoreSourceMode::hold, false});
    const auto carry_cut = render_score_at_frame(score, sources, registry, 3U);
    expect(carry_cut.ok() && carry_cut.image->bytes[0U] == 81U, "unreset cut lets old source haunt new input");
    score.source_cues.back().reset_history = true;
    const auto reset_cut = render_score_at_frame(score, sources, registry, 3U);
    expect(reset_cut.ok() && reset_cut.image->bytes[0U] == 160U, "cut reset clears history before the cut frame");
    score.source_cues.back().reset_history = false; score.reset_cues.push_back({3U, {a.operators[0U].instance_id}});
    const auto target_reset = render_score_at_frame(score, sources, registry, 3U);
    expect(target_reset.ok() && target_reset.image->bytes[0U] == 160U, "targeted reset applies before tick execution");
}

void test_targeted_state_and_global_frame(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{solid(0U), solid(80U), solid(160U)};
    Genome genome; genome.operators = {feedback(1U), feedback(2U)};
    auto score = score_for(sources, genome, 3U); score.source_cues.front().source_indices = {0U, 1U, 2U};
    score.reset_cues.push_back({2U, {genome.operators[0U].instance_id}});
    const auto target = render_score_at_frame(score, sources, registry, 2U);
    expect(target.ok() && target.image->bytes[0U] == 90U, "resetting the first operator preserves the second operator's private history");
    score.reset_cues.front().operators.clear();
    const auto all = render_score_at_frame(score, sources, registry, 2U);
    expect(all.ok() && all.image->bytes[0U] == 160U, "empty reset target list resets all operators");
    const std::vector<ImageBuffer> pattern{patterned(0U)};
    auto raster = temporal(kFaultRasterSync, 3U); raster.parameters["field_mode"] = std::string{"progressive"};
    raster.parameters["hsync_pixels"] = std::uint64_t{0U}; raster.parameters["line_pitch_delta"] = std::int64_t{0};
    raster.parameters["roll_pixels"] = std::int64_t{1}; raster.parameters["field_offset"] = std::int64_t{0};
    genome.operators = {raster}; score = score_for(pattern, genome, 7U); score.reset_cues = {{5U, {}}};
    score.source_cues.push_back({5U, {0U}, 1U, ScoreSourceMode::hold, true});
    const auto reset = render_score_at_frame(score, pattern, registry, 5U);
    const auto reference = render_pipeline_at_frame(pattern[0U], genome, registry, 5U);
    const auto zero = render_pipeline_at_frame(pattern[0U], genome, registry, 0U);
    expect(reset.ok() && reference.ok() && *reset.image == *reference.image, "history reset preserves global operator phase N");
    expect(reset.ok() && zero.ok() && *reset.image != *zero.image, "history reset is not a hidden clock reset");
}

void test_history_resize_and_bypass(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{solid(0U), solid(10U), solid(20U), solid(30U), solid(40U), solid(50U), solid(60U)};
    Genome initial; auto channel = temporal(kFaultChannelTime, 1U);
    for (const auto* name : {"r_delay", "g_delay", "b_delay", "a_delay"}) channel.parameters[name] = std::uint64_t{0U};
    channel.parameters["r_delay"] = std::uint64_t{3U}; initial.operators.push_back(channel);
    auto small = initial; small.operators[0U].parameters["r_delay"] = std::uint64_t{1U};
    auto score = score_for(sources, initial, 7U); score.source_cues.front().source_indices = {0U, 1U, 2U, 3U, 4U, 5U, 6U};
    score.keyframes.push_back({3U, small, ScoreTransition::hold}); score.keyframes.push_back({4U, initial, ScoreTransition::hold});
    const std::array<std::uint8_t, 7U> expected{0U, 0U, 0U, 20U, 30U, 30U, 30U};
    const auto resized = render_score_sequence(score, sources, registry, 0U, 7U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            expect(image.bytes[0U] == expected[static_cast<std::size_t>(receipt.frame_index)], "history shrink retains newest; growth builds forward and clamps missing past"); return true;
        });
    expect(resized.ok(), "declared history depth may shrink and grow without an invalid previous-state error");
    auto disabled = initial; disabled.operators[0U].enabled = false;
    score.keyframes = {{0U, initial, ScoreTransition::hold}, {2U, disabled, ScoreTransition::hold}, {4U, initial, ScoreTransition::hold}};
    const auto bypass = render_score_at_frame(score, sources, registry, 3U);
    const auto resumed = render_score_at_frame(score, sources, registry, 4U);
    const auto after = render_score_at_frame(score, sources, registry, 5U);
    expect(bypass.ok() && bypass.image->bytes[0U] == 30U, "disabled score operator is exact bypass");
    expect(resumed.ok() && resumed.image->bytes[0U] == 40U, "reenabled operator begins with empty state at its semantic frame");
    expect(after.ok() && after.image->bytes[0U] == 40U, "history age counts consecutive frames after reenabling");
}

void test_static_compatibility(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{patterned(0U)};
    Genome genome; genome.root_seed = RootSeed{0x0123456789abcdefULL};
    genome.operators = {temporal(kFaultRasterSync, 1U), feedback(2U), temporal(kFaultCodecPrediction, 3U),
        temporal(kFaultMotionLattice, 4U), temporal(kFaultChannelTime, 5U), temporal(kFaultHistoryCombine, 6U)};
    const auto score = score_for(sources, genome, 12U);
    const auto rendered = render_score_sequence(score, sources, registry, 0U, 12U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            const auto reference = render_pipeline_at_frame(sources[0U], genome, registry, receipt.frame_index);
            expect(reference.ok() && *reference.image == image, "single-keyframe score retains exact v1/R1 pipeline bytes"); return true;
        });
    expect(rendered.ok() && rendered.delivered_frames == 12U, "static compatibility sequence completes");
}

void test_interpolation_and_locks(FaultRegistry& registry) {
    OperatorDescriptor descriptor; descriptor.type_id = "score.numeric-probe";
    ParameterDescriptor signed_gene{"signed", ParameterKind::signed_integer}; signed_gene.mutation.domain = MutationDomain::signed_range;
    signed_gene.mutation.signed_min = std::numeric_limits<std::int64_t>::min(); signed_gene.mutation.signed_max = std::numeric_limits<std::int64_t>::max();
    ParameterDescriptor unsigned_gene{"unsigned", ParameterKind::unsigned_integer}; unsigned_gene.mutation.domain = MutationDomain::unsigned_range;
    unsigned_gene.mutation.unsigned_max = std::numeric_limits<std::uint64_t>::max();
    ParameterDescriptor mask{"mask", ParameterKind::unsigned_integer}; mask.mutation.domain = MutationDomain::bitmask;
    descriptor.parameters = {signed_gene, unsigned_gene, mask, {"flag", ParameterKind::boolean}, {"text", ParameterKind::text}};
    expect(registry.register_operator(descriptor, passthrough), "test numeric probe registers");
    OperatorInstance op; op.instance_id = {0U, 1U}; op.type_id = descriptor.type_id;
    op.parameters = {{"signed", std::numeric_limits<std::int64_t>::min()}, {"unsigned", std::numeric_limits<std::uint64_t>::max()},
        {"mask", std::uint64_t{0U}}, {"flag", false}, {"text", std::string{"first"}}};
    Genome first; first.operators.push_back(op); auto second = first; second.operators[0U].enabled = false;
    second.operators[0U].parameters = {{"signed", std::numeric_limits<std::int64_t>::max()}, {"unsigned", std::uint64_t{0U}},
        {"mask", std::uint64_t{255U}}, {"flag", true}, {"text", std::string{"second"}}};
    const std::vector<ImageBuffer> sources{solid(0U)};
    auto score = score_for(sources, first, 5U); score.keyframes.front().transition = ScoreTransition::morph;
    score.keyframes.push_back({4U, second, ScoreTransition::hold});
    const std::array<std::int64_t, 5U> signed_values{std::numeric_limits<std::int64_t>::min(), -4611686018427387905LL, -1LL,
        4611686018427387903LL, std::numeric_limits<std::int64_t>::max()};
    const std::array<std::uint64_t, 5U> unsigned_values{std::numeric_limits<std::uint64_t>::max(), 13835058055282163712ULL,
        9223372036854775808ULL, 4611686018427387904ULL, 0U};
    for (std::uint64_t frame = 0U; frame < 5U; ++frame) {
        const auto evaluated = evaluate_score_frame(score, registry.schema_registry(), frame);
        expect(evaluated.ok(), "full-range signed/unsigned rational interpolation evaluates"); if (!evaluated.ok()) continue;
        const auto& result = evaluated.plan->genome.operators[0U];
        expect(std::get<std::int64_t>(result.parameters.at("signed")) == signed_values[static_cast<std::size_t>(frame)], "signed interpolation covers INT64_MIN to INT64_MAX without overflow");
        expect(std::get<std::uint64_t>(result.parameters.at("unsigned")) == unsigned_values[static_cast<std::size_t>(frame)], "unsigned descending interpolation is exact through UINT64_MAX");
        expect(result.enabled == (frame < 2U) && std::get<bool>(result.parameters.at("flag")) == (frame >= 2U), "enabled and boolean genes switch at exact halfway");
        expect(std::get<std::uint64_t>(result.parameters.at("mask")) == (frame < 2U ? 0U : 255U), "bitmask remains discrete rather than becoming numeric interpolation");
        const auto morph = morph_genomes(first, second, registry.schema_registry(), {static_cast<std::uint32_t>(frame), 4U, {}});
        expect(morph.ok() && *morph.genome == evaluated.plan->genome, "score morph equals established compatible-genome policy");
    }
    score.keyframes.front().transition = ScoreTransition::hold;
    const auto held = evaluate_score_frame(score, registry.schema_registry(), 3U);
    expect(held.ok() && held.plan->genome == first, "hold transition waits until exact next keyframe");
    score.locks.parameters.push_back({op.instance_id, "signed"});
    expect(validate_score(score, registry.schema_registry()).has_value(), "conflicting locked keyframe value is rejected, not silently overridden");
    score.keyframes.back().genome.operators[0U].parameters["signed"] = op.parameters.at("signed");
    expect(!validate_score(score, registry.schema_registry()), "unchanged locked parameter is accepted");
    score.locks.operators.push_back(op.instance_id);
    expect(validate_score(score, registry.schema_registry()).has_value(), "whole-operator lock includes enabled state and every gene");
}

Score evolving_score(const std::vector<ImageBuffer>& sources) {
    Genome a; a.root_seed = {0x89abcdef01234567ULL};
    a.operators = {temporal(kFaultRasterSync, 1U), temporal(kFaultCodecPrediction, 2U),
        temporal(kFaultMotionLattice, 3U), temporal(kFaultChannelTime, 4U), temporal(kFaultHistoryCombine, 5U)};
    auto b = a; b.operators[0U].parameters["hsync_pixels"] = std::uint64_t{31U};
    b.operators[0U].parameters["field_mode"] = std::string{"progressive"};
    b.operators[1U].parameters["vector_radius"] = std::uint64_t{17U}; b.operators[1U].parameters["delay"] = std::uint64_t{1U};
    b.operators[2U].parameters["history_delay"] = std::uint64_t{3U}; b.operators[2U].parameters["amplitude_pixels"] = std::uint64_t{27U};
    b.operators[3U].parameters["b_delay"] = std::uint64_t{1U}; b.operators[4U].parameters["taps"] = std::uint64_t{2U};
    auto c = b; c.operators[1U].enabled = false; c.operators[2U].parameters["history_delay"] = std::uint64_t{1U};
    c.operators[4U].parameters["mode"] = std::string{"xor"};
    auto score = score_for(sources, a, 24U);
    score.keyframes = {{0U, a, ScoreTransition::morph}, {8U, b, ScoreTransition::hold},
        {12U, c, ScoreTransition::hold}, {16U, b, ScoreTransition::morph}, {23U, a, ScoreTransition::hold}};
    score.source_cues = {{0U, {0U, 1U, 2U}, 2U, ScoreSourceMode::ping_pong, true},
        {9U, {2U, 0U}, 3U, ScoreSourceMode::loop, false}, {18U, {1U, 2U}, 2U, ScoreSourceMode::hold, true}};
    score.reset_cues = {{6U, {a.operators[2U].instance_id}}, {15U, {}}};
    return score;
}

void test_stream_replay_and_cancellation(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{patterned(0U), patterned(1U), patterned(2U)};
    const auto score = evolving_score(sources); std::vector<ImageBuffer> frames; std::vector<std::string> receipts;
    const auto stream = render_score_sequence(score, sources, registry, 0U, score.frame_count,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            expect(receipt.frame_index == frames.size(), "score stream delivers increasing explicit global frames");
            frames.push_back(image); receipts.push_back(serialize_score_frame_receipt(receipt)); return true;
        });
    expect(stream.ok() && stream.delivered_frames == 24U && !stream.cancelled, "evolving multi-operator score streams complete");
    if (!stream.ok()) { std::cerr << stream.error->path << ": " << stream.error->message << '\n'; return; }
    for (const std::uint64_t frame : {23U, 0U, 8U, 14U, 4U, 18U, 23U, 12U, 17U, 6U}) {
        const auto replay = render_score_at_frame(score, sources, registry, frame);
        expect(replay.ok() && *replay.image == frames[static_cast<std::size_t>(frame)], "nonchronological random score replay matches streaming bytes");
        expect(replay.ok() && serialize_score_frame_receipt(*replay.receipt) == receipts[static_cast<std::size_t>(frame)], "independent replay receipt is byte-identical");
    }
    std::uint64_t next = 7U;
    const auto range = render_score_sequence(score, sources, registry, 7U, 20U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            expect(receipt.frame_index == next++, "delivery range starts after deterministic warmup");
            expect(image == frames[static_cast<std::size_t>(receipt.frame_index)], "warmup retains exact prior changing genomes and sources"); return true;
        });
    expect(range.ok() && range.delivered_frames == 13U, "half-open score subrange completes");
    const auto cancelled = render_score_sequence(score, sources, registry, 5U, 20U,
        [](const ScoreFrameReceipt& receipt, const ImageBuffer&) { return receipt.frame_index != 7U; });
    expect(cancelled.ok() && cancelled.cancelled && cancelled.delivered_frames == 3U, "cancellation includes last delivered frame and stops exactly there");
    const auto first_cancel = render_score_sequence(score, sources, registry, 0U, 20U,
        [](const ScoreFrameReceipt&, const ImageBuffer&) { return false; });
    expect(first_cancel.ok() && first_cancel.cancelled && first_cancel.delivered_frames == 1U, "first-frame cancellation is coherent");
    expect(!render_score_sequence(score, sources, registry, 0U, 1U, {}).ok(), "missing score callback rejected");
    expect(!render_score_sequence(score, sources, registry, 8U, 8U,
        [](const ScoreFrameReceipt&, const ImageBuffer&) { return true; }).ok(), "empty score interval rejected");
    expect(!render_score_at_frame(score, sources, registry, std::numeric_limits<std::uint64_t>::max()).ok(), "maximum frame rejected before increment overflow");
}

void test_strict_json_and_tampering(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{patterned(0U), patterned(1U), patterned(2U)};
    auto score = evolving_score(sources);
    score.locks.parameters.push_back({score.keyframes[0U].genome.operators[0U].instance_id, "period_frames"});
    const auto canonical = serialize_canonical_score(score);
    const auto parsed = parse_score(canonical, registry.schema_registry());
    expect(parsed.ok() && serialize_canonical_score(*parsed.score) == canonical, "strict score JSON roundtrip preserves canonical bytes");
    expect(parsed.ok() && score_identity_hex(*parsed.score) == score_identity_hex(score), "roundtrip preserves complete authored identity");
    const std::array<std::pair<std::string_view, std::string_view>, 12U> changes{{
        {"\"schema_version\":1", "\"schema_version\":2"}, {"\"policy_version\":1", "\"policy_version\":0"},
        {"\"engine_contract_version\":1", "\"engine_contract_version\":2"},
        {"\"frame_count\":24", "\"frame_count\":-1"}, {"\"frame_count\":24", "\"frame_count\":24.0"},
        {"\"frame_count\":24", "\"frame_count\":18446744073709551616"},
        {"\"frame_count\":24", "\"frame_count\":24,\"frame_count\":24"},
        {"\"frame_count\":24", "\"frame_count\":24,\"future\":true"},
        {"\"transition\":\"morph\"", "\"transition\":\"smoothstep\""},
        {"\"reset_history\":true", "\"reset_history\":1"}, {"\"mode\":\"ping-pong\"", "\"mode\":\"random\""},
        {"\"frames_per_source\":2", "\"frames_per_source\":0"}}};
    for (const auto& [from, to] : changes) expect(!parse_score(replace_one(canonical, from, to), registry.schema_registry()).ok(), "unsupported, duplicate, wrong-type or overflowing score field rejected");
    auto missing = canonical; missing.erase(missing.find("\"frame_count\":24,"), std::string_view{"\"frame_count\":24,"}.size());
    expect(!parse_score(missing, registry.schema_registry()).ok(), "missing required score field rejected");
    auto corrupted_genome_id = canonical;
    const auto offset = corrupted_genome_id.find("\"genome_identity\":\"") + std::string_view{"\"genome_identity\":\""}.size();
    corrupted_genome_id[offset] = corrupted_genome_id[offset] == '0' ? '1' : '0';
    expect(!parse_score(corrupted_genome_id, registry.schema_registry()).ok(), "embedded keyframe identity tampering rejected");
    auto invalid_utf8 = canonical; invalid_utf8.insert(invalid_utf8.begin() + 2, static_cast<char>(0xff));
    expect(!parse_score(invalid_utf8, registry.schema_registry()).ok(), "invalid UTF-8 score JSON rejected");
    expect(!parse_score(std::string(kMaximumScoreJsonBytes + 1U, ' '), registry.schema_registry()).ok(), "oversized JSON rejected before parsing");
    auto changed = sources; changed[2U].bytes[0U] ^= 1U; std::uint64_t callbacks{};
    const auto tampered = render_score_sequence(score, changed, registry, 0U, 1U,
        [&](const ScoreFrameReceipt&, const ImageBuffer&) { ++callbacks; return true; });
    expect(!tampered.ok() && callbacks == 0U, "every bank identity is verified even if the altered source is not sampled yet");
    changed = sources; std::swap(changed[0U], changed[1U]);
    expect(validate_score_sources(score, changed).has_value(), "reordered source bank rejected");
    changed.pop_back(); expect(validate_score_sources(score, changed).has_value(), "missing source bank entry rejected");
    changed = sources; changed[1U] = solid(0U, 11U, 17U);
    expect(validate_score_sources(score, changed).has_value(), "equal-byte-count but different source dimensions rejected");
    auto bad = score; bad.keyframes.back().genome.root_seed.value ^= 1U;
    expect(validate_score(bad, registry.schema_registry()).has_value(), "keyframe root seed drift rejected");
    bad = score; std::swap(bad.keyframes.back().genome.operators[0U], bad.keyframes.back().genome.operators[1U]);
    expect(validate_score(bad, registry.schema_registry()).has_value(), "keyframe topology reorder rejected");
    bad = score; bad.keyframes[1U].frame = 0U;
    expect(validate_score(bad, registry.schema_registry()).has_value(), "duplicate keyframe time rejected");
    bad = score; bad.source_cues[1U].source_indices = {64U};
    expect(validate_score(bad, registry.schema_registry()).has_value(), "source cue index outside bank rejected");
    bad = score; bad.reset_cues[0U].operators = {InstanceId{99U, 99U}};
    expect(validate_score(bad, registry.schema_registry()).has_value(), "reset target outside compatible stack rejected");
    bad = score; bad.reset_cues[0U].operators.push_back(bad.reset_cues[0U].operators.front());
    expect(validate_score(bad, registry.schema_registry()).has_value(), "duplicate reset target rejected");
    bad = score; bad.locks.parameters.push_back(bad.locks.parameters.front());
    expect(validate_score(bad, registry.schema_registry()).has_value(), "duplicate score lock rejected");
    bad = score; bad.keyframes.back().transition = ScoreTransition::morph;
    expect(validate_score(bad, registry.schema_registry()).has_value(), "final keyframe cannot contain an undefined outgoing morph");
    bad = score; bad.frame_count = 4097U;
    expect(validate_score(bad, registry.schema_registry()).has_value(), "score duration ceiling explicit");
}

void test_identity_vectors_and_set_order(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{solid(10U)};
    auto score = score_for(sources, Genome{}, 3U);
    expect(score_identity_hex(score) == "e135b505c86ea0c40b61c8a20cf4e1c741b0e9b7c5985783c73f1458a70c52cc", "independent empty-stack canonical score identity vector");
    const auto rendered = render_score_at_frame(score, sources, registry, 2U);
    expect(rendered.ok() && rendered.receipt->frame_identity == "80372f162723d5316bbb3dc7dc5801a5a9be97d2e02e8f6aa1f1334367aaa93a", "independent score-frame domain and ordering vector");
    score.frame_count = 4096U;
    const auto maximum = render_score_at_frame(score, sources, registry, 4095U);
    expect(maximum.ok() && *maximum.image == sources[0U], "inclusive maximum permitted frame is rendered without a one-past error");
    Genome genome; genome.operators = {feedback(1U), feedback(2U)};
    score = score_for(sources, genome, 3U);
    score.locks.operators = {genome.operators[1U].instance_id, genome.operators[0U].instance_id};
    score.locks.parameters = {{genome.operators[1U].instance_id, "amount_256"}, {genome.operators[0U].instance_id, "amount_256"}};
    score.reset_cues = {{2U, score.locks.operators}};
    const auto before = serialize_canonical_score(score);
    std::reverse(score.locks.operators.begin(), score.locks.operators.end());
    std::reverse(score.locks.parameters.begin(), score.locks.parameters.end());
    std::reverse(score.reset_cues.front().operators.begin(), score.reset_cues.front().operators.end());
    expect(!validate_score(score, registry.schema_registry()) && serialize_canonical_score(score) == before,
        "set-valued locks and targeted reset lists have canonical order independent of construction");
}

void test_resource_preflight_and_bad_executors(FaultRegistry& registry) {
    const auto callback = [](const ScoreFrameReceipt&, const ImageBuffer&) { ++executor_calls; return true; };
    OperatorDescriptor static_probe; static_probe.type_id = "score.work-probe";
    expect(registry.register_operator(static_probe, passthrough), "test work probe registers");
    OperatorInstance instance; instance.instance_id = {0U, 99U}; instance.type_id = static_probe.type_id;
    Genome genome; genome.operators.push_back(instance);
    {
        const std::vector<ImageBuffer> sources{solid(0U, 1024U, 1024U)};
        auto score = score_for(sources, genome, 513U); executor_calls = 0;
        const auto rejected = render_score_sequence(score, sources, registry, 0U, 513U, callback);
        expect(!rejected.ok() && rejected.error->code == ScoreErrorCode::resource_limit && executor_calls == 0,
            "work ceiling rejects before any executor or callback runs");
    }
    {
        const std::vector<ImageBuffer> sources{solid(0U, 2048U, 1024U)}; genome.operators.clear();
        for (std::uint64_t i = 0U; i < 5U; ++i) {
            auto op = temporal(kFaultChannelTime, i); op.parameters["r_delay"] = std::uint64_t{8U}; genome.operators.push_back(op);
        }
        const auto score = score_for(sources, genome, 1U); executor_calls = 0;
        const auto rejected = render_score_sequence(score, sources, registry, 0U, 1U, callback);
        expect(!rejected.ok() && rejected.error->message.find("256 MiB") != std::string::npos && executor_calls == 0,
            "aggregate declared history is capped before allocating any history");
    }
    {
        const std::vector<ImageBuffer> sources{solid(0U, 2048U, 1025U)}; genome.operators.resize(1U);
        auto score = score_for(sources, genome, 4U);
        score.keyframes[0U].genome.operators[0U].parameters["r_delay"] = std::uint64_t{1U};
        score.keyframes[0U].genome.operators[0U].parameters["b_delay"] = std::uint64_t{0U};
        score.keyframes[0U].genome.operators[0U].parameters["g_delay"] = std::uint64_t{0U};
        score.keyframes.push_back({3U, genome, ScoreTransition::hold}); executor_calls = 0;
        const auto rejected = render_score_sequence(score, sources, registry, 0U, 4U, callback);
        expect(!rejected.ok() && rejected.error->message.find("64 MiB") != std::string::npos && executor_calls == 0,
            "a later excessive depth rejects the whole request before delivering earlier frames");
    }
    const std::vector<ImageBuffer> tiny{solid(0U)};
    OperatorDescriptor invalid; invalid.type_id = "score.bad-state";
    expect(registry.register_temporal_operator(invalid, invalid_history), "bad-state test executor registers");
    instance.type_id = invalid.type_id; genome.operators = {instance}; executor_calls = 0;
    const auto bad_state = render_score_at_frame(score_for(tiny, genome, 1U), tiny, registry, 0U);
    expect(!bad_state.ok() && bad_state.error->pipeline_error.has_value() && executor_calls == 1,
        "invalid retained history is rejected with operator and frame context");
    invalid.type_id = "score.bad-estimate";
    expect(registry.register_temporal_operator(invalid, invalid_history, nullptr, true, oversized_estimate), "oversized-estimate test executor registers");
    instance.type_id = invalid.type_id; genome.operators = {instance}; executor_calls = 0;
    const auto bad_estimate = render_score_at_frame(score_for(tiny, genome, 1U), tiny, registry, 0U);
    expect(!bad_estimate.ok() && executor_calls == 0, "invalid estimator cannot execute before budget rejection");
    auto declared = score_for(tiny, Genome{}, 1U); declared.sources.clear();
    for (std::uint64_t i = 0U; i < 14U; ++i) declared.sources.push_back({sha256_hex(std::to_string(i)), 5000U, 1000U});
    expect(validate_score(declared, registry.schema_registry()).has_value(), "declared source bank over256MiB rejected without pixel allocation");
}

void test_cursor_reference_parity(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{patterned(0U), patterned(1U), patterned(2U)};
    const auto score = evolving_score(sources);
    auto caller_sources = sources; auto caller_score = score; auto caller_registry = registry;
    auto made = create_score_cursor(caller_score, caller_sources, caller_registry);
    expect(made.ok(), "cursor prepares immutable finite plans");
    if (!made.ok()) { std::cerr << made.error->message << '\n'; return; }
    auto& cursor = *made.cursor;
    caller_sources[0U].bytes[0U] ^= 255U; caller_score.keyframes[0U].genome.root_seed.value ^= 1U;
    MutationMetadata changed_metadata; changed_metadata.domain = MutationDomain::bitmask;
    expect(caller_registry.schema_registry().update_mutation_metadata(kFaultCodecPrediction, "vector_radius", changed_metadata), "caller registry can change independently");
    expect(cursor.identity() == score_identity_hex(score) && cursor.sources()[0U] == sources[0U], "caller source/score mutation cannot change cursor-owned copies");
    expect(!cursor.current_frame() && cursor.frame_plan(24U) == nullptr, "new cursor has no rendered frame and rejects an out-of-range plan");
    for (std::uint64_t frame = 0U; frame < score.frame_count; ++frame) {
        const auto incremental = cursor.next();
        const auto reference = render_score_at_frame(score, sources, registry, frame);
        expect(incremental.ok() && reference.ok() && *incremental.image == *reference.image, "every incremental score frame equals reference replay bytes");
        expect(incremental.ok() && reference.ok() && serialize_score_frame_receipt(*incremental.receipt) == serialize_score_frame_receipt(*reference.receipt), "every incremental frame has exact reference receipt");
        const auto evaluated = evaluate_score_frame(score, registry.schema_registry(), frame);
        const auto* plan = cursor.frame_plan(frame);
        expect(evaluated.ok() && plan != nullptr && plan->genome == evaluated.plan->genome && plan->source_index == evaluated.plan->source_index &&
            plan->source_cue_frame == evaluated.plan->source_cue_frame && plan->reset_all_history == evaluated.plan->reset_all_history && plan->reset_operators == evaluated.plan->reset_operators,
            "immutable prepared frame plan equals public reference evaluation");
    }
    expect(cursor.stats().executed_ticks == 24U, "sequential playback executes24 ticks rather than300 replay-prefix ticks");
    expect(!cursor.next().ok() && cursor.current_frame() == 23U, "past-end next preserves valid cursor state");
    const auto same = cursor.seek(23U);
    expect(same.ok() && cursor.stats().executed_ticks == 24U, "same-frame seek reuses cached canonical result");
    std::uint64_t expected_ticks = 24U; std::uint64_t previous = 23U;
    for (const std::uint64_t frame : {3U, 17U, 6U, 6U, 19U, 0U, 23U}) {
        expected_ticks += frame < previous ? frame + 1U : frame - previous;
        const auto replay = cursor.seek(frame); const auto reference = render_score_at_frame(score, sources, registry, frame);
        expect(replay.ok() && reference.ok() && *replay.image == *reference.image &&
            serialize_score_frame_receipt(*replay.receipt) == serialize_score_frame_receipt(*reference.receipt), "shuffled cursor seeks preserve full score history and receipt");
        expect(cursor.stats().executed_ticks == expected_ticks, "cursor executes only required missing or reset replay ticks");
        previous = frame;
    }
    const auto saved = cursor.seek(23U);
    cursor.reset();
    expect(!cursor.current_frame(), "explicit cursor reset clears output position");
    const auto initial = cursor.next();
    const auto original = render_score_at_frame(score, sources, registry, 23U);
    expect(initial.ok() && initial.receipt->frame_index == 0U, "next after explicit reset returns frame0");
    expect(saved.ok() && original.ok() && *saved.image == *original.image, "returned cursor image owns pixels independently of later reset");
    expect(!cursor.seek(std::numeric_limits<std::uint64_t>::max()).ok() && cursor.current_frame() == 0U, "invalid cursor seek leaves committed state unchanged");
}

void test_cursor_cancellation_and_recovery(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{patterned(0U), patterned(1U), patterned(2U)};
    const auto score = evolving_score(sources); auto made = create_score_cursor(score, sources, registry);
    expect(made.ok(), "cancellation test cursor creates"); if (!made.ok()) return;
    auto& cursor = *made.cursor;
    const auto cancelled = cursor.render_sequence(4U, 12U,
        [](const ScoreFrameReceipt& receipt, const ImageBuffer&) { return receipt.frame_index != 6U; });
    expect(cancelled.ok() && cancelled.cancelled && cancelled.delivered_frames == 3U && cursor.current_frame() == 6U,
        "cursor cancellation retains the last delivered canonical frame and history");
    expect(cursor.stats().executed_ticks == 7U, "cursor cancellation never executes after requested stop");
    const auto resumed = cursor.render_sequence(6U, 10U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            const auto reference = render_score_at_frame(score, sources, registry, receipt.frame_index);
            expect(reference.ok() && *reference.image == image, "cached-first resume matches reference sequence"); return true;
        });
    expect(resumed.ok() && resumed.delivered_frames == 4U && cursor.stats().executed_ticks == 10U,
        "resume may redeliver cached frame without repeating its tick");
    const auto backward = cursor.render_sequence(2U, 5U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            const auto reference = render_score_at_frame(score, sources, registry, receipt.frame_index);
            expect(reference.ok() && *reference.image == image, "backward sequence request rebuilds correct changing history"); return true;
        });
    expect(backward.ok() && backward.delivered_frames == 3U && cursor.stats().executed_ticks == 15U,
        "backward sequence executes full bounded warmup");
    const auto reentrant = cursor.render_sequence(5U, 6U,
        [&](const ScoreFrameReceipt&, const ImageBuffer&) {
            expect(!cursor.seek(0U).ok(), "reentrant cursor seek is rejected before state mutation");
            bool caught = false;
            try { cursor.reset(); } catch (const std::logic_error&) { caught = true; }
            expect(caught, "reentrant cursor reset cannot invalidate callback references"); return true;
        });
    expect(reentrant.ok() && cursor.current_frame() == 5U, "caught reentrancy failures preserve callback frame");
    bool callback_threw = false;
    try {
        static_cast<void>(cursor.render_sequence(6U, 8U,
            [](const ScoreFrameReceipt&, const ImageBuffer&) -> bool { throw std::runtime_error("simulated output writer failure"); }));
    } catch (const std::runtime_error&) { callback_threw = true; }
    expect(callback_threw && !cursor.current_frame(), "callback exception discards private replay state and unlocks cursor");
    const auto recovered = cursor.seek(6U); const auto reference = render_score_at_frame(score, sources, registry, 6U);
    expect(recovered.ok() && reference.ok() && *recovered.image == *reference.image, "cursor can recover exact reference state after callback exception");

    const std::vector<ImageBuffer> tiny{solid(0U), solid(80U), solid(160U)};
    Genome good; good.operators.push_back(feedback(1U));
    OperatorInstance xor_op; xor_op.instance_id = {1U, 2U}; xor_op.type_id = "fault.byte-xor";
    xor_op.parameters = {{"mask", std::uint64_t{1U}}, {"channels", std::string{"rgb"}}}; good.operators.push_back(xor_op);
    Genome bad = good; bad.operators[1U].parameters["mask"] = std::uint64_t{999U};
    auto failing_score = score_for(tiny, good, 3U); failing_score.keyframes.push_back({2U, bad, ScoreTransition::hold});
    failing_score.source_cues.front().source_indices = {0U, 1U, 2U};
    auto failing = create_score_cursor(failing_score, tiny, registry);
    expect(failing.ok(), "executor semantic failures remain distinct from generic schema/preflight");
    if (failing.ok()) {
        const auto partial = failing.cursor->render_sequence(0U, 3U,
            [](const ScoreFrameReceipt&, const ImageBuffer&) { return true; });
        expect(!partial.ok() && partial.delivered_frames == 2U && partial.error->frame_index == 2U && !failing.cursor->current_frame(),
            "failed tick discards partial per-operator history and reports truthful delivered count");
        const auto retry = failing.cursor->seek(1U);
        expect(retry.ok() && retry.image->bytes[0U] == 41U, "retry after later operator failure cannot inherit partially updated feedback state");
    }
}

void test_cursor_plan_limits(const FaultRegistry& registry) {
    const std::vector<ImageBuffer> sources{solid(0U)};
    Genome large;
    for (std::uint64_t i = 0U; i < 64U; ++i) large.operators.push_back(feedback(i));
    const auto score = score_for(sources, large, 2048U);
    const auto cursor = create_score_cursor(score, sources, registry);
    expect(!cursor.ok() && cursor.error->code == ScoreErrorCode::resource_limit, "cursor plans obey explicit total operator-object ceiling");
    expect(render_score_at_frame(score, sources, registry, 0U).ok(), "reference API remains available for affordable prefixes beyond cursor plan limits");
    auto damaged = sources; damaged[0U].bytes[0U] ^= 1U;
    expect(!create_score_cursor(score, damaged, registry).ok(), "cursor rejects altered source bank before preparing playback");
}

}  // namespace

int main() {
    auto registry = make_default_fault_registry();
    test_source_sampling(registry);
    test_carried_feedback_known_answers(registry);
    test_targeted_state_and_global_frame(registry);
    test_history_resize_and_bypass(registry);
    test_static_compatibility(registry);
    test_interpolation_and_locks(registry);
    test_stream_replay_and_cancellation(registry);
    test_strict_json_and_tampering(registry);
    test_identity_vectors_and_set_order(registry);
    test_resource_preflight_and_bad_executors(registry);
    test_cursor_reference_parity(registry);
    test_cursor_cancellation_and_recovery(registry);
    test_cursor_plan_limits(registry);
    if (failures != 0) { std::cerr << failures << " authored score failures\n"; return 1; }
    std::cout << "FAULTMINE authored score contracts passed\n";
    return 0;
}
