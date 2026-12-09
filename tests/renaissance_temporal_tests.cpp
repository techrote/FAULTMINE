#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/image.hpp"
#include "faultmine/temporal.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace faultmine::core;
int failures = 0;
void expect(bool condition, std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer fixture(std::uint32_t width = 17U, std::uint32_t height = 11U) {
    auto created = make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error(created.error->message);
    auto& image = *created.image;
    for (std::uint32_t y = 0U; y < height; ++y) {
        for (std::uint32_t x = 0U; x < width; ++x) {
            const auto i = (static_cast<std::size_t>(y) * width + x) * 4U;
            image.bytes[i] = static_cast<std::uint8_t>((x * 29U + y * 7U) % 256U);
            image.bytes[i + 1U] = static_cast<std::uint8_t>((x * 13U + y * 41U) % 256U);
            image.bytes[i + 2U] = static_cast<std::uint8_t>((x * 53U + y * 19U) % 256U);
            image.bytes[i + 3U] = static_cast<std::uint8_t>(128U + ((x + y) % 128U));
        }
    }
    return std::move(image);
}
OperatorInstance make(const char* type, std::uint64_t low = 1U) {
    auto op = make_renaissance_temporal_operator(type, InstanceId{0x2233445566778899ULL, low});
    if (!op) throw std::runtime_error("missing temporal default");
    return *op;
}
Genome genome(OperatorInstance op) {
    Genome result;
    result.root_seed = RootSeed{0x0123456789abcdefULL};
    result.operators.push_back(std::move(op));
    return result;
}
OperatorInstance moving_input() {
    auto op = make(kFaultRasterSync, 0U);
    op.parameters["hsync_pixels"] = std::uint64_t{0U};
    op.parameters["line_pitch_delta"] = std::int64_t{0};
    op.parameters["roll_pixels"] = std::int64_t{1};
    op.parameters["field_offset"] = std::int64_t{0};
    op.parameters["field_mode"] = std::string{"progressive"};
    return op;
}
void test_delay_known_answer(const FaultRegistry& registry) {
    const auto image = fixture(1U, 5U);
    auto op = make(kFaultChannelTime);
    op.parameters["g_delay"] = std::uint64_t{1U};
    op.parameters["b_delay"] = std::uint64_t{3U};
    auto g = genome(moving_input()); g.operators.push_back(op);
    const auto rendered = render_pipeline_at_frame(image, g, registry, 2U);
    expect(rendered.ok(), "channel time accepts moving input");
    if (!rendered.ok()) return;
    for (std::size_t y = 0U; y < 5U; ++y) {
        const auto dest = y * 4U;
        expect(rendered.image->bytes[dest] == image.bytes[((y + 3U) % 5U) * 4U], "R samples frame2");
        expect(rendered.image->bytes[dest + 1U] == image.bytes[((y + 4U) % 5U) * 4U + 1U], "G samples frame1");
        expect(rendered.image->bytes[dest + 2U] == image.bytes[dest + 2U], "unavailable B past clamps to frame0");
        expect(rendered.image->bytes[dest + 3U] == image.bytes[((y + 3U) % 5U) * 4U + 3U], "alpha delay0 samples current");
    }
    const auto initial = render_pipeline(image, genome(op), registry);
    expect(initial.ok() && *initial.image == image, "channel-time frame0 is passthrough");
}
void test_history_known_answers(const FaultRegistry& registry) {
    const auto image = fixture(1U, 5U);
    for (const auto mode : {"min", "max", "median", "xor", "bitplanes"}) {
        auto op = make(kFaultHistoryCombine);
        op.parameters["taps"] = std::uint64_t{3U};
        op.parameters["mode"] = std::string{mode};
        op.parameters["mix_256"] = std::uint64_t{256U};
        auto g = genome(moving_input()); g.operators.push_back(op);
        const auto rendered = render_pipeline_at_frame(image, g, registry, 2U);
        expect(rendered.ok(), "history mode renders");
        if (!rendered.ok()) continue;
        // Pixel0 R at frames2,1,0:21,28,0.
        const auto expected = std::string_view{mode} == "min" ? 0U :
            std::string_view{mode} == "max" ? 28U : std::string_view{mode} == "median" ? 21U :
            std::string_view{mode} == "xor" ? (21U ^ 28U) : 17U;
        expect(rendered.image->bytes[0] == expected, std::string{"history arithmetic: "} + mode);
        expect(rendered.image->bytes[3] == image.bytes[3U * 4U + 3U], "RGB-only history preserves alpha");
    }
}
void test_codec_reconstruction(const FaultRegistry& registry) {
    const auto image = fixture();
    auto op = make(kFaultCodecPrediction);
    op.parameters["vector_radius"] = std::uint64_t{0U};
    op.parameters["residual_256"] = std::uint64_t{256U};
    op.parameters["quantizer"] = std::uint64_t{1U};
    op.parameters["failure_256"] = std::uint64_t{256U};
    auto g = genome(moving_input()); g.operators.push_back(op);
    for (const std::uint64_t frame : {0U, 1U, 2U, 7U, 24U}) {
        const auto plain = render_pipeline_at_frame(image, genome(moving_input()), registry, frame);
        const auto rendered = render_pipeline_at_frame(image, g, registry, frame);
        expect(rendered.ok() && plain.ok() && *rendered.image == *plain.image,
            "zero vector + lossless residual reconstructs current pixels");
    }
    op.parameters["mode"] = std::string{"hold"};
    g.operators[1] = op;
    const auto held = render_pipeline_at_frame(image, g, registry, 7U);
    expect(held.ok(), "stale reference hold renders");
    if (held.ok()) {
        for (std::size_t n = 0U; n < image.bytes.size(); ++n) {
            if (n % 4U != 3U) expect(held.image->bytes[n] == image.bytes[n], "zero-vector hold retains frame0 RGB");
        }
    }
    const auto reset = render_pipeline_at_frame(image, g, registry, 24U);
    const auto expected = render_pipeline_at_frame(image, genome(moving_input()), registry, 24U);
    expect(reset.ok() && expected.ok() && *reset.image == *expected.image, "codec keyframe resets stale blocks");
}
void test_replay_roundtrip_goldens(const FaultRegistry& registry) {
    const auto image = fixture();
    const std::array<const char*, 5> types{kFaultChannelTime, kFaultHistoryCombine, kFaultCodecPrediction, kFaultRasterSync, kFaultMotionLattice};
    const std::array<const char*, 5> expected{
        "6d437b418b60673f4498127c9e5d5a3cedee106781d999d9f22ccde7722f82ca",
        "9ad90cf684da23e8c87acbff73754cccb4402e208644349df040861927e3154d",
        "4ce3ca42d8cd562674b5a40d5aee292ba8dba05234ef6ca7c9e70882250e4d98",
        "7e573e85c534bb800afaec3e2cc9f99dfad4c916596594302413bbd30b1d80bf",
        "e7ac9a7eb4c602a73539d8c95269ccfb491bdcf6c2db589c0952e560f74f2572"};
    for (std::size_t n = 0U; n < types.size(); ++n) {
        auto g = genome(moving_input());
        g.operators.push_back(make(types[n]));
        const auto parsed = parse_genome(serialize_canonical_genome(g), registry.schema_registry());
        expect(parsed.ok() && *parsed.genome == g, "temporal genome roundtrip exact");
        const auto a = render_pipeline_at_frame(image, g, registry, 11U);
        const auto b = render_pipeline_at_frame(image, g, registry, 3U);
        const auto c = render_pipeline_at_frame(image, g, registry, 11U);
        expect(a.ok() && b.ok() && c.ok(), "nonchronological replay succeeds");
        if (!a.ok()) { std::cerr << types[n] << ": " << a.error->message << '\n'; continue; }
        expect(c.ok() && *a.image == *c.image, "temporal state never leaks between requests");
        const auto hash = source_identity_hex(*a.image);
        expect(hash == expected[n], std::string{"golden: "} + types[n]);
        g.operators[1].enabled = false;
        const auto disabled = render_pipeline_at_frame(image, g, registry, 3U);
        const auto plain = render_pipeline_at_frame(image, genome(moving_input()), registry, 3U);
        expect(disabled.ok() && plain.ok() && *disabled.image == *plain.image, "disabled temporal operator bypass");
        const auto* descriptor = registry.schema_registry().find(types[n]);
        expect(descriptor != nullptr && descriptor->minimum_topology_mutation_policy == 2U, "excluded from v1 mutation pool");
        if (descriptor) for (const auto& parameter : descriptor->parameters) expect(parameter.mutation.domain != MutationDomain::opaque, "typed mutation domain");
    }
}
void test_raster_address_oracle(const FaultRegistry& registry) {
    const auto image = fixture(13U, 7U);
    const auto wrap = [](std::int64_t value, std::int64_t extent) { return (value % extent + extent) % extent; };
    for (const auto mode : {"progressive", "weave", "bob"}) {
        for (const std::int64_t pitch : {-4096, -14, -1, 0, 1, 4096}) {
            for (const std::int64_t roll : {-256, 0, 256}) {
                auto op = make(kFaultRasterSync);
                op.parameters["line_pitch_delta"] = pitch;
                op.parameters["roll_pixels"] = roll;
                op.parameters["field_mode"] = std::string{mode};
                const auto g = genome(op);
                constexpr std::uint64_t frame = 5U;
                const auto rendered = render_pipeline_at_frame(image, g, registry, frame);
                expect(rendered.ok(), "extreme raster pitches render bounded logical reads");
                if (!rendered.ok()) continue;
                for (std::int64_t y = 0; y < image.height; ++y) {
                    std::int64_t shift{};
                    const auto error = evaluate_temporal_modulator("triangle", frame, 24U,
                        static_cast<std::uint64_t>(y) % 24U, 12, g.root_seed, op.instance_id,
                        "renaissance-raster-sync-v1", shift);
                    expect(!error, "oracle modulator available");
                    const auto fy = std::string_view{mode} == "bob" ? (y / 2) * 2 + 1 : y;
                    const auto sy = wrap(fy - roll * static_cast<std::int64_t>(frame % image.height), image.height);
                    for (std::int64_t x = 0; x < image.width; ++x) {
                        const auto address = wrap(sy * (static_cast<std::int64_t>(image.width) + pitch) + x - shift - (y % 2 == 1 ? 5 : 0),
                            static_cast<std::int64_t>(image.width) * image.height);
                        for (std::size_t c = 0U; c < 4U; ++c) {
                            const auto dest = static_cast<std::size_t>(y * image.width + x) * 4U + c;
                            expect(rendered.image->bytes[dest] == image.bytes[static_cast<std::size_t>(address) * 4U + c], "raster matches independent scalar logical address");
                        }
                    }
                }
            }
        }
    }
}
void test_streamed_sequences(const FaultRegistry& registry) {
    const auto source = fixture();
    auto g = genome(moving_input());
    g.operators.push_back(make(kFaultCodecPrediction, 1U));
    g.operators.push_back(make(kFaultChannelTime, 2U));
    g.operators.push_back(make(kFaultHistoryCombine, 3U));
    g.operators.push_back(make(kFaultMotionLattice, 4U));
    std::uint64_t expected_frame = 3U;
    const auto streamed = render_pipeline_sequence(source, g, registry, 3U, 12U,
        [&](std::uint64_t frame, const ImageBuffer& image) {
            expect(frame == expected_frame++, "stream delivers explicit increasing frames");
            const auto reference = render_pipeline_at_frame(source, g, registry, frame);
            expect(reference.ok() && *reference.image == image, "streamed frame equals independent replay bytes");
            return true;
        });
    expect(streamed.ok() && !streamed.cancelled && streamed.delivered_frames == 9U, "stream completes exact half-open range");
    const auto cancelled = render_pipeline_sequence(source, g, registry, 2U, 12U,
        [](std::uint64_t frame, const ImageBuffer&) { return frame != 3U; });
    expect(cancelled.ok() && cancelled.cancelled && cancelled.delivered_frames == 2U, "stream stops after requested delivered frame");
    expect(!render_pipeline_sequence(source, g, registry, 12U, 12U,
        [](std::uint64_t, const ImageBuffer&) { return true; }).ok(), "empty sequence rejected");
    expect(!render_pipeline_sequence(source, g, registry, 0U, 1U, {}).ok(), "missing callback rejected");
}
void test_limits_and_edges(const FaultRegistry& registry) {
    auto op = make(kFaultChannelTime);
    op.parameters["r_delay"] = std::uint64_t{9U};
    expect(!render_pipeline(fixture(), genome(op), registry).ok(), "history beyond8 rejected");
    op = make(kFaultRasterSync);
    op.parameters["line_pitch_delta"] = std::numeric_limits<std::int64_t>::min();
    expect(!render_pipeline(fixture(), genome(op), registry).ok(), "extreme pitch rejected");
    op = make(kFaultCodecPrediction);
    op.parameters["block_size"] = std::uint64_t{0U};
    expect(!render_pipeline(fixture(), genome(op), registry).ok(), "zero block rejected");
    op = make(kFaultMotionLattice);
    expect(!render_pipeline_at_frame(fixture(), genome(op), registry, 4096U).ok(), "4096 frame cap preflight");
    expect(!render_pipeline_at_frame(fixture(), genome(op), registry, std::numeric_limits<std::uint64_t>::max()).ok(), "max frame cannot overflow");
    auto large = make_rgba8_image(2048U, 1025U);
    op = make(kFaultChannelTime); op.parameters["r_delay"] = std::uint64_t{8U};
    const auto history_limit = render_pipeline(*large.image, genome(op), registry);
    expect(!history_limit.ok() && history_limit.error->message.find("64 MiB") != std::string::npos, "per-op64MiB preflight");
    large = make_rgba8_image(1024U, 1024U);
    auto g = genome(op);
    for (std::uint64_t n = 2U; n <= 9U; ++n) { op.instance_id.low = n; g.operators.push_back(op); }
    const auto aggregate_limit = render_pipeline(*large.image, g, registry);
    expect(!aggregate_limit.ok() && aggregate_limit.error->message.find("256 MiB") != std::string::npos, "aggregate256MiB preflight");
    expect(!render_pipeline_at_frame(*large.image, genome(make(kFaultRasterSync)), registry, 512U).ok(), "pixel-operator work cap");
    // Four8-frame histories at8MiB/frame exactly fill256MiB; one legacy
    // feedback image must not evade the mixed-stack preflight ceiling.
    auto mixed_source = make_rgba8_image(2048U, 1024U);
    auto mixed = genome(op); mixed.operators.front().instance_id.low = 1U;
    for (std::uint64_t n = 2U; n <= 4U; ++n) { op.instance_id.low = n; mixed.operators.push_back(op); }
    OperatorInstance legacy;
    legacy.instance_id = InstanceId{1U, 77U}; legacy.type_id = kFaultFeedbackBlend;
    legacy.parameters["amount_256"] = std::uint64_t{128U};
    mixed.operators.push_back(legacy);
    const auto mixed_limit = render_pipeline(*mixed_source.image, mixed, registry);
    expect(!mixed_limit.ok() && mixed_limit.error->message.find("256 MiB") != std::string::npos, "legacy feedback counted in mixed-stack history ceiling");

    const std::array<std::array<std::uint32_t, 2>, 4> shapes{{{1U, 1U}, {1U, 9U}, {9U, 1U}, {13U, 7U}}};
    for (const auto dimensions : shapes) {
        for (const auto type : {kFaultChannelTime, kFaultHistoryCombine, kFaultCodecPrediction, kFaultRasterSync, kFaultMotionLattice}) {
            for (const auto boundary : {"wrap", "clamp", "fill"}) {
                auto edge = make(type);
                if (edge.parameters.contains("boundary")) edge.parameters["boundary"] = std::string{boundary};
                expect(render_pipeline_at_frame(fixture(dimensions[0], dimensions[1]), genome(edge), registry, 9U).ok(), "tiny/odd/partial edges");
            }
        }
    }
}
}
int main() {
    auto registry = make_default_fault_registry();
    if (registry.schema_registry().find(kFaultChannelTime) == nullptr) register_renaissance_temporal(registry);
    test_delay_known_answer(registry);
    test_history_known_answers(registry);
    test_codec_reconstruction(registry);
    test_replay_roundtrip_goldens(registry);
    test_limits_and_edges(registry);
    test_streamed_sequences(registry);
    test_raster_address_oracle(registry);
    if (failures != 0) { std::cerr << failures << " renaissance temporal failures\n"; return 1; }
    std::cout << "FAULTMINE renaissance temporal contracts passed\n";
    return 0;
}
