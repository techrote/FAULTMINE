// Optional developer benchmark, not an installed application component.
// c++ -std=c++20 -O2 -Iinclude examples/renaissance/temporal-benchmark.cpp build-core/libfaultmine_core.a -o /tmp/faultmine-temporal-benchmark
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/image.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace faultmine::core;
using Clock = std::chrono::steady_clock;
ImageBuffer source(const std::uint32_t w, const std::uint32_t h) {
    auto result = make_rgba8_image(w, h);
    if (!result.ok()) throw std::runtime_error(result.error->message);
    for (std::size_t p = 0U; p < result.image->bytes.size(); ++p) {
        result.image->bytes[p] = p % 4U == 3U ? 255U : static_cast<std::uint8_t>((p * 17U + (p / 4U / w) * 71U) % 256U);
    }
    return std::move(*result.image);
}
Genome recipe(const char* type) {
    Genome g; g.root_seed = RootSeed{0x0123456789abcdefULL};
    auto upstream = *make_renaissance_temporal_operator(kFaultRasterSync, {1U, 0U});
    upstream.parameters["hsync_pixels"] = std::uint64_t{0};
    upstream.parameters["line_pitch_delta"] = std::int64_t{0};
    upstream.parameters["roll_pixels"] = std::int64_t{1};
    upstream.parameters["field_offset"] = std::int64_t{0};
    upstream.parameters["field_mode"] = std::string{"progressive"};
    g.operators.push_back(upstream);
    g.operators.push_back(*make_renaissance_temporal_operator(type, {1U, 1U}));
    return g;
}
double elapsed(const Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
int main() {
    const auto registry = make_default_fault_registry();
    const std::array<const char*, 5> types{kFaultChannelTime, kFaultHistoryCombine, kFaultCodecPrediction, kFaultRasterSync, kFaultMotionLattice};
    const std::array<std::size_t, 5> history{5U, 4U, 2U, 1U, 1U};
    std::cout << "{\"execution\":\"Linux x64 GCC Release; operational timings, not canonical inputs\",\"samples\":3,\"frame\":8,\"workloads\":[\n";
    bool comma = false;
    for (const auto size : {std::array<std::uint32_t, 2>{384U, 256U}, std::array<std::uint32_t, 2>{1920U, 1080U}}) {
        const auto image = source(size[0], size[1]);
        for (std::size_t t = 0U; t < types.size(); ++t) {
            const auto g = recipe(types[t]);
            std::array<double, 3> times{};
            std::string identity;
            for (std::size_t n = 0U; n < times.size(); ++n) {
                const auto start = Clock::now();
                const auto result = render_pipeline_at_frame(image, g, registry, 8U);
                times[n] = elapsed(start);
                if (!result.ok()) throw std::runtime_error(result.error->message);
                const auto id = source_identity_hex(*result.image);
                if (!identity.empty() && identity != id) throw std::runtime_error("repeat mismatch");
                identity = id;
            }
            std::sort(times.begin(), times.end());
            if (comma) std::cout << ",\n";
            comma = true;
            std::cout << "{\"type\":\"" << types[t] << "\",\"width\":" << size[0] << ",\"height\":" << size[1]
                << ",\"enabled_operators\":2,\"replay_ticks\":9,\"median_ms\":" << times[1]
                << ",\"retained_history_bytes\":" << image.bytes.size() * history[t] << ",\"output_identity\":\"" << identity << "\"}";
        }
    }
    const auto image = source(384U, 256U);
    auto g = recipe(kFaultCodecPrediction);
    g.operators.push_back(*make_renaissance_temporal_operator(kFaultMotionLattice, {1U, 2U}));
    std::array<std::string, 32> ids;
    auto start = Clock::now();
    const auto streamed = render_pipeline_sequence(image, g, registry, 0U, 32U,
        [&](std::uint64_t frame, const ImageBuffer& result) { ids[static_cast<std::size_t>(frame)] = source_identity_hex(result); return true; });
    const auto stream_ms = elapsed(start);
    if (!streamed.ok() || streamed.delivered_frames != 32U) throw std::runtime_error("stream failed");
    start = Clock::now();
    for (std::uint64_t frame = 0U; frame < 32U; ++frame) {
        const auto rendered = render_pipeline_at_frame(image, g, registry, frame);
        if (!rendered.ok() || source_identity_hex(*rendered.image) != ids[static_cast<std::size_t>(frame)]) throw std::runtime_error("sequence replay mismatch");
    }
    std::cout << "\n],\"sequence_comparison\":{\"width\":384,\"height\":256,\"frames\":32,\"operators\":3,\"streamed_ms\":"
        << stream_ms << ",\"independent_replay_ms\":" << elapsed(start) << ",\"all_32_identities_equal\":true}}\n";
}
