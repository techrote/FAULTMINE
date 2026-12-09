// Optional portable benchmark. Timings never participate in score semantics.
// Build against faultmine_core with C++20, Release optimization and -Iinclude.
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/score.hpp"
#include "faultmine/source_lab.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace faultmine::core;
using Clock = std::chrono::steady_clock;
double elapsed(const Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
double median(std::array<double, 3U> values) { std::sort(values.begin(), values.end()); return values[1U]; }
std::string host() {
#ifdef _WIN32
    std::string result = "Windows";
#elif defined(__linux__)
    std::string result = "Linux";
#else
    std::string result = "portable host";
#endif
#if defined(__clang__)
    result += " Clang " __clang_version__;
#elif defined(__GNUC__)
    result += " GCC " __VERSION__;
#elif defined(_MSC_VER)
    result += " MSVC " + std::to_string(_MSC_VER);
#endif
    return result + "; operational CPU measurement only";
}
std::vector<ImageBuffer> sources(const std::uint32_t width, const std::uint32_t height) {
    std::vector<ImageBuffer> result;
    for (const auto* pattern : {"relay-garden", "glyph-grid", "contour-field"}) {
        auto generated = generate_source({pattern, width, height, RootSeed{0x73636f72652d626dULL}});
        if (!generated.ok()) throw std::runtime_error(generated.error->message);
        result.push_back(std::move(*generated.image));
    }
    return result;
}
Score recipe(const std::vector<ImageBuffer>& bank, const std::uint64_t frames) {
    Score score; score.frame_count = frames;
    for (const auto& image : bank) score.sources.push_back({source_identity_hex(image), image.width, image.height});
    Genome first; first.root_seed = RootSeed{0x74656d706f72616cULL};
    auto raster = *make_renaissance_temporal_operator(kFaultRasterSync, {17U, 1U});
    raster.parameters["field_mode"] = std::string{"progressive"};
    auto motion = *make_renaissance_temporal_operator(kFaultMotionLattice, {17U, 2U});
    motion.parameters["amplitude_pixels"] = std::uint64_t{4U}; motion.parameters["mix_256"] = std::uint64_t{176U};
    auto channel = *make_renaissance_temporal_operator(kFaultChannelTime, {17U, 3U});
    channel.parameters["b_delay"] = std::uint64_t{1U}; first.operators = {raster, motion, channel};
    auto second = first;
    second.operators[1U].parameters["amplitude_pixels"] = std::uint64_t{24U};
    second.operators[1U].parameters["history_delay"] = std::uint64_t{3U};
    second.operators[2U].parameters["b_delay"] = std::uint64_t{4U};
    score.keyframes = {{0U, first, ScoreTransition::morph}, {frames / 2U, second, ScoreTransition::morph},
        {frames - 1U, first, ScoreTransition::hold}};
    score.source_cues = {{0U, {0U, 1U}, 4U, ScoreSourceMode::loop, true},
        {frames / 2U, {2U, 1U}, 3U, ScoreSourceMode::ping_pong, false}};
    score.reset_cues = {{(frames * 3U) / 4U, {motion.instance_id}}};
    return score;
}
}  // namespace

int main() {
    try {
        const auto registry = make_default_fault_registry();
        std::cout << "{\"benchmark_version\":1,\"host\":\"" << host() << "\",\"samples\":3,\"timing_semantic\":false,\"workloads\":[";
        bool comma = false;
        for (const auto shape : {std::array<std::uint32_t, 3U>{384U, 256U, 36U}, std::array<std::uint32_t, 3U>{1920U, 1080U, 12U}}) {
            const auto bank = sources(shape[0U], shape[1U]); const auto score = recipe(bank, shape[2U]);
            std::array<double, 3U> stream_times{}, cursor_prepare_times{}, cursor_times{}, independent_times{};
            std::vector<std::string> identities(static_cast<std::size_t>(score.frame_count));
            std::vector<std::string> output_identities(identities.size());
            for (std::size_t sample = 0U; sample < 3U; ++sample) {
                auto start = Clock::now();
                const auto streamed = render_score_sequence(score, bank, registry, 0U, score.frame_count,
                    [&](const ScoreFrameReceipt& receipt, const ImageBuffer&) {
                        const auto frame = static_cast<std::size_t>(receipt.frame_index);
                        if (!identities[frame].empty() && identities[frame] != receipt.frame_identity) throw std::runtime_error("stream repeat mismatch");
                        identities[frame] = receipt.frame_identity; output_identities[frame] = receipt.output_identity; return true;
                    });
                stream_times[sample] = elapsed(start);
                if (!streamed.ok()) throw std::runtime_error(streamed.error->message);
                start = Clock::now(); auto created = create_score_cursor(score, bank, registry); cursor_prepare_times[sample] = elapsed(start);
                if (!created.ok()) throw std::runtime_error(created.error->message);
                start = Clock::now();
                for (std::uint64_t frame = 0U; frame < score.frame_count; ++frame) {
                    const auto result = created.cursor->next();
                    if (!result.ok() || result.receipt->frame_identity != identities[static_cast<std::size_t>(frame)] ||
                        result.receipt->output_identity != output_identities[static_cast<std::size_t>(frame)]) throw std::runtime_error("cursor parity mismatch");
                }
                cursor_times[sample] = elapsed(start);
                if (created.cursor->stats().executed_ticks != score.frame_count) throw std::runtime_error("cursor repeated a tick");
                start = Clock::now();
                for (std::uint64_t frame = 0U; frame < score.frame_count; ++frame) {
                    const auto result = render_score_at_frame(score, bank, registry, frame);
                    if (!result.ok() || result.receipt->frame_identity != identities[static_cast<std::size_t>(frame)] ||
                        result.receipt->output_identity != output_identities[static_cast<std::size_t>(frame)]) throw std::runtime_error("independent replay parity mismatch");
                }
                independent_times[sample] = elapsed(start);
            }
            if (comma) std::cout << ',';
            comma = true;
            std::cout << "{\"width\":" << shape[0U] << ",\"height\":" << shape[1U] << ",\"frames\":" << score.frame_count
                << ",\"operators\":3,\"sources\":3,\"score_identity\":\"" << score_identity_hex(score)
                << "\",\"stream_median_ms\":" << median(stream_times) << ",\"cursor_prepare_median_ms\":" << median(cursor_prepare_times)
                << ",\"cursor_playback_median_ms\":" << median(cursor_times) << ",\"independent_replay_median_ms\":" << median(independent_times)
                << ",\"cursor_ticks\":" << score.frame_count << ",\"independent_ticks\":" << (score.frame_count * (score.frame_count + 1U)) / 2U
                << ",\"all_frame_and_output_identities_equal\":true,\"first_output_identity\":\"" << output_identities.front()
                << "\",\"last_output_identity\":\"" << output_identities.back() << "\"}";
        }
        std::cout << "]}\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
