// Manual structural study driver; linked against the ordinary faultmine_core.
// This uses the CPU pipeline. It is not a native UI or temporal qualification.
#include "faultmine/temporal_corruption_structural.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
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
constexpr std::uint32_t width = 320U, height = 208U;
constexpr RootSeed seed{0x0123456789abcdefULL};
constexpr InstanceId id{0x12345678U, 0x9abcdef0U};
ImageBuffer source(const std::string_view family) {
    auto created = make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error("source allocation failed");
    auto result = std::move(*created.image);
    for (U y = 0U; y < height; ++y) for (U x = 0U; x < width; ++x) {
        const auto p = static_cast<std::size_t>((y * width + x) * 4U);
        U r = 16U + x * 223U / (width - 1U), g = 24U + y * 207U / (height - 1U), b = 32U + ((x + y) * 191U) / (width + height - 2U);
        if (family == "architecture") {
            const U column = x / 40U, row = y / 32U;
            r = 36U + (column * 29U + row * 13U) % 150U;
            g = 48U + (column * 11U + row * 31U) % 160U;
            b = 65U + (column * 37U + row * 7U) % 180U;
            if (x % 40U >= 5U && x % 40U <= 33U && y % 32U >= 6U && y % 32U <= 24U) {
                r = 10U + column * 9U; g = 18U + row * 12U; b = 26U + (x * 11U + y * 5U) % 80U;
                if ((column + row) % 3U == 1U) { r = 210U + y % 40U; g = 140U + x % 80U; b = 35U; }
            }
            if (x % 40U <= 1U || y % 32U == 0U) { r = 210U; g = 220U; b = 225U; }
        } else {
            const I dx = static_cast<I>(x) - 176, dy = static_cast<I>(y) - 96;
            const U squared = static_cast<U>(dx * dx + dy * dy);
            if ((squared / 520U) % 7U == 0U) { r = 235U; g = 230U; b = 210U; }
            if ((x + y * 2U) % 71U < 3U) { r = 20U; g = 28U; b = 40U; }
            if (x >= 29U && x < 92U && y >= 48U && y < 158U) { r = 225U; g = 60U + y / 3U; b = 43U; }
            if (x >= 44U && x < 79U && y >= 69U && y < 136U) { r = 22U; g = 30U; b = 38U; }
        }
        result.bytes[p] = static_cast<std::uint8_t>(r);
        result.bytes[p + 1U] = static_cast<std::uint8_t>(g);
        result.bytes[p + 2U] = static_cast<std::uint8_t>(b);
        result.bytes[p + 3U] = 255U;
    }
    return result;
}
OperatorInstance op(const std::string_view type) {
    const auto instance = make_temporal_corruption_structural_operator(type, id);
    if (!instance) throw std::runtime_error("unknown study operator");
    return *instance;
}
struct Study { S name; Genome genome; };
Study study(S name, OperatorInstance instance) {
    Genome genome; genome.root_seed = seed; genome.operators.push_back(std::move(instance));
    return {std::move(name), std::move(genome)};
}
std::vector<Study> studies() {
    Genome identity; identity.root_seed = seed;
    std::vector<Study> result{{"00-source", identity}};
    auto instance = op(kFaultAddressFracture);
    instance.parameters["page_log2"] = U{4}; instance.parameters["levels"] = U{4};
    instance.parameters["fracture_256"] = U{160}; result.push_back(study("01-address-fold", instance));
    instance.parameters["routing"] = S{"carry-positive"}; instance.parameters["fracture_256"] = U{96};
    result.push_back(study("02-address-carry", instance));
    instance.parameters["routing"] = S{"fold-high"}; instance.parameters["gate"] = S{"luma-high"};
    instance.parameters["threshold"] = U{128}; instance.parameters["fracture_256"] = U{208};
    result.push_back(study("03-address-gated", instance));
    instance = op(kFaultBitplaneCoupling);
    instance.parameters["step_y"] = I{1};
    for (const U bits : {U{31}, U{112}, U{224}}) {
        instance.parameters["plane_mask"] = bits;
        result.push_back(study("0" + std::to_string(result.size()) + "-bits-" + std::to_string(bits), instance));
    }
    instance = op(kFaultErasureReconstruction);
    instance.parameters["tile_width"] = U{8}; instance.parameters["tile_height"] = U{12}; instance.parameters["loss_256"] = U{72};
    result.push_back(study("07-erasure-72", instance));
    instance.parameters["loss_256"] = U{144}; result.push_back(study("08-erasure-144", instance));
    instance.parameters["reconstruction"] = S{"parity"}; result.push_back(study("09-erasure-parity", instance));
    return result;
}
void write_text(const std::filesystem::path& path, const S& text) {
    std::ofstream file(path, std::ios::binary);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file) throw std::runtime_error("text export failed: " + path.string());
}
void write_image(const std::filesystem::path& path, const ImageBuffer& image) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(image.bytes.data()), static_cast<std::streamsize>(image.bytes.size()));
    if (!file) throw std::runtime_error("RGBA export failed: " + path.string());
}
} // namespace
int main(const int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("usage: structural-probe OUTPUT_DIRECTORY");
        const std::filesystem::path root{argv[1]};
        std::filesystem::create_directories(root);
        FaultRegistry faults; register_temporal_corruption_structural(faults);
        const auto cases = studies();
        std::ofstream receipt(root / "receipts.jsonl", std::ios::binary);
        if (!receipt) throw std::runtime_error("cannot open receipts");
        for (const S& family : {S{"geometry-gradient"}, S{"architecture"}}) {
            const auto input = source(family);
            const auto input_id = source_identity_hex(input);
            const auto directory = root / family; std::filesystem::create_directories(directory);
            write_image(directory / "source.rgba", input);
            for (const auto& item : cases) {
                PipelineMemoryEstimate memory;
                if (const auto error = estimate_pipeline_memory(input, item.genome, faults, memory)) throw std::runtime_error(error->message);
                std::array<double, 3U> milliseconds{}; S image_id; ImageBuffer output;
                for (std::size_t trial = 0U; trial < milliseconds.size(); ++trial) {
                    const auto before = std::chrono::steady_clock::now();
                    auto rendered = render_pipeline(input, item.genome, faults);
                    const auto after = std::chrono::steady_clock::now();
                    if (!rendered.ok()) throw std::runtime_error(rendered.error ? rendered.error->message : "no canonical image");
                    milliseconds[trial] = std::chrono::duration<double,std::milli>(after - before).count();
                    const auto observed = source_identity_hex(*rendered.image);
                    if (trial != 0U && observed != image_id) throw std::runtime_error("repeat changed canonical pixels");
                    image_id = observed; output = std::move(*rendered.image);
                }
                write_image(directory / (item.name + ".rgba"), output);
                write_text(directory / (item.name + ".genome.json"), serialize_canonical_genome(item.genome));
                receipt << "{\"family\":" << std::quoted(family) << ",\"name\":" << std::quoted(item.name)
                    << ",\"width\":" << width << ",\"height\":" << height << ",\"seed\":\"0123456789abcdef\""
                    << ",\"source_identity\":" << std::quoted(input_id) << ",\"genome_identity\":" << std::quoted(genome_identity_hex(item.genome))
                    << ",\"output_identity\":" << std::quoted(image_id) << ",\"retained_bytes\":" << memory.retained_history_bytes
                    << ",\"working_bytes\":" << memory.working_bytes << ",\"peak_pixel_bytes\":" << memory.peak_bytes
                    << ",\"render_ms\":[" << milliseconds[0U] << ',' << milliseconds[1U] << ',' << milliseconds[2U] << "]}\n";
                std::cout << family << ' ' << item.name << ' ' << image_id << '\n';
            }
        }
        if (!receipt) throw std::runtime_error("receipt export failed");
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
