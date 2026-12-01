#include "faultmine/renaissance_structural.hpp"
#include "faultmine/determinism.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
int failures = 0;
void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

ImageBuffer fixture(const std::uint32_t width, const std::uint32_t height) {
    auto created = make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error("test source allocation failed");
    auto image = std::move(*created.image);
    for (std::size_t p = 0U; p < image.bytes.size() / 4U; ++p) {
        image.bytes[p * 4U] = static_cast<std::uint8_t>(p % 256U);
        image.bytes[p * 4U + 1U] = static_cast<std::uint8_t>((p * 37U + 31U) % 256U);
        image.bytes[p * 4U + 2U] = static_cast<std::uint8_t>((p * 73U + 97U) % 256U);
        image.bytes[p * 4U + 3U] = static_cast<std::uint8_t>((p * 11U + 149U) % 256U);
    }
    return image;
}

OperatorInstance op(const std::string_view type) {
    auto instance = make_renaissance_structural_operator(type, InstanceId{0x12345678U, 0x9abcdef0U});
    if (!instance) throw std::runtime_error("missing structural default");
    return *instance;
}

RenderResult try_render(const ImageBuffer& source, OperatorInstance instance, const RootSeed seed = RootSeed{0x0123456789abcdefULL}) {
    FaultRegistry registry;
    register_renaissance_structural(registry);
    Genome genome;
    genome.root_seed = seed;
    genome.operators.push_back(std::move(instance));
    return render_pipeline(source, genome, registry);
}
ImageBuffer render(const ImageBuffer& source, OperatorInstance instance, const RootSeed seed = RootSeed{0x0123456789abcdefULL}) {
    auto result = try_render(source, std::move(instance), seed);
    if (!result.ok()) throw std::runtime_error(result.error->message);
    return std::move(*result.image);
}
std::vector<std::uint8_t> reds(const ImageBuffer& source) {
    std::vector<std::uint8_t> values;
    for (std::size_t p = 0U; p < source.bytes.size(); p += 4U) values.push_back(source.bytes[p]);
    return values;
}

void morton_contract() {
    auto instance = op(kFaultMortonTiles);
    instance.parameters["tile_log2"] = std::uint64_t{2U};
    const auto source = fixture(4U, 4U);
    const auto first = render(source, instance);
    expect(reds(first) == std::vector<std::uint8_t>({0U,1U,4U,5U,2U,3U,6U,7U,8U,9U,12U,13U,10U,11U,14U,15U}),
           "Morton 4x4 exact deinterleaved addressing");
    instance.parameters["direction"] = std::string{"morton-as-row"};
    expect(render(first, instance) == source, "opposite Morton directions invert exactly on complete tiles");
    instance.parameters["tile_log2"] = std::uint64_t{8U};
    instance.parameters["address_xor"] = std::uint64_t{65535U};
    instance.parameters["boundary"] = std::string{"fill"};
    const auto edge = render(fixture(1U, 1U), instance);
    expect(edge.bytes == std::vector<std::uint8_t>({0U,0U,0U,0U}), "Morton partial-tile missing pixel fills complete RGBA");
}

void geometry_and_alias_contract() {
    auto instance = op(kFaultTileGeometry);
    instance.parameters["tile_size"] = std::uint64_t{2U};
    instance.parameters["stagger"] = false;
    expect(reds(render(fixture(2U,2U), instance)) == std::vector<std::uint8_t>({2U,0U,3U,1U}), "tile-local quarter turn exact vector");
    instance.parameters["mode"] = std::string{"transpose"};
    const auto square = fixture(6U,6U);
    expect(render(render(square, instance), instance) == square, "tile transpose is self-inverse on complete tiles");
    instance = op(kFaultWindowAlias);
    instance.parameters["window_width"] = std::uint64_t{2U};
    instance.parameters["window_height"] = std::uint64_t{1U};
    instance.parameters["row_step"] = std::int64_t{0};
    expect(reds(render(fixture(6U,1U), instance)) == std::vector<std::uint8_t>({0U,1U,1U,0U,0U,1U}), "mirrored alias window duplicates endpoints explicitly");
    instance.parameters["origin_x"] = std::int64_t{-8192};
    instance.parameters["row_step"] = std::int64_t{-256};
    instance.parameters["boundary"] = std::string{"fill"};
    expect(render(fixture(2U,3U), instance).bytes == std::vector<std::uint8_t>(24U,0U), "negative alias origins fill safely");
}

void representation_contract() {
    auto created = make_rgba8_image(2U,1U,std::array<std::uint8_t,8>{1U,2U,3U,4U,5U,6U,7U,8U});
    const auto source = *created.image;
    auto instance = op(kFaultPixelWidth);
    instance.parameters["preserve_alpha"] = false;
    expect(render(source,instance).bytes == std::vector<std::uint8_t>({1U,2U,3U,4U,4U,5U,6U,7U}), "3-byte logical pixels deliberately overlap RGBA groups");
    instance.parameters["preserve_alpha"] = true;
    instance.parameters["source_layout"] = std::string{"rgb"};
    expect(render(source,instance) == source, "matching virtual RGB width preserves canonical pixels with original alpha");
    instance.parameters["channel_phase"] = std::int64_t{-32};
    instance.parameters["boundary"] = std::string{"fill"};
    expect(render(source,instance).bytes == std::vector<std::uint8_t>({0U,0U,0U,4U,0U,0U,0U,8U}), "pixel-width negative phase never accesses host memory");

    const auto single = *make_rgba8_image(1U,1U,std::array<std::uint8_t,4>{10U,20U,200U,250U}).image;
    instance = op(kFaultFixedPointLanes);
    instance.parameters["fraction_bits"] = std::uint64_t{8U};
    instance.parameters["signed_word"] = false;
    instance.parameters["bias"] = std::int64_t{0};
    expect(render(single,instance).bytes == std::vector<std::uint8_t>({20U,200U,10U,250U}), "unsigned fixed-point pair decode is explicit little endian");
    instance.parameters["signed_word"] = true;
    expect(render(single,instance).bytes == std::vector<std::uint8_t>({20U,201U,10U,250U}), "negative fixed-point division truncates toward zero before modular byte wrap");
    instance.parameters["overflow"] = std::string{"clamp"};
    expect(render(single,instance).bytes == std::vector<std::uint8_t>({20U,0U,10U,250U}), "fixed-point clamp is distinct from simulated overflow");
}

// Independent dense Walsh oracle uses basis parity, rather than butterflies.
std::int64_t parity_sign(std::size_t value) {
    bool odd = false;
    while (value != 0U) { odd = !odd; value &= value - 1U; }
    return odd ? -1 : 1;
}
ImageBuffer hadamard_oracle(const ImageBuffer& source) {
    auto output = source;
    constexpr std::size_t n = 4U;
    for (std::size_t c = 0U; c < 3U; ++c) {
        std::array<std::int64_t,16> coefficients{};
        for (std::size_t v = 0U; v < n; ++v) for (std::size_t u = 0U; u < n; ++u) {
            for (std::size_t y = 0U; y < n; ++y) for (std::size_t x = 0U; x < n; ++x) {
                coefficients[v*n+u] += (static_cast<std::int64_t>(source.bytes[(y*n+x)*4U+c])-128) * parity_sign(v&y) * parity_sign(u&x);
            }
        }
        for (std::size_t y = 0U; y < n; ++y) for (std::size_t x = 0U; x < n; ++x) {
            std::int64_t value = 0;
            for (std::size_t v = 0U; v < n; ++v) for (std::size_t u = 0U; u < n; ++u) {
                const auto index = v*n+u;
                const auto source_index = index == 0U ? 0U : 1U+(index-1U+3U)%15U;
                const auto coefficient = index == 0U ? coefficients[0] : (index*100U < 16U*65U ? (coefficients[source_index]/17*17*320)/256 : 0);
                value += coefficient * parity_sign(v&y) * parity_sign(u&x);
            }
            output.bytes[(y*n+x)*4U+c] = static_cast<std::uint8_t>(std::clamp<std::int64_t>(value/16+128,0,255));
        }
    }
    return output;
}
void transform_contract() {
    auto instance = op(kFaultHadamardBlocks);
    instance.parameters["block_log2"] = std::uint64_t{2U};
    instance.parameters["coefficient_shift"] = std::uint64_t{3U};
    instance.parameters["quant_step"] = std::uint64_t{17U};
    expect(render(fixture(4U,4U),instance) == hadamard_oracle(fixture(4U,4U)), "coefficient pathology matches independent dense Walsh oracle");
    instance.parameters["mode"] = std::string{"retain"};
    instance.parameters["keep_percent"] = std::uint64_t{100U};
    instance.parameters["quant_step"] = std::uint64_t{1U};
    instance.parameters["gain_256"] = std::int64_t{256};
    instance.parameters["preserve_dc"] = false;
    for (std::uint64_t log2 = 1U; log2 <= 4U; ++log2) {
        instance.parameters["block_log2"] = log2;
        for (const auto& dimensions : std::array<std::pair<std::uint32_t,std::uint32_t>,4>{{{1U,1U},{1U,19U},{23U,1U},{23U,19U}}}) {
            const auto source = fixture(dimensions.first,dimensions.second);
            expect(render(source,instance) == source, "neutral transform is lossless including replicated partial blocks");
        }
    }
    // A thin valid source has small memory but excessive padded block work.
    expect(!try_render(fixture(1U,1048577U),instance).ok(), "Hadamard rejects padded work above 16 Mi pixels");
}

void residual_contract() {
    auto instance = op(kFaultPredictiveResidual);
    instance.parameters["block_size"] = std::uint64_t{2U};
    instance.parameters["reference_dx"] = std::int64_t{0};
    instance.parameters["residual_gain_256"] = std::int64_t{256};
    instance.parameters["residual_quant"] = std::uint64_t{1U};
    instance.parameters["prediction_channel_shift"] = std::uint64_t{0U};
    const auto source = fixture(7U,5U);
    expect(render(source,instance) == source, "correct prediction plus exact residual reconstructs source byte for byte");
    instance.parameters["residual_gain_256"] = std::int64_t{0};
    instance.parameters["reference_dx"] = std::int64_t{1};
    expect(reds(render(fixture(4U,2U),instance)) == std::vector<std::uint8_t>({2U,2U,0U,0U,2U,2U,0U,0U}), "missing residual and wrong reference yield exact stale block plateaus");
}

void masks_and_bounds() {
    FaultRegistry registry;
    register_renaissance_structural(registry);
    const auto source = fixture(17U,13U);
    expect(registry.schema_registry().descriptors().size() == 7U, "structural catalogue has seven distinct operator contracts");
    expect(!make_renaissance_structural_operator("not.a.fault",InstanceId{}), "unknown factory type fails explicitly");
    for (const auto& descriptor : registry.schema_registry().descriptors()) {
        const auto original = op(descriptor.type_id);
        expect(descriptor.minimum_topology_mutation_policy == 2U, "new entries do not perturb v1 topology draws");
        expect(try_render(source,original).ok(), "every explicit default executes");
        auto instance = original;
        instance.enabled = false;
        expect(render(source,instance) == source, "disabled new operator is exact no-op");
        instance = original;
        instance.parameters["mask_mode"] = std::string{"none"};
        expect(render(source,instance) == source, "empty mask preserves whole source exactly");
        instance.parameters["mask_invert"] = true;
        expect(render(source,instance) == render(source,original), "mask inversion complements empty selection");
        instance = original;
        instance.parameters["mask_mode"] = std::string{"top"};
        const auto masked = render(source,instance);
        for (std::size_t y = 7U; y < source.height; ++y) {
            const auto row = y*source.row_stride;
            expect(std::equal(source.bytes.begin()+static_cast<std::ptrdiff_t>(row),source.bytes.begin()+static_cast<std::ptrdiff_t>(row+source.row_stride),masked.bytes.begin()+static_cast<std::ptrdiff_t>(row)), "top mask preserves unselected lower rows exactly");
        }
        instance = original;
        instance.parameters["mask_mode"] = std::string{"noise"};
        instance.parameters["mask_scale"] = std::uint64_t{1U};
        expect(render(source,instance) == render(source,instance), "spatial noise mask is independently reproducible");
        Genome genome;
        genome.root_seed = RootSeed{123U};
        genome.operators.push_back(instance);
        const auto parsed = parse_genome(serialize_canonical_genome(genome),registry.schema_registry());
        expect(parsed.ok() && *parsed.genome == genome, "new typed genomes survive strict canonical roundtrip");
        for (const auto& parameter : descriptor.parameters) {
            expect(parameter.mutation.domain != MutationDomain::opaque, "every new gene exposes typed mutation metadata");
            instance = original;
            if (parameter.kind == ParameterKind::unsigned_integer) {
                instance.parameters[parameter.name] = std::numeric_limits<std::uint64_t>::max();
                expect(!try_render(source,instance).ok(), "extreme unsigned persisted values rejected");
                instance.parameters[parameter.name] = parameter.mutation.unsigned_min;
                expect(try_render(fixture(1U,1U),instance).ok(), "minimum unsigned bound executes on 1x1 source");
                instance.parameters[parameter.name] = parameter.mutation.unsigned_max;
                expect(try_render(fixture(3U,5U),instance).ok(), "maximum unsigned bound executes on partial tiles");
            } else if (parameter.kind == ParameterKind::signed_integer) {
                instance.parameters[parameter.name] = std::numeric_limits<std::int64_t>::min();
                expect(!try_render(source,instance).ok(), "INT64_MIN rejected before addressing arithmetic");
                instance.parameters[parameter.name] = parameter.mutation.signed_min;
                expect(try_render(fixture(3U,5U),instance).ok(), "minimum signed bound remains safe");
                instance.parameters[parameter.name] = parameter.mutation.signed_max;
                expect(try_render(fixture(3U,5U),instance).ok(), "maximum signed bound remains safe");
            } else if (parameter.kind == ParameterKind::text) {
                instance.parameters[parameter.name] = std::string{"unsupported"};
                expect(!try_render(source,instance).ok(), "unknown enum rejected instead of silently changing meaning");
                for (const auto& value : parameter.mutation.choices) {
                    instance.parameters[parameter.name] = value;
                    expect(try_render(source,instance).ok(), "every declared enum choice executes");
                }
            }
            instance = original;
            instance.parameters.erase(parameter.name);
            expect(!try_render(source,instance).ok(), "missing required new parameter rejected");
        }
    }
}

void composed_boundary_properties() {
    FaultRegistry registry;
    register_renaissance_structural(registry);
    DeterministicStream choices{0x3141592653589793ULL};
    for (const auto& descriptor : registry.schema_registry().descriptors()) {
        for (std::uint64_t ordinal = 0U; ordinal < 128U; ++ordinal) {
            auto instance = op(descriptor.type_id);
            for (const auto& parameter : descriptor.parameters) {
                const auto& metadata = parameter.mutation;
                if (parameter.kind == ParameterKind::unsigned_integer) {
                    instance.parameters[parameter.name] = choices.uniform_closed(metadata.unsigned_min,metadata.unsigned_max);
                } else if (parameter.kind == ParameterKind::signed_integer) {
                    const auto span = static_cast<std::uint64_t>(metadata.signed_max-metadata.signed_min);
                    instance.parameters[parameter.name] = metadata.signed_min + static_cast<std::int64_t>(choices.uniform_closed(0U,span));
                } else if (parameter.kind == ParameterKind::boolean) {
                    instance.parameters[parameter.name] = choices.uniform_below(2U) != 0U;
                } else {
                    instance.parameters[parameter.name] = metadata.choices[static_cast<std::size_t>(choices.uniform_below(metadata.choices.size()))];
                }
            }
            const auto source = fixture(static_cast<std::uint32_t>(1U+choices.uniform_below(19U)),static_cast<std::uint32_t>(1U+choices.uniform_below(17U)));
            const auto first = try_render(source,instance,RootSeed{ordinal});
            const auto second = try_render(source,instance,RootSeed{ordinal});
            expect(first.ok() && second.ok() && *first.image == *second.image,
                   "joint legal parameter combinations remain bounded and deterministically reproducible");
        }
    }
}

void default_goldens(const bool print) {
    const auto source = fixture(17U,13U);
    const std::array<const char*,7> types{kFaultMortonTiles,kFaultTileGeometry,kFaultWindowAlias,kFaultPixelWidth,kFaultFixedPointLanes,kFaultHadamardBlocks,kFaultPredictiveResidual};
    const std::array<const char*,7> goldens{
        "1075405c44aed4fb936cdc3ad212d494d1ebc9f8883cc2e879884b60a07d40f3",
        "2b99fb231bcbbcf81f2cb27a146f79acc75941a376b6b1b62a634d0a1f91f411",
        "6c687d13e2c589f68fd5e92aa046967c1ce4eda9e2f947e878ab0ca00602aa54",
        "87b0af9aa418a3916222073ddfaf036ee64f015fb2f8fce98a4733ddf2e6d316",
        "f716a0a72823f5406513c8cc62483c2c1b8979cbddd78e88a61bcc1bc202824f",
        "6dbbc834c1ec0844a466b4b6d34a6e8002aa691b446cd3dc8044d5d6bd006cf5",
        "447f5329ce8aa4cc67ada0023def2b9b47754ba3b719b5ae9ecf0c7e922c4a21"};
    for (std::size_t i = 0U; i < types.size(); ++i) {
        const auto identity = source_identity_hex(render(source,op(types[i])));
        if (print) std::cout << types[i] << " " << identity << '\n';
        else expect(identity == goldens[i], "structural v1 default golden hash remains exact");
    }
}
}  // namespace

int main(const int argc, char** argv) {
    try {
        morton_contract(); geometry_and_alias_contract(); representation_contract();
        transform_contract(); residual_contract(); masks_and_bounds(); composed_boundary_properties();
        default_goldens(argc == 2 && std::string_view{argv[1]} == "--print-goldens");
    } catch (const std::exception& error) { std::cerr << "ERROR: " << error.what() << '\n'; return 2; }
    if (failures != 0) { std::cerr << failures << " structural contract failures\n"; return 1; }
    std::cout << "Renaissance structural contracts passed\n";
    return 0;
}
