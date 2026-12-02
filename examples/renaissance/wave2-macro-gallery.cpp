// Bounded developer curation, not automatic artistic admission.
// Link faultmine_research_io and faultmine_core; include include/ and src/.
// Usage: wave2-macro-gallery NEW_DIRECTORY [--final]
// 144 candidate BMPs, or --final: 36 frames of the four current curated macros.
// Both use three sources and explicit semantic frames 0,7,15.
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/research_io.hpp"
#include "faultmine/research_recipes.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/renaissance_wave2_structural.hpp"
#include "faultmine/source_lab.hpp"
#include "faultmine/temporal.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace faultmine;
using namespace core;
namespace fs = std::filesystem;
using U = std::uint64_t;
using I = std::int64_t;
using S = std::string;
constexpr RootSeed kSeed{0xf001cafe12345678ULL};
constexpr std::array<U, 3U> kFrames{0U, 7U, 15U};

struct Recipe {
    std::string name, macro;
    Genome genome;
    bool preserve_ellipse{}, preserve_checker{};
};

OperatorInstance& find(Genome& genome, const std::string_view type) {
    const auto item = std::find_if(genome.operators.begin(), genome.operators.end(),
        [type](const auto& op) { return op.type_id == type; });
    if (item == genome.operators.end()) throw std::logic_error("review macro is missing its declared fault family");
    return *item;
}

Recipe base(const std::string_view name, const std::string_view macro) {
    auto genome = expand_wave2_macro(macro, kSeed);
    if (!genome) throw std::logic_error("review references an unknown macro");
    return {std::string{name}, std::string{macro}, std::move(*genome), false, false};
}

std::vector<Recipe> recipes(const bool final_macros) {
    std::vector<Recipe> result;
    for (const auto macro : wave2_macro_names()) result.push_back(base(macro, macro));
    if (final_macros) {
        if (result.size() != 4U) throw std::logic_error("curated review requires exactly four declared macros");
        return result;
    }
    {
        auto r = base("wavelet-coarse-tide", "wavelet-tide");
        auto& op = find(r.genome, kFaultWaveletBands);
        op.parameters["levels"] = U{3}; op.parameters["routing"] = S{"coarse"};
        op.parameters["active_levels"] = S{"coarsest"}; op.parameters["phase_x"] = I{0};
        op.parameters["quant_step"] = U{1}; op.parameters["gain_256"] = I{512};
        result.push_back(std::move(r));
    }
    {
        auto r = base("predictor-sub-up", "predictor-bloom");
        auto& op = find(r.genome, kFaultScanPredictor);
        op.parameters["encode_filter"] = S{"sub"}; op.parameters["decode_filter"] = S{"up"};
        op.parameters["decode_bpp"] = U{3}; op.parameters["restart_rows"] = U{32};
        result.push_back(std::move(r));
    }
    {
        auto r = base("predictor-cross-lanes", "predictor-bloom");
        auto& op = find(r.genome, kFaultScanPredictor);
        op.parameters["encode_filter"] = S{"sub"}; op.parameters["decode_filter"] = S{"sub"};
        op.parameters["decode_bpp"] = U{4}; op.parameters["scan_order"] = S{"forward"};
        result.push_back(std::move(r));
    }
    {
        auto r = base("predictor-noise-control", "predictor-bloom");
        auto& op = find(r.genome, kFaultScanPredictor);
        op.parameters["encode_filter"] = S{"up"}; op.parameters["decode_filter"] = S{"paeth"};
        op.parameters["decode_bpp"] = U{4}; op.parameters["residual_xor"] = U{13};
        op.parameters["restart_rows"] = U{0}; op.parameters["scan_order"] = S{"forward"};
        result.push_back(std::move(r));
    }
    {
        auto r = base("chroma-wide-rift", "chroma-rift");
        find(r.genome, kFaultMotionLattice).parameters["amplitude_pixels"] = U{24};
        auto& op = find(r.genome, kFaultChromaReconstruction);
        op.parameters["co_dx"] = I{28}; op.parameters["cg_dx"] = I{-28};
        op.parameters["cg_dy"] = I{8}; op.parameters["plane_order"] = S{"normal"};
        result.push_back(std::move(r));
    }
    {
        auto r = base("contour-fracture", "contour-river");
        auto& contour = find(r.genome, kFaultContourAdvection);
        contour.parameters["field_scale"] = U{16}; contour.parameters["steps"] = U{12};
        contour.parameters["step_pixels"] = I{96}; contour.parameters["threshold"] = U{0};
        auto& wavelet = find(r.genome, kFaultWaveletBands);
        wavelet.parameters["routing"] = S{"identity"}; wavelet.parameters["phase_x"] = I{0};
        wavelet.parameters["levels"] = U{3}; wavelet.parameters["quant_step"] = U{1};
        wavelet.parameters["gain_256"] = I{128};
        result.push_back(std::move(r));
    }
    {
        auto r = result.back(); r.name = "contour-ellipse"; r.preserve_ellipse = true;
        auto& wavelet = find(r.genome, kFaultWaveletBands);
        wavelet.parameters["routing"] = S{"cycle"}; wavelet.parameters["gain_256"] = I{256};
        for (auto& op : r.genome.operators) {
            op.parameters["mask_mode"] = S{"ellipse"}; op.parameters["mask_threshold"] = U{180};
        }
        result.push_back(std::move(r));
    }
    {
        auto r = base("contour-saddle-stitch", "contour-river"); r.preserve_checker = true;
        auto& contour = find(r.genome, kFaultContourAdvection);
        contour.parameters["field_scale"] = U{8}; contour.parameters["steps"] = U{12};
        contour.parameters["step_pixels"] = I{96}; contour.parameters["threshold"] = U{0};
        contour.parameters["mode"] = S{"saddle"};
        auto& wavelet = find(r.genome, kFaultWaveletBands);
        wavelet.parameters["routing"] = S{"identity"}; wavelet.parameters["phase_x"] = I{3};
        wavelet.parameters["phase_y"] = I{-2}; wavelet.parameters["active_levels"] = S{"coarsest"};
        wavelet.parameters["gain_256"] = I{384};
        for (auto& op : r.genome.operators) {
            op.parameters["mask_mode"] = S{"checker"}; op.parameters["mask_scale"] = U{32};
        }
        result.push_back(std::move(r));
    }
    for (const auto mode : {"normal", "tangent", "saddle"}) {
        auto r = base(std::string{"contour-flow-"} + mode, "contour-river");
        auto& wavelet = find(r.genome, kFaultWaveletBands);
        wavelet.parameters["levels"] = U{2}; wavelet.parameters["routing"] = S{"identity"};
        wavelet.parameters["phase_x"] = I{0}; wavelet.parameters["phase_y"] = I{0};
        wavelet.parameters["quant_step"] = U{1}; wavelet.parameters["gain_256"] = I{0};
        auto& contour = find(r.genome, kFaultContourAdvection);
        contour.parameters["field_scale"] = U{mode == S{"saddle"} ? 4U : 2U};
        contour.parameters["steps"] = U{mode == S{"normal"} ? 12U : 16U};
        contour.parameters["step_pixels"] = I{mode == S{"saddle"} ? 128 : 96};
        contour.parameters["mode"] = S{mode}; contour.parameters["threshold"] = U{0};
        // The earlier lowpass stage supplies the actual field source. The
        // reordered ordinary stack remains completely explicit in its genome.
        std::reverse(r.genome.operators.begin(), r.genome.operators.end());
        result.push_back(std::move(r));
    }
    {
        auto r = base("contour-etched", "contour-river");
        auto& contour = find(r.genome, kFaultContourAdvection);
        contour.parameters["field_scale"] = U{8}; contour.parameters["steps"] = U{12};
        contour.parameters["step_pixels"] = I{96}; contour.parameters["threshold"] = U{0};
        auto& wavelet = find(r.genome, kFaultWaveletBands);
        wavelet.parameters["levels"] = U{3}; wavelet.parameters["routing"] = S{"identity"};
        wavelet.parameters["phase_x"] = I{3}; wavelet.parameters["phase_y"] = I{-2};
        wavelet.parameters["active_levels"] = S{"coarsest"};
        wavelet.parameters["quant_step"] = U{1}; wavelet.parameters["gain_256"] = I{384};
        result.push_back(std::move(r));
    }
    if (result.size() != 16U) throw std::logic_error("review size differs from its declared finite budget");
    return result;
}

void check_preserved_region(const ImageBuffer& source, const ImageBuffer& image, const Recipe& recipe) {
    if (!recipe.preserve_ellipse && !recipe.preserve_checker) return;
    for (U y = 0U; y < source.height; ++y) for (U x = 0U; x < source.width; ++x) {
        const auto nx = static_cast<I>(((2U * x + 1U) * 256U) / source.width) - 256;
        const auto ny = static_cast<I>(((2U * y + 1U) * 256U) / source.height) - 256;
        const bool selected = recipe.preserve_ellipse ? nx * nx + ny * ny <= 180 * 256 : ((x / 32U + y / 32U) & 1U) == 0U;
        if (!selected) {
            const auto p = static_cast<std::size_t>((y * source.width + x) * 4U);
            for (std::size_t c = 0U; c < 4U; ++c) if (image.bytes[p + c] != source.bytes[p + c]) {
                throw std::runtime_error("composed region mask changed an unselected original RGBA byte");
            }
        }
    }
}

int run(const fs::path& output, const bool final_macros) {
    try {
        if (output.empty() || (fs::exists(output) && !fs::is_empty(output))) throw std::runtime_error("review output must be new or empty");
        const auto registry = make_default_fault_registry();
        const auto candidates = recipes(final_macros);
        std::string manifest = "{\"format\":\"faultmine-wave2-macro-review\",\"version\":1,\"canonical_authority\":\"CPU\",\"artistic_admission\":\"candidate-only\",\"width\":384,\"height\":256,\"sources\":[";
        std::vector<std::pair<std::string, ImageBuffer>> sources;
        for (const auto pattern : {"relay-garden", "glyph-grid", "contour-field"}) {
            GeneratedSourceSpec recipe{pattern, 384U, 256U, kSeed};
            auto generated = generate_source(recipe);
            if (!generated.ok()) throw std::runtime_error(generated.error->message);
            const auto identity = source_identity_hex(*generated.image);
            research::write_file(output / "sources" / (std::string{pattern} + ".bmp"), research::encode_bmp(*generated.image), research::WriteMode::create);
            if (!sources.empty()) manifest += ',';
            manifest += "{\"name\":\"" + std::string{pattern} + "\",\"file\":\"sources/" + pattern + ".bmp\",\"identity\":\"" + identity + "\",\"recipe\":" + serialize_generated_source_spec(recipe) + '}';
            sources.emplace_back(pattern, std::move(*generated.image));
        }
        manifest += "],\"recipes\":[";
        for (std::size_t i = 0U; i < candidates.size(); ++i) {
            const auto& candidate = candidates[i];
            const auto encoded = serialize_canonical_genome(candidate.genome);
            const auto parsed = parse_genome(encoded, registry.schema_registry());
            if (!parsed.ok() || *parsed.genome != candidate.genome) throw std::runtime_error("candidate genome failed strict ordinary roundtrip");
            const auto file = "genomes/" + candidate.name + ".genome.json";
            research::write_file(output / file, encoded, research::WriteMode::create);
            if (i != 0U) manifest += ',';
            manifest += "{\"name\":\"" + candidate.name + "\",\"expanded_from\":\"" + candidate.macro + "\",\"file\":\"" + file + "\",\"identity\":\"" + genome_identity_hex(candidate.genome) + "\",\"genome\":" + encoded + '}';
        }
        manifest += "],\"frames\":[";
        std::size_t delivered = 0U;
        for (const auto& [pattern, source] : sources) for (const auto& candidate : candidates) {
            const auto source_id = source_identity_hex(source);
            const auto genome_id = genome_identity_hex(candidate.genome);
            const auto result = render_pipeline_sequence(source, candidate.genome, registry, 0U, 16U,
                [&](const U frame, const ImageBuffer& image) {
                    if (std::find(kFrames.begin(), kFrames.end(), frame) == kFrames.end()) return true;
                    check_preserved_region(source, image, candidate);
                    if (frame == 7U && candidate.name == candidate.macro) {
                        const auto independent = render_pipeline_at_frame(source, candidate.genome, registry, frame);
                        if (!independent.ok() || *independent.image != image) throw std::runtime_error("complete macro random access differs from streamed replay");
                    }
                    const auto file = pattern + '/' + candidate.name + "-frame-" + std::to_string(frame) + ".bmp";
                    const auto receipt_file = file + ".receipt.json";
                    const auto receipt = "{\"source_identity\":\"" + source_id + "\",\"genome_identity\":\"" + genome_id + "\",\"frame_index\":" + std::to_string(frame) +
                        ",\"output_identity\":\"" + source_identity_hex(image) + "\",\"frame_identity\":\"" + temporal_frame_identity_hex(source_id, candidate.genome, frame, image) + "\"}\n";
                    research::write_file(output / file, research::encode_bmp(image), research::WriteMode::create);
                    research::write_file(output / receipt_file, receipt, research::WriteMode::create);
                    if (delivered != 0U) manifest += ',';
                    manifest += "{\"source\":\"" + pattern + "\",\"recipe\":\"" + candidate.name + "\",\"file\":\"" + file + "\",\"receipt_file\":\"" + receipt_file + "\",\"receipt\":" + receipt + '}';
                    ++delivered;
                    return true;
                });
            if (!result.ok()) throw std::runtime_error(candidate.name + ": " + result.error->message);
        }
        if (delivered != (final_macros ? 36U : 144U)) throw std::logic_error("candidate render count differs from explicit review budget");
        manifest += "]}\n";
        research::write_file(output / "macro-review.json", manifest, research::WriteMode::create);
        std::cout << delivered << " canonical macro candidate frames with complete source/genome/frame identities written to " << research::path_utf8(output) << '\n';
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
}  // namespace

#ifdef _WIN32
int wmain(const int argc, wchar_t** argv) {
#else
int main(const int argc, char** argv) {
#endif
    if (argc != 2 && (argc != 3 || fs::path{argv[2]} != "--final")) {
        std::cerr << "usage: wave2-macro-gallery NEW_DIRECTORY [--final]\n"; return 2;
    }
    return run(fs::path{argv[1]}, argc == 3);
}
