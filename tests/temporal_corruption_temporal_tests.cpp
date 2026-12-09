#include "faultmine/temporal_corruption_temporal.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/score.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <initializer_list>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
using U = std::uint64_t;
using I = std::int64_t;
using S = std::string;
int failures{};
int executor_calls{};

void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer solid(const std::uint8_t value, const std::uint32_t width = 1U, const std::uint32_t height = 1U) {
    auto result = make_rgba8_image(width, height);
    if (!result.ok()) throw std::runtime_error(result.error->message);
    for (std::size_t i = 0U; i < result.image->bytes.size(); i += 4U) {
        result.image->bytes[i] = value;
        result.image->bytes[i + 1U] = value;
        result.image->bytes[i + 2U] = value;
        result.image->bytes[i + 3U] = 73U;
    }
    return std::move(*result.image);
}
ImageBuffer row(const std::initializer_list<std::uint8_t> values) {
    auto image = solid(0U, static_cast<std::uint32_t>(values.size()), 1U);
    std::size_t index{};
    for (const auto value : values) {
        for (std::size_t c = 0U; c < 3U; ++c) image.bytes[index + c] = value;
        index += 4U;
    }
    return image;
}
ImageBuffer fixture(const std::uint32_t width = 17U, const std::uint32_t height = 11U) {
    auto image = solid(0U, width, height);
    for (std::size_t p = 0U; p < image.bytes.size(); ++p) image.bytes[p] = static_cast<std::uint8_t>((p * 37U + p / 7U) % 256U);
    image.bytes[3U] = 0U; // RGB under transparent alpha remains part of identity.
    return image;
}
OperatorInstance make(const char* type, const U ordinal = 1U) {
    const auto result = make_temporal_corruption_temporal_operator(type, InstanceId{0x54434f5252555054ULL, ordinal});
    if (!result) throw std::runtime_error("temporal-corruption factory is missing");
    return *result;
}
Genome genome(const OperatorInstance& op) {
    Genome result;
    result.root_seed = RootSeed{0x0123456789abcdefULL};
    result.operators.push_back(op);
    return result;
}
Score score_for(const std::span<const ImageBuffer> sources, const Genome& genes, const U count) {
    Score result;
    result.frame_count = count;
    for (const auto& source : sources) result.sources.push_back({source_identity_hex(source), source.width, source.height});
    result.keyframes.push_back({0U, genes, ScoreTransition::hold});
    return result;
}
OperatorInstance scalar_memory() {
    auto op = make(kFaultMemoryReconstruction);
    op.parameters["age_period"] = U{255};
    op.parameters["decay_256"] = U{128};
    op.parameters["failure_high"] = U{4};
    op.parameters["recovery_low"] = U{1};
    op.parameters["damage_rate"] = U{2};
    op.parameters["repair_rate"] = U{2};
    op.parameters["repair_mix_256"] = U{128};
    op.parameters["neighbor_coupling"] = U{0};
    op.parameters["trigger_threshold"] = U{0};
    op.parameters["initial_stress"] = U{0};
    op.parameters["initial_variation"] = U{0};
    op.parameters["memory_dx"] = I{0};
    op.parameters["memory_dy"] = I{0};
    return op;
}
OperatorInstance line_fracture() {
    auto op = make(kFaultExcitableFracture);
    op.parameters["spread_pixels"] = U{1};
    op.parameters["activation_threshold"] = U{1};
    op.parameters["charge_decay"] = U{0};
    op.parameters["coupling"] = U{1};
    op.parameters["active_ticks"] = U{2};
    op.parameters["refractory_ticks"] = U{2};
    op.parameters["trigger_threshold"] = U{0};
    op.parameters["seed_x_256"] = U{0};
    op.parameters["seed_y_256"] = U{0};
    op.parameters["seed_radius"] = U{0};
    op.parameters["direction"] = S{"right"};
    op.parameters["address_step"] = I{0};
    op.parameters["xor_mask"] = U{128};
    op.parameters["recovery_256"] = U{256};
    op.parameters["boundary"] = S{"fill"};
    return op;
}

void test_analytic_sequences(const FaultRegistry& registry) {
    const auto input = row({0U, 32U, 64U, 96U, 128U});
    const auto genes = genome(line_fracture());
    const std::array<std::array<std::uint8_t, 5U>, 7U> answers{{
        {0U, 32U, 64U, 96U, 128U}, {128U, 160U, 64U, 96U, 128U},
        {0U, 32U, 192U, 96U, 128U}, {0U, 32U, 64U, 224U, 128U},
        {0U, 32U, 64U, 96U, 0U}, {0U, 32U, 64U, 96U, 128U},
        {0U, 32U, 64U, 96U, 128U}}};
    for (std::size_t f = 0U; f < answers.size(); ++f) {
        const auto rendered = render_pipeline_at_frame(input, genes, registry, static_cast<U>(f));
        expect(rendered.ok(), "one-sided excitable front renders");
        if (!rendered.ok()) continue;
        for (std::size_t x = 0U; x < answers[f].size(); ++x) {
            for (std::size_t c = 0U; c < 3U; ++c) expect(rendered.image->bytes[x * 4U + c] == answers[f][x], "synchronous front has exact analytical RGB");
            expect(rendered.image->bytes[x * 4U + 3U] == 73U, "front preserves current alpha");
        }
    }
    auto slow = genes;
    slow.operators.front().parameters["clock_frames"] = U{2};
    const auto f1 = render_pipeline_at_frame(input, slow, registry, 1U);
    const auto f2 = render_pipeline_at_frame(input, slow, registry, 2U);
    const auto f3 = render_pipeline_at_frame(input, slow, registry, 3U);
    const auto fast1 = render_pipeline_at_frame(input, genes, registry, 1U);
    expect(f1.ok() && *f1.image == input, "clock holds initial output before the first update");
    expect(f2.ok() && fast1.ok() && *f2.image == *fast1.image, "global clock phase advances on an exact tick");
    expect(f2.ok() && f3.ok() && *f2.image == *f3.image, "clock hold does not take an accidental extra state step");

    const auto constant = solid(200U);
    const auto memory = genome(scalar_memory());
    constexpr std::array<std::uint8_t, 7U> repair{200U, 100U, 150U, 175U, 188U, 94U, 147U};
    for (std::size_t f = 0U; f < repair.size(); ++f) {
        const auto rendered = render_pipeline_at_frame(constant, memory, registry, static_cast<U>(f));
        expect(rendered.ok() && rendered.image->bytes[0U] == repair[f], "hysteresis enters and leaves recovery at exact thresholds");
    }
    auto eroding = scalar_memory();
    eroding.parameters["damage_rate"] = U{0};
    eroding.parameters["age_period"] = U{1};
    eroding.parameters["decay_256"] = U{256};
    constexpr std::array<std::uint8_t, 9U> lost{255U, 254U, 252U, 248U, 240U, 224U, 192U, 128U, 128U};
    for (std::size_t f = 0U; f < lost.size(); ++f) {
        const auto rendered = render_pipeline_at_frame(solid(255U), genome(eroding), registry, static_cast<U>(f));
        expect(rendered.ok() && rendered.image->bytes[0U] == lost[f], "age drops exact low bitplanes and saturates at seven");
    }
    const std::vector<ImageBuffer> bank{constant};
    auto reset = score_for(bank, memory, 7U);
    reset.reset_cues.push_back({3U, {}});
    constexpr std::array<std::uint8_t, 7U> restarted{200U, 100U, 150U, 200U, 100U, 150U, 175U};
    for (std::size_t f = 0U; f < restarted.size(); ++f) {
        const auto rendered = render_score_at_frame(reset, bank, registry, static_cast<U>(f));
        expect(rendered.ok() && rendered.image->bytes[0U] == restarted[f], "explicit reset discards both artificial-memory images");
    }
}

void test_private_state_and_edges(const FaultRegistry& registry) {
    auto op = scalar_memory();
    op.parameters["failure_high"] = U{255};
    op.parameters["damage_rate"] = U{0};
    op.parameters["decay_256"] = U{256};
    op.parameters["neighbor_coupling"] = U{128};
    op.parameters["boundary"] = S{"clamp"};
    const auto execute = registry.find_temporal_executor(op.type_id);
    expect(execute != nullptr, "memory executor is registered");
    if (execute == nullptr) return;
    const auto input = solid(200U, 2U, 1U);
    auto field = solid(0U, 2U, 1U);
    std::fill(field.bytes.begin(), field.bytes.end(), std::uint8_t{0U});
    field.bytes[1U] = 100U;
    OperatorTemporalState old;
    old.previous_output = input;
    old.private_field = std::make_shared<const ImageBuffer>(field);
    const auto original_field = old.private_field;
    ImageBuffer output;
    OperatorTemporalState next;
    const auto error = execute(input, output, op, RootSeed{1U}, 1U, &old, next);
    expect(!error && next.private_field != nullptr, "bounded immutable field advances");
    if (error || !next.private_field) return;
    expect(next.private_field->bytes[1U] == 88U && next.private_field->bytes[5U] == 12U, "neighbor diffusion reads a synchronous old field with signed division toward zero");
    expect(old.private_field == original_field && *old.private_field == field && *old.previous_output == input, "a transition cannot mutate previous state or source pixels");
    expect(next.private_field != old.private_field && next.history.empty(), "new state has private ownership and no hidden chronological queue");
    expect(execute(input, *old.previous_output, op, RootSeed{1U}, 1U, &old, next).has_value() && *old.previous_output == input,
        "direct executor refuses output aliases into prior retained pixels");
    expect(execute(input, output, op, RootSeed{1U}, 1U, &old, old).has_value() && old.private_field == original_field,
        "direct executor refuses previous/next state aliases before modifying state");

    auto bad = old;
    bad.private_field = std::make_shared<const ImageBuffer>(solid(0U));
    expect(execute(input, output, op, RootSeed{1U}, 1U, &bad, next).has_value(), "wrong private canvas is rejected");
    auto malformed = field;
    ++malformed.row_stride;
    bad.private_field = std::make_shared<const ImageBuffer>(malformed);
    expect(execute(input, output, op, RootSeed{1U}, 1U, &bad, next).has_value(), "malformed private stride is rejected");
    bad.private_field.reset();
    expect(execute(input, output, op, RootSeed{1U}, 1U, &bad, next).has_value(), "partial runtime state cannot silently reinitialize");
    malformed = field;
    malformed.bytes[2U] = 2U;
    bad.private_field = std::make_shared<const ImageBuffer>(malformed);
    expect(execute(input, output, op, RootSeed{1U}, 1U, &bad, next).has_value(), "nonbinary recovery latch is rejected");

    auto fracture = line_fracture();
    fracture.parameters["seed_mode"] = S{"luma"};
    fracture.parameters["seed_threshold"] = U{0};
    fracture.parameters["address_step"] = I{128};
    fracture.parameters["xor_mask"] = U{0};
    const auto ramp = row({10U, 20U, 30U});
    const std::array<const char*, 3U> boundaries{"fill", "clamp", "wrap"};
    const std::array<std::array<std::uint8_t, 3U>, 3U> boundary_answers{{{0U, 0U, 0U}, {10U, 10U, 10U}, {20U, 30U, 10U}}};
    for (std::size_t b = 0U; b < boundaries.size(); ++b) {
        fracture.parameters["boundary"] = S{boundaries[b]};
        const auto result = render_pipeline_at_frame(ramp, genome(fracture), registry, 1U);
        expect(result.ok(), "maximum signed displacement has defined image boundaries");
        if (result.ok()) for (std::size_t x = 0U; x < 3U; ++x) expect(result.image->bytes[x * 4U] == boundary_answers[b][x], "wrap/clamp/fill resolves the same logical address exactly");
    }

    fracture = line_fracture();
    fracture.parameters["seed_mode"] = S{"none"};
    fracture.parameters["trigger_threshold"] = U{50};
    const auto fire = registry.find_temporal_executor(fracture.type_id);
    expect(fire != nullptr, "fracture executor is registered");
    if (fire != nullptr) {
        OperatorTemporalState init, event_state;
        expect(!fire(solid(10U), output, fracture, RootSeed{1U}, 0U, nullptr, init), "event fixture initializes without a seeded disturbance");
        expect(!fire(solid(110U), output, fracture, RootSeed{1U}, 1U, &init, event_state) && output.bytes[0U] == 138U, "luminance threshold event activates deterministic old-image corruption");
        auto invalid = *init.private_field;
        invalid.bytes[1U] = 1U; invalid.bytes[2U] = 1U;
        init.private_field = std::make_shared<const ImageBuffer>(std::move(invalid));
        expect(fire(solid(10U), output, fracture, RootSeed{1U}, 1U, &init, event_state).has_value(), "impossible simultaneous active/refractory state is rejected");
    }

    auto neutral = scalar_memory();
    neutral.parameters["clock_frames"] = U{4};
    neutral.parameters["bit_mask"] = U{0};
    OperatorTemporalState retained;
    for (U frame = 0U; frame < 10U; ++frame) {
        auto changed = fixture(3U, 2U);
        changed.bytes[0U] = static_cast<std::uint8_t>(frame * 19U);
        changed.bytes[3U] = static_cast<std::uint8_t>(frame * 23U);
        OperatorTemporalState updated;
        const auto held = execute(changed, output, neutral, RootSeed{1U}, frame, frame == 0U ? nullptr : &retained, updated);
        expect(!held && output == changed, "zero bit mask passes current RGB and alpha on update and held ticks");
        retained = std::move(updated);
    }
}

void test_parameters_masks_and_replay(const FaultRegistry& registry) {
    const auto source = fixture();
    const auto saved = source;
    for (const auto* type : {kFaultExcitableFracture, kFaultMemoryReconstruction}) {
        const auto instance = make(type);
        const auto genes = genome(instance);
        const auto executor = registry.find_temporal_executor(type);
        auto input_alias = source;
        OperatorTemporalState alias_state;
        expect(executor != nullptr && executor(input_alias, input_alias, instance, genes.root_seed, 0U, nullptr, alias_state).has_value() && input_alias == source,
            "direct executor refuses source/output aliasing without modifying the source");
        const auto* descriptor = registry.schema_registry().find(type);
        expect(descriptor != nullptr && descriptor->minimum_topology_mutation_policy == 3U, "experimental type insertion is excluded from historical topology pools");
        const auto parsed = parse_genome(serialize_canonical_genome(genes), registry.schema_registry());
        expect(parsed.ok() && *parsed.genome == genes, "new temporal types use exact ordinary canonical genome round trip");
        const auto a = render_pipeline_at_frame(source, genes, registry, 19U);
        const auto b = render_pipeline_at_frame(source, genes, registry, 3U);
        const auto c = render_pipeline_at_frame(source, genes, registry, 19U);
        expect(a.ok() && b.ok() && c.ok() && *a.image == *c.image, "nonchronological replay never observes hidden process state");
        if (a.ok()) for (std::size_t p = 3U; p < source.bytes.size(); p += 4U) expect(a.image->bytes[p] == source.bytes[p], "all alpha bytes, including zero, remain exact");
        auto disabled = instance;
        disabled.enabled = false;
        const auto bypass = render_pipeline_at_frame(source, genome(disabled), registry, 19U);
        expect(bypass.ok() && *bypass.image == source, "disabled temporal type is exact input passthrough");
        auto masked = instance;
        masked.parameters["mask_mode"] = S{"none"};
        const auto no_pixels = render_pipeline_at_frame(source, genome(masked), registry, 19U);
        expect(no_pixels.ok() && *no_pixels.image == source, "empty mask has neutral pixels and no hidden propagation");
        masked.parameters["mask_mode"] = S{"left"};
        masked.parameters["mask_threshold"] = U{127};
        const auto left = render_pipeline_at_frame(source, genome(masked), registry, 11U);
        expect(left.ok(), "regional temporal mask renders");
        if (left.ok()) {
            for (std::uint32_t y = 0U; y < source.height; ++y) for (std::uint32_t x = 0U; x < source.width; ++x) {
                if (static_cast<U>(x) * 256U < static_cast<U>(source.width) * 128U) continue;
                const auto p = (static_cast<std::size_t>(y) * source.width + x) * 4U;
                expect(std::equal(source.bytes.begin() + static_cast<std::ptrdiff_t>(p), source.bytes.begin() + static_cast<std::ptrdiff_t>(p + 4U),
                    left.image->bytes.begin() + static_cast<std::ptrdiff_t>(p)), "unselected region stays byte exact through feedback");
            }
        }
        for (const auto* mode : {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}) {
            for (const bool invert : {false, true}) {
                masked.parameters["mask_mode"] = S{mode};
                masked.parameters["mask_scale"] = U{1};
                masked.parameters["mask_invert"] = invert;
                const auto rendered = render_pipeline_at_frame(source, genome(masked), registry, 3U);
                expect(rendered.ok(), "every mask and its complement has defined temporal behavior");
            }
        }
        for (const auto& [name, value] : instance.parameters) {
            auto invalid = instance;
            if (std::holds_alternative<U>(value)) invalid.parameters[name] = std::numeric_limits<U>::max();
            else if (std::holds_alternative<I>(value)) invalid.parameters[name] = std::numeric_limits<I>::min();
            else if (std::holds_alternative<S>(value)) invalid.parameters[name] = S{"invalid-choice"};
            else continue;
            expect(!render_pipeline_at_frame(source, genome(invalid), registry, 0U).ok(), "out-of-range numeric and choice parameters reject before initialization");
        }
        if (descriptor != nullptr) {
            for (const auto& parameter : descriptor->parameters) {
                if (parameter.name == "failure_high" || parameter.name == "recovery_low") continue;
                if (parameter.kind != ParameterKind::signed_integer && parameter.kind != ParameterKind::unsigned_integer) continue;
                for (const bool maximum : {false, true}) {
                    auto extreme = instance;
                    if (parameter.kind == ParameterKind::signed_integer) extreme.parameters[parameter.name] = maximum ? parameter.mutation.signed_max : parameter.mutation.signed_min;
                    else extreme.parameters[parameter.name] = maximum ? parameter.mutation.unsigned_max : parameter.mutation.unsigned_min;
                    expect(render_pipeline_at_frame(source, genome(extreme), registry, 2U).ok(), "legal numeric endpoints stay safe and renderable");
                }
            }
        }
        for (const auto* boundary : {"wrap", "clamp", "fill"}) {
            auto edge = instance; edge.parameters["boundary"] = S{boundary};
            const std::array<std::pair<std::uint32_t, std::uint32_t>, 4U> dimensions{{{1U, 1U}, {1U, 7U}, {7U, 1U}, {3U, 5U}}};
            for (const auto& [width, height] : dimensions) {
                expect(render_pipeline_at_frame(fixture(width, height), genome(edge), registry, 7U).ok(), "degenerate one-pixel and odd-sized canvases remain bounded");
            }
        }
        expect(!render_pipeline_at_frame(source, genes, registry, 4096U).ok(), "4097 replay ticks exceed the unchanged 4096 tick limit");
        expect(!render_pipeline_at_frame(source, genes, registry, std::numeric_limits<U>::max()).ok(), "frame counter overflow rejects before execution");
    }
    auto invalid_hysteresis = make(kFaultMemoryReconstruction);
    invalid_hysteresis.parameters["failure_high"] = U{24};
    invalid_hysteresis.parameters["recovery_low"] = U{24};
    expect(!render_pipeline(source, genome(invalid_hysteresis), registry).ok(), "equal hysteresis thresholds cannot collapse the state contract");
    expect(source == saved, "all temporal operations leave the caller source immutable");

    auto barrier = line_fracture();
    barrier.parameters["mask_mode"] = S{"checker"};
    barrier.parameters["mask_scale"] = U{1};
    const auto blocked = render_pipeline_at_frame(row({20U, 40U, 60U, 80U, 100U}), genome(barrier), registry, 2U);
    expect(blocked.ok() && blocked.image->bytes[8U] == 60U && blocked.image->bytes[16U] == 100U,
        "a masked gap blocks nearest-neighbor activation instead of hiding a propagating state");
}

void test_stream_cursor_and_sources(const FaultRegistry& registry) {
    const auto source = fixture();
    auto genes = genome(make(kFaultExcitableFracture, 1U));
    genes.operators.push_back(make(kFaultMemoryReconstruction, 2U));
    std::vector<ImageBuffer> frames;
    const auto stream = render_pipeline_sequence(source, genes, registry, 0U, 24U,
        [&](const U frame, const ImageBuffer& image) {
            expect(frame == static_cast<U>(frames.size()), "stream callback order is canonical");
            frames.push_back(image); return true;
        });
    expect(stream.ok() && !stream.cancelled && stream.delivered_frames == 24U, "composed temporal mechanisms stream one bounded replay");
    for (const U frame : {23U, 2U, 19U, 0U, 12U}) {
        const auto fresh = render_pipeline_at_frame(source, genes, registry, frame);
        expect(fresh.ok() && frames.size() == 24U && *fresh.image == frames[static_cast<std::size_t>(frame)], "stream frames equal independent replay from zero");
    }
    const auto cancelled = render_pipeline_sequence(source, genes, registry, 4U, 20U,
        [](const U frame, const ImageBuffer&) { return frame < 7U; });
    expect(cancelled.ok() && cancelled.cancelled && cancelled.delivered_frames == 4U, "cancellation reports delivered range after warmup exactly");

    auto second = source;
    second.bytes[0U] ^= 255U; second.bytes[3U] ^= 255U;
    const std::vector<ImageBuffer> sources{source, second};
    auto score = score_for(sources, genes, 24U);
    score.source_cues.push_back({8U, {1U}, 1U, ScoreSourceMode::hold, false});
    score.reset_cues.push_back({12U, {genes.operators.front().instance_id}});
    auto bypass = genes; bypass.operators.front().enabled = false;
    score.keyframes.push_back({16U, bypass, ScoreTransition::hold});
    score.keyframes.push_back({18U, genes, ScoreTransition::hold});
    const auto reopened = parse_score(serialize_canonical_score(score), registry.schema_registry());
    expect(reopened.ok() && serialize_canonical_score(*reopened.score) == serialize_canonical_score(score), "editable temporal score preserves clocks, reset cues, source identities, and exact genomes");
    auto made = create_score_cursor(score, sources, registry);
    expect(made.ok(), "mixed temporal score cursor preflights bounded source/state/work memory");
    if (!made.ok()) { std::cerr << made.error->message << '\n'; return; }
    auto& cursor = *made.cursor;
    for (const U frame : {0U, 1U, 8U, 12U, 18U, 23U, 7U, 23U, 0U}) {
        const auto accelerated = cursor.seek(frame);
        const auto reference = render_score_at_frame(score, sources, registry, frame);
        expect(accelerated.ok() && reference.ok() && *accelerated.image == *reference.image, "source cuts, targeted reset, bypass, reenable and backward seek equal fresh score replay");
        expect(accelerated.ok() && reference.ok() && serialize_score_frame_receipt(*accelerated.receipt) == serialize_score_frame_receipt(*reference.receipt),
            "accelerated and reference frames carry byte-exact receipts");
    }
    const auto paused_ticks = cursor.stats().executed_ticks;
    expect(cursor.seek(0U).ok() && cursor.stats().executed_ticks == paused_ticks, "paused same-frame previews reuse bytes without advancing dynamics");
    cursor.reset();
    const auto partial = cursor.render_sequence(0U, 24U,
        [](const ScoreFrameReceipt& receipt, const ImageBuffer&) { return receipt.frame_index < 5U; });
    expect(partial.ok() && partial.cancelled && partial.delivered_frames == 6U, "cursor cancellation preserves honest delivered count");
    const auto resumed = cursor.seek(23U);
    const auto independent = render_score_at_frame(score, sources, registry, 23U);
    expect(resumed.ok() && independent.ok() && *resumed.image == *independent.image, "resumption after cancellation reproduces the canonical final frame");
    auto tampered = sources; tampered.front().bytes[3U] ^= 1U;
    expect(!create_score_cursor(score, tampered, registry).ok(), "changed source alpha is rejected by immutable source identity");
    expect(!render_score_at_frame(score, tampered, registry, 0U).ok(), "reference replay rejects altered source bytes before rendering");
    expect(!render_score_at_frame(score, std::span<const ImageBuffer>{sources.data(), 1U}, registry, 0U).ok(), "missing source-bank entry is explicit");
}

std::optional<std::string> probe(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance&, RootSeed) {
    ++executor_calls; output = input; return std::nullopt;
}
std::optional<std::string> huge_workspace(const ImageBuffer&, const OperatorInstance&, OperatorWorkspaceEstimate& estimate) {
    estimate = {kMaximumTemporalWorkingSetBytes + 1U, 0U, 0U}; return std::nullopt;
}
std::optional<std::string> overflowing_workspace(const ImageBuffer&, const OperatorInstance&, OperatorWorkspaceEstimate& estimate) {
    estimate = {std::numeric_limits<std::size_t>::max(), 1U, 0U}; return std::nullopt;
}
std::optional<std::string> no_workspace(const ImageBuffer&, const OperatorInstance&, OperatorWorkspaceEstimate& estimate) {
    estimate = {}; return std::nullopt;
}
std::optional<std::string> two_state_workspace(const ImageBuffer& input, const OperatorInstance&, OperatorWorkspaceEstimate& estimate) {
    estimate = {0U, input.bytes.size() * 2U, input.bytes.size()}; return std::nullopt;
}
std::optional<std::string> undeclared_field_workspace(const ImageBuffer& input, const OperatorInstance&, OperatorWorkspaceEstimate& estimate) {
    estimate = {0U, input.bytes.size() * 2U, 0U}; return std::nullopt;
}
std::optional<std::string> two_history(const ImageBuffer& input, const OperatorInstance&, std::size_t& bytes) {
    bytes = input.bytes.size() * 2U; return std::nullopt;
}
std::optional<std::string> one_history(const ImageBuffer& input, const OperatorInstance&, std::size_t& bytes) {
    bytes = input.bytes.size(); return std::nullopt;
}
std::optional<std::string> eight_history(const ImageBuffer& input, const OperatorInstance&, std::size_t& bytes) {
    bytes = input.bytes.size() * 8U; return std::nullopt;
}
std::optional<std::string> no_history(const ImageBuffer&, const OperatorInstance&, std::size_t& bytes) {
    bytes = 0U; return std::nullopt;
}
std::optional<std::string> fabricated_state(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance,
    RootSeed, U, const OperatorTemporalState*, OperatorTemporalState& next) {
    ++executor_calls; output = input; next.previous_output = input;
    next.private_field = std::make_shared<const ImageBuffer>(instance.type_id == "test.bad-private-canvas" ? solid(0U) : input);
    if (instance.type_id == "test.too-many-state-images") {
        for (std::size_t i = 0U; i < 8U; ++i) next.history.push_back(std::make_shared<const ImageBuffer>(input));
    }
    return std::nullopt;
}
std::optional<std::string> fail_on_three(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance&,
    RootSeed, const U frame, const OperatorTemporalState*, OperatorTemporalState&) {
    ++executor_calls;
    if (frame == 3U) return "intentional later-operator failure";
    output = input; return std::nullopt;
}
OperatorInstance test_operator(const char* type, const U ordinal = 900U) {
    OperatorInstance op; op.type_id = type; op.instance_id = {0x54455354424f554eULL, ordinal}; return op;
}

void test_resource_preflight_and_cleanup(FaultRegistry registry) {
    const auto source = solid(200U);
    const auto memory = genome(scalar_memory());
    PipelineMemoryEstimate report;
    expect(!estimate_pipeline_memory(source, memory, registry, report), "new operator exposes pure bounded memory preflight");
    expect(report.source_bytes == 4U && report.retained_history_bytes == 8U && report.private_field_bytes == 4U &&
        report.working_bytes == 16U && report.peak_bytes == 28U && report.strict_peak_limit,
        "pipeline counts source, old output/field, new output/field and current/output buffers without double counting private state");
    const std::vector<ImageBuffer> one{source};
    auto prepared = create_score_cursor(score_for(one, memory, 4U), one, registry);
    expect(prepared.ok(), "small cursor memory fixture prepares");
    if (prepared.ok()) {
        const auto cursor_report = prepared.cursor->memory_estimate();
        expect(cursor_report.source_bytes == 4U && cursor_report.retained_history_bytes == 8U &&
            cursor_report.private_field_bytes == 4U && cursor_report.working_bytes == 24U && cursor_report.peak_bytes == 36U,
            "cursor also budgets its cached output and one returned snapshot");
    }
    const std::array<std::pair<const char*, OperatorWorkspaceEstimator>, 2U> workspaces{{
        {"test.huge-workspace", huge_workspace}, {"test.overflow-workspace", overflowing_workspace}}};
    for (const auto& [type, estimator] : workspaces) {
        OperatorDescriptor descriptor; descriptor.type_id = type;
        expect(registry.register_operator(descriptor, probe, nullptr, estimator), "workspace test executor registers");
        const auto genes = genome(test_operator(type)); executor_calls = 0;
        expect(!render_pipeline(source, genes, registry).ok() && executor_calls == 0, "peak bytes and checked-add overflow reject before any executor runs");
        expect(!create_score_cursor(score_for(one, genes, 2U), one, registry).ok() && executor_calls == 0, "cursor preflights full peak rather than relying on allocation failure");
    }
    OperatorDescriptor bounded; bounded.type_id = "test.bounded-visits";
    expect(registry.register_operator(bounded, probe, nullptr, no_workspace), "bounded work probe registers");
    {
        const auto large = solid(0U, 1024U, 1024U);
        executor_calls = 0;
        expect(!render_pipeline_at_frame(large, genome(test_operator("test.bounded-visits")), registry, 512U).ok() && executor_calls == 0,
            "512 Mi pixel-operator visits reject before the first canonical tick");
    }
    struct StateProbe { const char* type; TemporalHistoryEstimator history; OperatorWorkspaceEstimator workspace; };
    const std::array<StateProbe, 4U> malformed{{
        {"test.bad-private-canvas", two_history, two_state_workspace},
        {"test.too-many-state-images", eight_history, two_state_workspace},
        {"test.underdeclared-state", one_history, two_state_workspace},
        {"test.undeclared-private", two_history, undeclared_field_workspace}}};
    const std::vector<ImageBuffer> wide{solid(0U, 2U, 1U)};
    for (const auto& entry : malformed) {
        OperatorDescriptor descriptor; descriptor.type_id = entry.type;
        expect(registry.register_temporal_operator(descriptor, fabricated_state, nullptr, true, entry.history, entry.workspace), "malformed runtime-state probe registers");
        const auto genes = genome(test_operator(entry.type)); executor_calls = 0;
        expect(!render_pipeline(wide.front(), genes, registry).ok() && executor_calls == 1,
            "invalid canvas, too many slots, excess state or undeclared private field fails closed after executor return");
        executor_calls = 0;
        const auto score = score_for(wide, genes, 2U);
        const auto invalid = render_score_at_frame(score, wide, registry, 0U);
        expect(!invalid.ok() && executor_calls == 1, "score checks the same returned-state contract as pipeline replay");
    }

    OperatorDescriptor failing; failing.type_id = "test.failure-after-state-update";
    expect(registry.register_temporal_operator(failing, fail_on_three, nullptr, true, no_history, no_workspace), "post-state failure probe registers");
    auto cascade = memory;
    cascade.operators.push_back(test_operator(failing.type_id.c_str(), 901U));
    auto cursor = create_score_cursor(score_for(one, cascade, 6U), one, registry);
    expect(cursor.ok(), "failure-injection cursor prepares without executing");
    if (cursor.ok()) {
        const auto before = cursor.cursor->seek(2U);
        expect(before.ok(), "earlier ticks exist before failure");
        const auto failed = cursor.cursor->seek(3U);
        expect(!failed.ok() && !cursor.cursor->current_frame(), "later-operator error discards the partially updated whole tick");
        const auto retry = cursor.cursor->seek(2U);
        expect(before.ok() && retry.ok() && *before.image == *retry.image, "retry cannot inherit private state advanced by a failed tick");
        bool caught = false;
        try {
            static_cast<void>(cursor.cursor->render_sequence(0U, 3U,
                [](const ScoreFrameReceipt&, const ImageBuffer&) -> bool { throw std::runtime_error("deliberate callback interruption"); }));
        } catch (const std::runtime_error&) { caught = true; }
        expect(caught && !cursor.cursor->current_frame(), "exceptional callback interruption clears private state and releases the reentrancy guard");
        const auto after = cursor.cursor->seek(2U);
        expect(before.ok() && after.ok() && *before.image == *after.image, "cursor remains reusable after exception cleanup");
    }
    {
        const auto too_large = solid(0U, 8388609U, 1U);
        const auto rejected = render_pipeline(too_large, memory, registry);
        expect(!rejected.ok() && rejected.error->message.find("64 MiB") != std::string::npos,
            "previous output plus private field share the unchanged 64 MiB per-operator limit");
    }
    {
        const auto maximum = solid(0U, 8388608U, 1U); // F=32 MiB; each operator declares 2F.
        auto crowd = genome(make(kFaultMemoryReconstruction, 1U));
        for (U id = 2U; id <= 5U; ++id) crowd.operators.push_back(make(kFaultMemoryReconstruction, id));
        const auto rejected = render_pipeline(maximum, crowd, registry);
        expect(!rejected.ok() && rejected.error->message.find("256 MiB") != std::string::npos,
            "aggregate preflight counts every operator's artificial field with its history");
    }
}

void test_global_clock_after_reset(const FaultRegistry& registry) {
    auto op = scalar_memory();
    op.parameters["clock_frames"] = U{2};
    const std::vector<ImageBuffer> sources{solid(200U)};
    auto score = score_for(sources, genome(op), 7U);
    score.reset_cues.push_back({3U, {}});
    constexpr std::array<std::uint8_t, 7U> values{200U, 200U, 100U, 200U, 100U, 100U, 150U};
    for (std::size_t frame = 0U; frame < values.size(); ++frame) {
        const auto result = render_score_at_frame(score, sources, registry, static_cast<U>(frame));
        expect(result.ok() && result.image->bytes[0U] == values[frame], "reset initializes at its cue and preserves the global multirate clock phase");
    }
}

}  // namespace

int main() {
    try {
        auto registry = make_default_fault_registry();
        if (registry.schema_registry().find(kFaultExcitableFracture) == nullptr) register_temporal_corruption_temporal(registry);
        test_analytic_sequences(registry);
        test_private_state_and_edges(registry);
        test_parameters_masks_and_replay(registry);
        test_stream_cursor_and_sources(registry);
        test_resource_preflight_and_cleanup(registry);
        test_global_clock_after_reset(registry);
    } catch (const std::exception& exception) {
        ++failures; std::cerr << "Unexpected temporal test exception: " << exception.what() << '\n';
    }
    if (failures != 0) { std::cerr << failures << " temporal-corruption failures\n"; return 1; }
    std::cout << "FAULTMINE temporal-corruption dynamics passed\n";
    return 0;
}
