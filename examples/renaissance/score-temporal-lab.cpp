// Optional developer curation/qualification harness; not an installed tool.
// Link the canonical faultmine_core library and use -Iinclude -Isrc.
// Output is deliberately finite: six96-frame score studies at384x256.
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/score.hpp"
#include "faultmine/source_lab.hpp"
#include "tools/foundry_io.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
namespace io = faultmine::foundry;
namespace fs = std::filesystem;
constexpr std::uint64_t kFrames = 96U;

OperatorInstance make(const char* type, const std::uint64_t ordinal) {
    return *make_renaissance_temporal_operator(type, {0x73636f72652d6c61ULL, ordinal});
}

std::vector<ImageBuffer> make_sources(const fs::path& output, const std::uint32_t width, const std::uint32_t height) {
    std::vector<ImageBuffer> sources;
    std::string recipes = "{\"source_lab_version\":1,\"generated\":[";
    const std::array<const char*, 4U> patterns{"relay-garden", "glyph-grid", "contour-field", "test-chart"};
    for (std::size_t i = 0U; i < patterns.size(); ++i) {
        GeneratedSourceSpec spec{patterns[i], width, height, RootSeed{0x73636f7265723231ULL + i}};
        auto generated = generate_source(spec);
        if (!generated.ok()) throw std::runtime_error(generated.error->message);
        sources.push_back(std::move(*generated.image));
        if (i != 0U) recipes += ',';
        auto encoded = serialize_generated_source_spec(spec); encoded.pop_back();
        recipes += "{\"source_identity\":\"" + source_identity_hex(sources.back()) + "\",\"spec\":" + encoded + '}';
    }
    recipes += "],\"transformed\":[";
    for (std::size_t i = 0U; i < 2U; ++i) {
        SourceTransformSpec spec; spec.output_width = width; spec.output_height = height;
        if (i == 0U) { spec.tiles_x = 2U; spec.tiles_y = 2U; spec.mirror_alternate = true; }
        else { spec.crop_x = width / 4U; spec.crop_y = height / 4U; spec.crop_width = width / 2U; spec.crop_height = height / 2U; }
        auto transformed = transform_source(sources.front(), spec);
        if (!transformed.ok()) throw std::runtime_error(transformed.error->message);
        sources.push_back(std::move(*transformed.image));
        if (i != 0U) recipes += ',';
        auto encoded = serialize_source_transform(source_identity_hex(sources.front()), source_identity_hex(sources.back()), spec);
        encoded.pop_back(); recipes += encoded;
    }
    recipes += "]}\n";
    if (!output.empty()) {
        io::save(output / "source-recipes.json", recipes, false, false);
        for (const auto& source : sources) io::save(output / "sources" / (source_identity_hex(source) + ".bmp"), io::bmp(source), false, false);
    }
    return sources;
}

Score motion_study(const std::vector<ImageBuffer>& sources, const bool reset_cut) {
    Score score; score.frame_count = kFrames;
    for (const auto& image : sources) score.sources.push_back({source_identity_hex(image), image.width, image.height});
    Genome a; a.root_seed = {0x7265616e696d6174ULL};
    auto raster = make(kFaultRasterSync, 1U); raster.parameters["period_frames"] = std::uint64_t{48U};
    raster.parameters["hsync_pixels"] = std::uint64_t{0U}; raster.parameters["line_pitch_delta"] = std::int64_t{0};
    raster.parameters["roll_pixels"] = std::int64_t{0}; raster.parameters["field_offset"] = std::int64_t{0};
    raster.parameters["field_mode"] = std::string{"progressive"};
    auto motion = make(kFaultMotionLattice, 2U); motion.parameters["cell_size"] = std::uint64_t{48U};
    motion.parameters["amplitude_pixels"] = std::uint64_t{4U}; motion.parameters["period_frames"] = std::uint64_t{24U};
    motion.parameters["history_delay"] = std::uint64_t{1U}; motion.parameters["mix_256"] = std::uint64_t{196U};
    motion.parameters["decay_256"] = std::uint64_t{254U};
    auto channel = make(kFaultChannelTime, 3U); channel.parameters["g_delay"] = std::uint64_t{2U}; channel.parameters["b_delay"] = std::uint64_t{5U};
    a.operators = {raster, motion, channel};
    auto b = a; b.operators[0U].parameters["hsync_pixels"] = std::uint64_t{8U};
    b.operators[0U].parameters["line_pitch_delta"] = std::int64_t{1}; b.operators[0U].parameters["roll_pixels"] = std::int64_t{1};
    b.operators[1U].parameters["amplitude_pixels"] = std::uint64_t{32U}; b.operators[1U].parameters["mix_256"] = std::uint64_t{240U};
    b.operators[1U].parameters["history_delay"] = std::uint64_t{2U};
    auto c = b; c.operators[0U].parameters["hsync_pixels"] = std::uint64_t{20U};
    c.operators[0U].parameters["line_pitch_delta"] = std::int64_t{-1}; c.operators[0U].parameters["roll_pixels"] = std::int64_t{-1};
    c.operators[1U].parameters["amplitude_pixels"] = std::uint64_t{60U}; c.operators[1U].parameters["mix_256"] = std::uint64_t{224U};
    c.operators[1U].parameters["history_delay"] = std::uint64_t{3U};
    auto d = a; d.operators[1U].parameters["mix_256"] = std::uint64_t{128U};
    score.keyframes = {{0U, a, ScoreTransition::morph}, {31U, b, ScoreTransition::morph},
        {63U, c, ScoreTransition::morph}, {95U, d, ScoreTransition::hold}};
    score.source_cues = {{0U, {0U, 5U}, 12U, ScoreSourceMode::ping_pong, true},
        {32U, {1U, 2U}, 12U, ScoreSourceMode::loop, reset_cut}, {64U, {4U, 0U}, 16U, ScoreSourceMode::hold, true}};
    return score;
}

Score codec_study(const std::vector<ImageBuffer>& sources, const bool reset_cut) {
    auto score = motion_study(sources, reset_cut);
    auto raster = make(kFaultRasterSync, 1U); raster.parameters["period_frames"] = std::uint64_t{64U};
    raster.parameters["hsync_pixels"] = std::uint64_t{2U}; raster.parameters["line_pitch_delta"] = std::int64_t{0};
    raster.parameters["roll_pixels"] = std::int64_t{1}; raster.parameters["field_offset"] = std::int64_t{0};
    raster.parameters["field_mode"] = std::string{"progressive"};
    auto codec = make(kFaultCodecPrediction, 2U); codec.parameters["block_size"] = std::uint64_t{16U};
    codec.parameters["vector_radius"] = std::uint64_t{0U}; codec.parameters["refresh_period"] = std::uint64_t{96U};
    codec.parameters["failure_256"] = std::uint64_t{224U}; codec.parameters["residual_256"] = std::uint64_t{256U};
    codec.parameters["quantizer"] = std::uint64_t{1U};
    auto motion = make(kFaultMotionLattice, 3U); motion.parameters["amplitude_pixels"] = std::uint64_t{0U};
    motion.parameters["mix_256"] = std::uint64_t{96U}; motion.parameters["decay_256"] = std::uint64_t{256U};
    auto channel = make(kFaultChannelTime, 4U); channel.parameters["g_delay"] = std::uint64_t{1U}; channel.parameters["b_delay"] = std::uint64_t{4U};
    Genome a; a.root_seed = {0x6465636f64657232ULL}; a.operators = {raster, codec, motion, channel};
    auto b = a; b.operators[1U].parameters["vector_radius"] = std::uint64_t{16U};
    b.operators[1U].parameters["residual_256"] = std::uint64_t{80U}; b.operators[1U].parameters["quantizer"] = std::uint64_t{12U};
    b.operators[2U].parameters["amplitude_pixels"] = std::uint64_t{12U}; b.operators[2U].parameters["mix_256"] = std::uint64_t{160U};
    auto c = b; c.operators[1U].parameters["vector_radius"] = std::uint64_t{40U};
    c.operators[1U].parameters["residual_256"] = std::uint64_t{32U}; c.operators[1U].parameters["quantizer"] = std::uint64_t{24U};
    c.operators[1U].parameters["block_size"] = std::uint64_t{32U};
    c.operators[2U].parameters["amplitude_pixels"] = std::uint64_t{20U}; c.operators[2U].parameters["mix_256"] = std::uint64_t{192U};
    score.keyframes = {{0U, a, ScoreTransition::morph}, {31U, b, ScoreTransition::morph},
        {63U, c, ScoreTransition::morph}, {95U, a, ScoreTransition::hold}};
    score.source_cues = {{0U, {0U, 5U, 4U}, 8U, ScoreSourceMode::loop, true},
        {32U, {1U}, 1U, ScoreSourceMode::hold, reset_cut}, {64U, {3U, 2U}, 12U, ScoreSourceMode::hold, true}};
    return score;
}

Score history_study(const std::vector<ImageBuffer>& sources, const bool reset_cut) {
    auto score = motion_study(sources, reset_cut);
    auto raster = make(kFaultRasterSync, 1U); raster.parameters["hsync_pixels"] = std::uint64_t{16U};
    raster.parameters["line_pitch_delta"] = std::int64_t{2}; raster.parameters["field_offset"] = std::int64_t{3};
    raster.parameters["roll_pixels"] = std::int64_t{1};
    auto history = make(kFaultHistoryCombine, 2U); history.parameters["taps"] = std::uint64_t{7U};
    history.parameters["mix_256"] = std::uint64_t{160U};
    auto motion = make(kFaultMotionLattice, 3U); motion.parameters["amplitude_pixels"] = std::uint64_t{6U};
    motion.parameters["mix_256"] = std::uint64_t{64U}; motion.parameters["decay_256"] = std::uint64_t{256U};
    auto channel = make(kFaultChannelTime, 4U); channel.parameters["b_delay"] = std::uint64_t{6U};
    Genome a; a.root_seed = {0x70616c696d707365ULL}; a.operators = {raster, history, motion, channel};
    auto b = a; b.operators[1U].parameters["taps"] = std::uint64_t{3U};
    b.operators[1U].parameters["mode"] = std::string{"xor"}; b.operators[1U].parameters["mix_256"] = std::uint64_t{96U};
    b.operators[0U].parameters["field_mode"] = std::string{"bob"};
    auto c = b; c.operators[1U].parameters["taps"] = std::uint64_t{5U};
    c.operators[1U].parameters["mode"] = std::string{"median"}; c.operators[1U].parameters["mix_256"] = std::uint64_t{224U};
    c.operators[0U].parameters["field_mode"] = std::string{"progressive"};
    score.keyframes = {{0U, a, ScoreTransition::morph}, {31U, b, ScoreTransition::morph},
        {63U, c, ScoreTransition::morph}, {95U, a, ScoreTransition::hold}};
    score.source_cues = {{0U, {3U, 0U}, 16U, ScoreSourceMode::loop, true},
        {32U, {2U, 1U}, 12U, ScoreSourceMode::ping_pong, reset_cut}, {64U, {0U}, 1U, ScoreSourceMode::hold, true}};
    return score;
}

using StudyFactory = Score (*)(const std::vector<ImageBuffer>&, bool);
std::string numbered(const std::uint64_t frame) {
    auto number = std::to_string(frame); return std::string(3U - number.size(), '0') + number;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("usage: score-temporal-lab OUTPUT_DIRECTORY");
        const fs::path output{argv[1]};
        if (fs::exists(output)) throw std::runtime_error("review output directory must be new");
        const auto registry = make_default_fault_registry();
        const auto sources = make_sources(output, 384U, 256U);
        const std::array<std::pair<const char*, StudyFactory>, 3U> studies{{
            {"ghost-orchard", motion_study}, {"decoder-parliament", codec_study}, {"field-palimpsest", history_study}}};
        std::string index = "{\"study_version\":1,\"canonical\":true,\"cpu_authoritative\":true,\"width\":384,\"height\":256,\"studies\":[";
        bool comma = false;
        for (const auto& [stem, factory] : studies) for (const bool reset : {false, true}) {
            const std::string name = std::string{stem} + (reset ? "-reset" : "-carry");
            const auto score = factory(sources, reset);
            io::save(output / (name + ".fmscore"), serialize_canonical_score(score), false, false);
            auto prepared = create_score_cursor(score, sources, registry);
            if (!prepared.ok()) throw std::runtime_error(prepared.error->message);
            std::string receipts = "[";
            const auto start = std::chrono::steady_clock::now();
            const auto rendered = render_score_sequence(score, sources, registry, 0U, kFrames,
                [&](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
                    const auto cursor = prepared.cursor->next();
                    if (!cursor.ok() || *cursor.image != image || serialize_score_frame_receipt(*cursor.receipt) != serialize_score_frame_receipt(receipt))
                        throw std::runtime_error("cursor/reference image or receipt mismatch");
                    io::save(output / name / ("frame-" + numbered(receipt.frame_index) + ".bmp"), io::bmp(image), false, false);
                    if (receipt.frame_index != 0U) receipts += ',';
                    auto encoded = serialize_score_frame_receipt(receipt); encoded.pop_back(); receipts += encoded;
                    return true;
                });
            if (!rendered.ok()) throw std::runtime_error(rendered.error->path + ": " + rendered.error->message);
            receipts += "]\n"; io::save(output / (name + ".frames.json"), receipts, false, false);
            const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            if (comma) index += ',';
            comma = true;
            index += "{\"name\":\"" + name + "\",\"score_identity\":\"" + score_identity_hex(score) + "\",\"frame_count\":96,\"cut_frame\":32,\"reset_cut\":";
            index += reset ? "true" : "false";
            index += ",\"cursor_reference_all_frames_equal\":true,\"cursor_ticks\":" + std::to_string(prepared.cursor->stats().executed_ticks);
            index += ",\"render_compare_and_io_ms\":" + std::to_string(elapsed) + '}';
            std::cout << name << " :96 exact frames, score " << score_identity_hex(score) << '\n';
        }
        index += "]}\n"; io::save(output / "studies.json", index, false, false);
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
