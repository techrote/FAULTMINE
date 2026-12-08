#include "faultmine/temporal_corruption_structural.hpp"
#include "faultmine/determinism.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Reconstructed from the locally committed suite after executor loss.
// Publication is not evidence that this translation unit has run; CI results
// must accompany any qualification claim.
namespace {
using namespace faultmine::core;
using U = std::uint64_t;
using I = std::int64_t;
using S = std::string;
constexpr RootSeed seed{0x0123456789abcdefULL};
constexpr InstanceId id{0x12345678U, 0x9abcdef0U};
constexpr std::array<std::string_view, 3U> types{
    kFaultAddressFracture, kFaultBitplaneCoupling, kFaultErasureReconstruction};
std::size_t assertions = 0U;
std::size_t failures = 0U;
void expect(const bool condition, const std::string_view message) {
    ++assertions;
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer fixture(const std::uint32_t width, const std::uint32_t height) {
    auto created = make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error("fixture allocation failed");
    auto result = std::move(*created.image);
    constexpr std::array<std::uint8_t, 4U> alpha{0U, 1U, 127U, 255U};
    for (std::size_t p = 0U; p < result.bytes.size() / 4U; ++p) {
        result.bytes[p * 4U] = static_cast<std::uint8_t>((p * 47U + 5U) % 256U);
        result.bytes[p * 4U + 1U] = static_cast<std::uint8_t>((p * 31U + 91U) % 256U);
        result.bytes[p * 4U + 2U] = static_cast<std::uint8_t>((p * 83U + 173U) % 256U);
        result.bytes[p * 4U + 3U] = alpha[p % alpha.size()];
    }
    return result;
}
ImageBuffer gray(const std::uint32_t width, const std::vector<std::uint8_t>& values) {
    if (width == 0U || values.empty() || values.size() % width != 0U) throw std::runtime_error("bad gray fixture");
    auto result = fixture(width, static_cast<std::uint32_t>(values.size() / width));
    for (std::size_t p = 0U; p < values.size(); ++p)
        for (std::size_t c = 0U; c < 3U; ++c) result.bytes[p * 4U + c] = values[p];
    return result;
}
std::vector<std::uint8_t> reds(const ImageBuffer& image) {
    std::vector<std::uint8_t> result;
    for (std::size_t p = 0U; p < image.bytes.size(); p += 4U) result.push_back(image.bytes[p]);
    return result;
}
OperatorInstance op(const std::string_view type) {
    auto result = make_temporal_corruption_structural_operator(type, id);
    if (!result) throw std::runtime_error("factory omitted registered type");
    return *result;
}
FaultRegistry registry() {
    FaultRegistry result;
    register_temporal_corruption_structural(result);
    return result;
}
Genome genome_for(const OperatorInstance& instance) {
    Genome genome; genome.root_seed = seed; genome.operators.push_back(instance); return genome;
}
RenderResult try_render(const ImageBuffer& input, const OperatorInstance& instance) {
    const auto faults = registry();
    return render_pipeline(input, genome_for(instance), faults);
}
ImageBuffer render(const ImageBuffer& input, const OperatorInstance& instance) {
    auto result = try_render(input, instance);
    if (!result.ok()) throw std::runtime_error(result.error ? result.error->message : "missing render");
    return std::move(*result.image);
}
U u(const OperatorInstance& instance, const char* key) { return std::get<U>(instance.parameters.at(key)); }
I i(const OperatorInstance& instance, const char* key) { return std::get<I>(instance.parameters.at(key)); }
const S& s(const OperatorInstance& instance, const char* key) { return std::get<S>(instance.parameters.at(key)); }
bool b(const OperatorInstance& instance, const char* key) { return std::get<bool>(instance.parameters.at(key)); }
std::size_t at(const ImageBuffer& image, const I x, const I y) {
    return (static_cast<std::size_t>(y) * image.width + static_cast<std::size_t>(x)) * 4U;
}
// Independent signed remainder/clamp/fill oracle: no production address helper.
std::optional<I> resolve(I coordinate, const I extent, const S& boundary) {
    if (coordinate >= 0 && coordinate < extent) return coordinate;
    if (boundary == "fill") return std::nullopt;
    if (boundary == "clamp") return std::min(std::max(coordinate, I{0}), extent - 1);
    coordinate %= extent;
    return coordinate < 0 ? coordinate + extent : coordinate;
}
std::optional<std::size_t> sample(const ImageBuffer& image, const I x, const I y, const S& boundary) {
    const auto sx = resolve(x, image.width, boundary), sy = resolve(y, image.height, boundary);
    if (!sx || !sy) return std::nullopt;
    return at(image, *sx, *sy);
}
U luma(const ImageBuffer& image, const I x, const I y) {
    const auto p = at(image, x, y);
    return (54U * image.bytes[p] + 183U * image.bytes[p + 1U] + 19U * image.bytes[p + 2U] + 128U) / 256U;
}
bool gate(const OperatorInstance& instance, const U value) {
    const auto& mode = s(instance, "gate");
    if (mode == "all") return true;
    if (mode == "luma-high") return value >= u(instance, "threshold");
    if (mode == "luma-low") return value <= u(instance, "threshold");
    return ((value / (U{1} << (u(instance, "threshold") % 8U))) % 2U) != 0U;
}
bool selected(const ImageBuffer& input, const OperatorInstance& instance, const I x, const I y) {
    const auto& mode = s(instance, "mask_mode");
    const auto threshold = u(instance, "mask_threshold"), scale = u(instance, "mask_scale");
    const auto ux = static_cast<U>(x), uy = static_cast<U>(y);
    bool yes = false;
    if (mode == "all") yes = true;
    else if (mode == "left") yes = ux * 256U < static_cast<U>(input.width) * (threshold + 1U);
    else if (mode == "top") yes = uy * 256U < static_cast<U>(input.height) * (threshold + 1U);
    else if (mode == "checker") yes = (ux / scale + uy / scale) % 2U == 0U;
    else if (mode == "luma") yes = luma(input, x, y) >= threshold;
    else if (mode == "bitplane") yes = (luma(input, x, y) / (U{1} << (threshold % 8U))) % 2U != 0U;
    else if (mode == "noise") {
        const std::array<U, 3U> words{ux / scale, uy / scale, scale};
        yes = (derive_stream_seed(seed, instance.instance_id, "renaissance-spatial-mask-v1", words) & 255U) <= threshold;
    } else if (mode == "ellipse") {
        const I nx = static_cast<I>(((2U * ux + 1U) * 256U) / input.width) - 256;
        const I ny = static_cast<I>(((2U * uy + 1U) * 256U) / input.height) - 256;
        yes = nx * nx + ny * ny <= static_cast<I>(threshold * 256U);
    }
    return yes != b(instance, "mask_invert");
}
ImageBuffer masked(const ImageBuffer& input, ImageBuffer output, const OperatorInstance& instance) {
    for (I y = 0; y < input.height; ++y) for (I x = 0; x < input.width; ++x)
        if (!selected(input, instance, x, y)) for (std::size_t c = 0U; c < 4U; ++c)
            output.bytes[at(input, x, y) + c] = input.bytes[at(input, x, y) + c];
    return output;
}

// On-demand page decisions and quotient/remainder routing deliberately differ
// from the production cached maps and bitwise address transform.
ImageBuffer fracture_reference(const ImageBuffer& input, const OperatorInstance& instance) {
    auto output = input;
    const auto& boundary = s(instance, "boundary");
    const auto& routing = s(instance, "routing");
    const auto& axes = s(instance, "axes");
    for (I y = 0; y < input.height; ++y) for (I x = 0; x < input.width; ++x) {
        I sx = x, sy = y;
        bool present = true;
        for (U remaining = u(instance, "levels"); remaining != 0U; --remaining) {
            const U level = remaining - 1U;
            const I side = I{1} << (u(instance, "page_log2") + level);
            const auto rx = resolve(sx, input.width, boundary), ry = resolve(sy, input.height, boundary);
            if (!rx || !ry) { present = false; break; }
            sx = *rx; sy = *ry;
            const I px = sx / side, py = sy / side, half = side / 2;
            const std::array<U, 3U> words{static_cast<U>(px), static_cast<U>(py), static_cast<U>(side)};
            const U key = derive_stream_seed(seed, instance.instance_id, "temporal-corruption-address-page-v1", words);
            const I cx = std::min(px * side + half, static_cast<I>(input.width) - 1);
            const I cy = std::min(py * side + half, static_cast<I>(input.height) - 1);
            if ((key + u(instance, "field_phase")) % 256U >= u(instance, "fracture_256") || !gate(instance, luma(input, cx, cy))) continue;
            const auto remap = [&](const I q) {
                const I base = (q / side) * side, local = q % side;
                if (routing == "swap") return base + (local < half ? local + half : local - half);
                if (routing == "fold-low") return base + local % half;
                if (routing == "fold-high") return base + half + local % half;
                if (routing == "carry-positive") return q + half;
                return q - half;
            };
            if (axes == "x" || axes == "xy" || (axes == "alternating" && level % 2U == 0U)) sx = remap(sx);
            if (axes == "y" || axes == "xy" || (axes == "alternating" && level % 2U != 0U)) sy = remap(sy);
        }
        const auto donor = present ? sample(input, sx, sy, boundary) : std::nullopt;
        for (std::size_t c = 0U; c < 4U; ++c) output.bytes[at(input, x, y) + c] = donor ? input.bytes[*donor + c] : 0U;
    }
    return masked(input, std::move(output), instance);
}

// Materialize 24 separate binary planes. Packed production channel reads cannot
// accidentally serve as their own oracle.
ImageBuffer coupling_reference(const ImageBuffer& input, const OperatorInstance& instance) {
    const std::size_t pixels = input.bytes.size() / 4U;
    std::array<std::vector<std::uint8_t>, 24U> planes;
    for (std::size_t channel = 0U; channel < 3U; ++channel) for (std::size_t bit = 0U; bit < 8U; ++bit) {
        auto& plane = planes[channel * 8U + bit]; plane.resize(pixels);
        for (std::size_t p = 0U; p < pixels; ++p)
            plane[p] = static_cast<std::uint8_t>((input.bytes[p * 4U + channel] / (U{1} << bit)) % 2U);
    }
    auto output = input;
    for (I y = 0; y < input.height; ++y) for (I x = 0; x < input.width; ++x) for (std::size_t channel = 0U; channel < 3U; ++channel) {
        U value = 0U;
        for (std::size_t bit = 0U; bit < 8U; ++bit) {
            U result = planes[channel * 8U + bit][at(input, x, y) / 4U];
            if ((u(instance, "plane_mask") / (U{1} << bit)) % 2U != 0U) {
                const I distance = s(instance, "spacing") == "linear" ? static_cast<I>(bit + 1U) : I{1} << bit;
                const auto donor1 = sample(input, x + i(instance, "step_x") * distance, y + i(instance, "step_y") * distance, s(instance, "boundary"));
                const auto donor2 = sample(input, x - i(instance, "step_x") * distance, y - i(instance, "step_y") * distance, s(instance, "boundary"));
                const auto plane = static_cast<std::size_t>((channel + u(instance, "channel_shift")) % 3U) * 8U
                    + static_cast<std::size_t>((bit + u(instance, "plane_shift")) % 8U);
                const U a = donor1 ? planes[plane][*donor1 / 4U] : 0U;
                const U z = donor2 ? planes[plane][*donor2 / 4U] : 0U;
                if (s(instance, "rule") == "replace") result = a;
                else if (s(instance, "rule") == "xor") result = (result + a) % 2U;
                else result = result + a + z >= 2U ? 1U : 0U;
            }
            value += result * (U{1} << bit);
        }
        output.bytes[at(input, x, y) + channel] = static_cast<std::uint8_t>(value);
    }
    return masked(input, std::move(output), instance);
}

// Dense, per-pixel erasure reference recomputes loss and ray admission. It
// shares neither the production loss grid nor its tile-output traversal.
ImageBuffer erasure_reference(const ImageBuffer& input, const OperatorInstance& instance) {
    const I tw = static_cast<I>(u(instance, "tile_width")), th = static_cast<I>(u(instance, "tile_height"));
    const I columns = (static_cast<I>(input.width) + tw - 1) / tw, rows = (static_cast<I>(input.height) + th - 1) / th;
    const auto lost = [&](const I gx, const I gy) {
        const std::array<U, 4U> words{static_cast<U>(gx), static_cast<U>(gy), static_cast<U>(tw), static_cast<U>(th)};
        const U key = derive_stream_seed(seed, instance.instance_id, "temporal-corruption-erasure-packet-v1", words);
        if ((key + u(instance, "field_phase")) % 256U >= u(instance, "loss_256")) return false;
        U total = 0U, count = 0U;
        for (I y = gy * th; y < std::min((gy + 1) * th, static_cast<I>(input.height)); ++y)
            for (I x = gx * tw; x < std::min((gx + 1) * tw, static_cast<I>(input.width)); ++x) { total += luma(input, x, y); ++count; }
        return gate(instance, (total + count / 2U) / count);
    };
    constexpr std::array<std::array<I, 2U>, 4U> rays{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
    struct Donor { I x{}, y{}, distance{}; bool found{}; };
    auto output = input;
    for (I y = 0; y < input.height; ++y) for (I x = 0; x < input.width; ++x) {
        if (!lost(x / tw, y / th)) continue;
        std::array<Donor, 4U> donors{};
        for (std::size_t direction = 0U; direction < rays.size(); ++direction) {
            if ((s(instance, "axes") == "horizontal" && direction > 1U) || (s(instance, "axes") == "vertical" && direction < 2U)) continue;
            for (I distance = 1; distance <= static_cast<I>(u(instance, "search_radius")); ++distance) {
                const auto gx = resolve(x / tw + rays[direction][0U] * distance, columns, s(instance, "boundary"));
                const auto gy = resolve(y / th + rays[direction][1U] * distance, rows, s(instance, "boundary"));
                if (!gx || !gy || lost(*gx, *gy)) continue;
                donors[direction] = {*gx * tw + x % tw, *gy * th + y % th, distance, true}; break;
            }
        }
        for (std::size_t channel = 0U; channel < 3U; ++channel) {
            std::array<U, 4U> values{};
            for (std::size_t d = 0U; d < donors.size(); ++d) if (donors[d].found) {
                const auto p = sample(input, donors[d].x, donors[d].y, s(instance, "boundary"));
                values[d] = p ? input.bytes[*p + channel] : 0U;
            }
            U reconstructed = 0U;
            if (s(instance, "reconstruction") == "nearest") {
                I distance = std::numeric_limits<I>::max();
                for (std::size_t d = 0U; d < donors.size(); ++d) if (donors[d].found && donors[d].distance < distance) {
                    reconstructed = values[d]; distance = donors[d].distance;
                }
            } else if (s(instance, "reconstruction") == "parity") {
                for (const auto value : values) reconstructed ^= value;
            } else {
                const auto axis = [&](const std::size_t a, const std::size_t z) -> std::optional<U> {
                    if (!donors[a].found && !donors[z].found) return std::nullopt;
                    if (!donors[a].found) return values[z];
                    if (!donors[z].found) return values[a];
                    const U da = static_cast<U>(donors[a].distance), dz = static_cast<U>(donors[z].distance);
                    return (values[a] * dz + values[z] * da + (da + dz) / 2U) / (da + dz);
                };
                const auto h = axis(0U, 1U), v = axis(2U, 3U);
                reconstructed = h && v ? (*h + *v + 1U) / 2U : (h ? *h : v.value_or(0U));
            }
            U value = 0U;
            for (U bit = 0U; bit < 8U; ++bit) {
                const U place = U{1} << bit;
                const U from = (u(instance, "retained_bits") / place) % 2U != 0U ? input.bytes[at(input, x, y) + channel] : reconstructed;
                value += ((from / place) % 2U) * place;
            }
            output.bytes[at(input, x, y) + channel] = static_cast<std::uint8_t>(value);
        }
    }
    return masked(input, std::move(output), instance);
}
ImageBuffer reference(const ImageBuffer& input, const OperatorInstance& instance) {
    if (instance.type_id == kFaultAddressFracture) return fracture_reference(input, instance);
    if (instance.type_id == kFaultBitplaneCoupling) return coupling_reference(input, instance);
    return erasure_reference(input, instance);
}

void hand_vectors() {
    auto instance = op(kFaultAddressFracture);
    instance.parameters["page_log2"] = U{2}; instance.parameters["levels"] = U{1};
    instance.parameters["fracture_256"] = U{256}; instance.parameters["axes"] = S{"x"};
    const auto labels = gray(8U, {0U,1U,2U,3U,4U,5U,6U,7U});
    const std::array<S, 5U> routes{"swap", "fold-low", "fold-high", "carry-positive", "carry-negative"};
    const std::array<std::vector<std::uint8_t>, 5U> expected{{
        {2U,3U,0U,1U,6U,7U,4U,5U}, {0U,1U,0U,1U,4U,5U,4U,5U},
        {2U,3U,2U,3U,6U,7U,6U,7U}, {2U,3U,4U,5U,6U,7U,0U,1U},
        {6U,7U,0U,1U,2U,3U,4U,5U}}};
    for (std::size_t r = 0U; r < routes.size(); ++r) {
        instance.parameters["routing"] = routes[r];
        expect(reds(render(labels, instance)) == expected[r], "single-page exact routing vector");
    }
    instance.parameters["levels"] = U{2}; instance.parameters["routing"] = S{"fold-low"};
    expect(reds(render(labels, instance)) == std::vector<std::uint8_t>({0U,1U,0U,1U,0U,1U,0U,1U}), "coarse then fine folded address");
    instance.parameters["routing"] = S{"carry-negative"}; instance.parameters["boundary"] = S{"fill"};
    const auto filled = render(labels, instance);
    for (std::size_t p = 0U; p < 6U; ++p) for (std::size_t c = 0U; c < 4U; ++c)
        expect(filled.bytes[p * 4U + c] == 0U, "fill remains absent after first failed level");

    instance = op(kFaultBitplaneCoupling);
    instance.parameters["plane_mask"] = U{1}; instance.parameters["step_x"] = I{1}; instance.parameters["step_y"] = I{0};
    instance.parameters["channel_shift"] = U{0};
    const auto binary = gray(5U, {0U,1U,0U,1U,1U});
    const std::array<S, 3U> rules{"replace", "majority", "xor"};
    const std::array<std::vector<std::uint8_t>, 3U> bits{{{1U,0U,1U,1U,0U},{1U,0U,1U,1U,1U},{1U,1U,1U,0U,1U}}};
    for (std::size_t r = 0U; r < rules.size(); ++r) {
        instance.parameters["rule"] = rules[r];
        expect(reds(render(binary, instance)) == bits[r], "bitplane exact elementary rule vector");
    }

    instance = op(kFaultErasureReconstruction);
    instance.parameters["tile_width"] = U{1}; instance.parameters["tile_height"] = U{1};
    instance.parameters["loss_256"] = U{256}; instance.parameters["gate"] = S{"luma-high"};
    instance.parameters["retained_bits"] = U{0}; instance.parameters["axes"] = S{"horizontal"};
    const auto erased = gray(4U, {10U,200U,220U,70U});
    const std::array<S, 3U> reconstructions{"linear", "nearest", "parity"};
    const std::array<std::vector<std::uint8_t>, 3U> repaired{{{10U,30U,50U,70U},{10U,10U,70U,70U},{10U,76U,76U,70U}}};
    for (std::size_t r = 0U; r < reconstructions.size(); ++r) {
        instance.parameters["reconstruction"] = reconstructions[r];
        expect(reds(render(erased, instance)) == repaired[r], "erasure exact distance and parity vector");
    }
    instance.parameters["axes"] = S{"cross"}; instance.parameters["reconstruction"] = S{"linear"};
    const auto cross = gray(3U, {0U,30U,0U,10U,200U,50U,0U,90U,0U});
    expect(render(cross, instance).bytes[16U] == 45U, "two reconstructed axes average with nearest rounding");
    instance.parameters["retained_bits"] = U{15};
    expect(render(cross, instance).bytes[16U] == 40U, "retained low bits overlay reconstructed high bits");
    instance.parameters["retained_bits"] = U{0}; instance.parameters["axes"] = S{"horizontal"};
    instance.parameters["tile_width"] = U{2};
    const auto partial = gray(5U, {20U,40U,200U,200U,60U});
    for (const auto& entry : std::array<std::pair<S, std::uint8_t>, 3U>{{
             {"fill",std::uint8_t{20U}}, {"wrap",std::uint8_t{30U}}, {"clamp",std::uint8_t{50U}}}}) {
        instance.parameters["boundary"] = entry.first;
        expect(render(partial, instance).bytes[12U] == entry.second, "partial donor preserves local coordinate then applies image boundary");
    }
}

void independent_joint_cases() {
    const auto input = fixture(13U, 9U), before = input;
    const auto faults = registry();
    DeterministicStream draws{0xd0c0b0a098765432ULL};
    for (const auto type : types) {
        const auto* descriptor = faults.schema_registry().find(type);
        if (!descriptor) throw std::runtime_error("reference test descriptor missing");
        for (U ordinal = 0U; ordinal < 360U; ++ordinal) {
            auto instance = op(type);
            for (const auto& parameter : descriptor->parameters) {
                if (parameter.name.starts_with("mask_")) continue;
                const auto& domain = parameter.mutation;
                if (parameter.kind == ParameterKind::unsigned_integer)
                    instance.parameters[parameter.name] = draws.uniform_closed(domain.unsigned_min, domain.unsigned_max);
                else if (parameter.kind == ParameterKind::signed_integer)
                    instance.parameters[parameter.name] = domain.signed_min + static_cast<I>(draws.uniform_closed(0U, static_cast<U>(domain.signed_max - domain.signed_min)));
                else if (parameter.kind == ParameterKind::text)
                    instance.parameters[parameter.name] = domain.choices[static_cast<std::size_t>(draws.uniform_below(domain.choices.size()))];
            }
            const auto actual = render(input, instance), expected = reference(input, instance);
            expect(actual == expected, "joint parameter case matches independently structured complete RGBA reference");
            expect(input == before, "structural execution does not mutate borrowed input");
            if (type != kFaultAddressFracture)
                for (std::size_t p = 3U; p < input.bytes.size(); p += 4U)
                    expect(actual.bytes[p] == input.bytes[p], "representation faults preserve destination alpha byte");
        }
    }
}

void masks_and_tiny_sources() {
    constexpr std::array<std::string_view, 9U> modes{"all","none","left","top","checker","luma","bitplane","noise","ellipse"};
    const auto input = fixture(13U, 9U);
    for (const auto type : types) {
        const auto unmasked = render(input, op(type));
        for (const auto mode : modes) for (const bool invert : {false, true}) for (const U threshold : {U{0}, U{127}, U{255}}) for (const U scale : {U{1}, U{4}, U{256}}) {
            auto instance = op(type); instance.parameters["mask_mode"] = S{mode};
            instance.parameters["mask_invert"] = invert; instance.parameters["mask_threshold"] = threshold; instance.parameters["mask_scale"] = scale;
            expect(render(input, instance) == masked(input, unmasked, instance), "shared mask selects immutable source and restores complete RGBA");
        }
        for (const auto& dimensions : std::array<std::pair<std::uint32_t,std::uint32_t>,5U>{{{1U,1U},{1U,17U},{19U,1U},{3U,5U},{7U,11U}}}) {
            const auto small = fixture(dimensions.first, dimensions.second);
            for (const S& boundary : {S{"wrap"}, S{"clamp"}, S{"fill"}}) {
                auto instance = op(type); instance.parameters["boundary"] = boundary;
                expect(render(small, instance) == reference(small, instance), "tiny and thin sources agree with independent boundary oracle");
                instance.enabled = false;
                expect(render(small, instance) == small, "disabled structural operator is exact identity");
                instance = op(type);
                if (type == kFaultAddressFracture) instance.parameters["fracture_256"] = U{0};
                else if (type == kFaultBitplaneCoupling) instance.parameters["plane_mask"] = U{0};
                else instance.parameters["loss_256"] = U{0};
                expect(render(small, instance) == small, "neutral parameter is exact identity including alpha");
            }
        }
    }
    auto coupling = op(kFaultBitplaneCoupling);
    coupling.parameters["step_x"] = I{0}; coupling.parameters["step_y"] = I{0}; coupling.parameters["channel_shift"] = U{0};
    for (const S& rule : {S{"replace"}, S{"majority"}}) {
        coupling.parameters["rule"] = rule; expect(render(input, coupling) == input, "self-referential replace and majority are exact neutral cases");
    }
    auto erasure = op(kFaultErasureReconstruction); erasure.parameters["loss_256"] = U{256}; erasure.parameters["retained_bits"] = U{255};
    expect(render(input, erasure) == input, "retaining all eight original bits is exact no-op even at full erasure");
}

void metadata_and_rejection() {
    const auto faults = registry();
    const auto input = fixture(13U, 9U);
    expect(faults.schema_registry().descriptors().size() == 3U, "three additive contracts");
    expect(!make_temporal_corruption_structural_operator("unknown", id), "factory rejects unknown type");
    for (const auto& descriptor : faults.schema_registry().descriptors()) {
        const auto original = op(descriptor.type_id);
        expect(original.instance_id == id && original.type_version == 1U, "factory preserves explicit ID and version");
        expect(descriptor.minimum_topology_mutation_policy == 3U && descriptor.current_version == 1U && descriptor.minimum_supported_version == 1U,
               "new catalogue requires explicit policy three without changing type-v1 contract");
        const auto genome = genome_for(original);
        const auto parsed = parse_genome(serialize_canonical_genome(genome), faults.schema_registry());
        expect(parsed.ok(), "strict canonical new genome parses");
        if (parsed.ok()) expect(*parsed.genome == genome, "strict roundtrip preserves complete genome");
        auto changed = original; changed.type_version = 2U;
        expect(!try_render(input, changed).ok(), "unadmitted future type version rejects");
        changed = original; changed.parameters["unexpected"] = U{1};
        expect(!try_render(input, changed).ok(), "unknown persisted parameter rejects");
        for (const auto& parameter : descriptor.parameters) {
            expect(parameter.mutation.domain != MutationDomain::opaque && parameter.mutation.policy_version == 1U, "typed mutation metadata keeps original per-gene policy");
            changed = original; changed.parameters.erase(parameter.name);
            expect(!try_render(input, changed).ok(), "missing required parameter rejects");
            changed = original;
            if (parameter.kind == ParameterKind::text) changed.parameters[parameter.name] = U{1};
            else changed.parameters[parameter.name] = S{"wrong-kind"};
            expect(!try_render(input, changed).ok(), "wrong persisted parameter kind rejects");
            changed = original;
            if (parameter.kind == ParameterKind::unsigned_integer) {
                changed.parameters[parameter.name] = std::numeric_limits<U>::max();
                expect(!try_render(input, changed).ok(), "UINT64_MAX rejects before dangerous arithmetic");
                for (const U endpoint : {parameter.mutation.unsigned_min, parameter.mutation.unsigned_max}) {
                    changed.parameters[parameter.name] = endpoint;
                    expect(try_render(fixture(3U, 5U), changed).ok(), "declared unsigned endpoint executes safely");
                }
            } else if (parameter.kind == ParameterKind::signed_integer) {
                for (const I extreme : {std::numeric_limits<I>::min(), std::numeric_limits<I>::max()}) {
                    changed.parameters[parameter.name] = extreme; expect(!try_render(input, changed).ok(), "signed arithmetic extreme rejects before addressing");
                }
                for (const I endpoint : {parameter.mutation.signed_min, parameter.mutation.signed_max}) {
                    changed.parameters[parameter.name] = endpoint;
                    expect(try_render(fixture(3U, 5U), changed).ok(), "declared signed endpoint executes safely");
                }
            } else if (parameter.kind == ParameterKind::text) {
                changed.parameters[parameter.name] = S{"invalid-choice"};
                expect(!try_render(input, changed).ok(), "unknown enumeration rejects");
                for (const auto& choice : parameter.mutation.choices) {
                    changed.parameters[parameter.name] = choice; expect(try_render(input, changed).ok(), "each declared enumeration executes");
                }
            }
        }
        const auto execute = faults.find_executor(descriptor.type_id);
        if (!execute) throw std::runtime_error("missing direct executor");
        auto aliased = input; const auto untouched = aliased;
        expect(execute(aliased, aliased, original, seed).has_value(), "direct executor rejects aliased source and destination");
        expect(aliased == untouched, "alias rejection preserves borrowed source");
        const auto sentinel = fixture(2U, 1U);
        for (const U mode : {U{0}, U{1}, U{2}, U{3}}) {
            auto invalid = input; auto output = sentinel;
            if (mode == 0U) invalid.row_stride += 4U;
            else if (mode == 1U) invalid.bytes.pop_back();
            else if (mode == 2U) invalid.width = 0U;
            else invalid.format = static_cast<PixelFormat>(999U);
            expect(execute(invalid, output, original, seed).has_value(), "malformed image layout rejects direct execution");
            expect(output == sentinel, "invalid image rejected before output replacement");
        }
        changed = original; changed.parameters["mask_scale"] = U{0};
        auto output = sentinel;
        expect(execute(input, output, changed, seed).has_value() && output == sentinel, "invalid parameter rejected before output allocation");
        changed = original; changed.type_id = "wrong.type"; output = sentinel;
        expect(execute(input, output, changed, seed).has_value() && output == sentinel, "wrong executor type rejected before output mutation");
    }
}

void independent_default_goldens() {
    // Authored by the separate integer/BigInt JavaScript reference, not copied
    // from C++ output. The reference SHA-256 was checked with "" and "abc".
    const auto input = fixture(17U, 13U);
    expect(source_identity_hex(input) == "a43cd6551fe32ac18a6fa2de4619f516df788a7df89d1122103693afd4465990",
           "default witness source identity stays exact");
    constexpr std::array<std::string_view, 3U> identities{
        "54a75cb4b084597256471d748d37db9dac5b69567e88a11d2d24286c0f40f97a",
        "d73fb60a9f24a0c309795e4d87253bc9f146d14fd8d79e8cbebaa705868f6a03",
        "3bf2350f60d55b4aacbf2625c4e476a980b3bcab4c6ff3aae8298c1e01f71efe"};
    for (std::size_t n = 0U; n < types.size(); ++n)
        expect(source_identity_hex(render(input, op(types[n]))) == identities[n], "new default matches independently authored exact pixel identity");
}

void resource_contract() {
    const auto input = fixture(13U, 9U); const auto faults = registry();
    TemporalCorruptionStructuralCost cost;
    auto instance = op(kFaultAddressFracture); instance.parameters["page_log2"] = U{2}; instance.parameters["levels"] = U{3};
    expect(!estimate_temporal_corruption_structural_cost(input, instance, cost), "page cost preflight accepts");
    expect(cost.output_bytes == 468U && cost.scratch_bytes == 17U && cost.bounded_visits == 368U, "exact hierarchical page-map cost fixture");
    instance = op(kFaultBitplaneCoupling);
    expect(!estimate_temporal_corruption_structural_cost(input, instance, cost), "bitplane cost preflight accepts");
    expect(cost.output_bytes == 468U && cost.scratch_bytes == 0U && cost.bounded_visits == 702U, "exact bitplane sample cost fixture");
    instance = op(kFaultErasureReconstruction);
    instance.parameters["tile_width"] = U{4}; instance.parameters["tile_height"] = U{3};
    expect(!estimate_temporal_corruption_structural_cost(input, instance, cost), "erasure cost preflight accepts");
    expect(cost.output_bytes == 468U && cost.scratch_bytes == 12U && cost.bounded_visits == 852U, "exact erasure map and search cost fixture");
    OperatorWorkspaceEstimate workspace;
    const auto estimator = faults.find_workspace_estimator(kFaultErasureReconstruction);
    expect(estimator != nullptr, "structural scratch participates in pipeline workspace accounting");
    if (estimator) {
        expect(!estimator(input, instance, workspace), "workspace adapter preflight accepts");
        expect(workspace.scratch_bytes == 12U && workspace.transition_bytes == 0U && workspace.private_field_bytes == 0U, "adapter exposes scratch without double counting ordinary output");
    }
    PipelineMemoryEstimate memory;
    expect(!estimate_pipeline_memory(input, genome_for(instance), faults, memory), "pipeline memory estimate accepts bounded fault");
    expect(memory.strict_peak_limit && memory.retained_history_bytes == 0U && memory.peak_bytes >= 3U * input.bytes.size() + 12U,
           "new stateless operator opts into explicit pixel-buffer peak accounting");
    const auto too_large = fixture(2049U, 2048U), sentinel = fixture(1U, 1U);
    for (const auto type : types) {
        const auto execute = faults.find_executor(type);
        if (!execute) throw std::runtime_error("missing resource executor");
        auto output = sentinel; instance = op(type);
        expect(execute(too_large, output, instance, seed).has_value(), "over four Mi-pixel source rejects");
        expect(output == sentinel, "extent ceiling rejects before allocating ordinary output");
    }
    const auto million = fixture(1024U, 1024U);
    instance = op(kFaultErasureReconstruction);
    instance.parameters["tile_width"] = U{1}; instance.parameters["tile_height"] = U{1}; instance.parameters["search_radius"] = U{32};
    auto output = sentinel;
    const auto erasure = faults.find_executor(kFaultErasureReconstruction);
    if (!erasure) throw std::runtime_error("missing erasure executor");
    expect(erasure(million, output, instance, seed).has_value(), "worst-case ray budget rejects before grid and output allocation");
    expect(output == sentinel, "work rejection leaves output intact");
    const auto maximum = fixture(2048U, 2048U);
    instance = op(kFaultBitplaneCoupling); instance.parameters["plane_mask"] = U{255};
    expect(!estimate_temporal_corruption_structural_cost(maximum, instance, cost), "inclusive sixty-four Mi sample boundary admitted");
    expect(cost.bounded_visits == kMaximumCorruptionStructuralVisits, "maximum bitplane cost equals documented inclusive cap");
    auto bounded = op(kFaultAddressFracture);
    expect(!render_pipeline_at_frame(input, genome_for(bounded), faults, kMaximumRenaissanceReplayTicks).ok(), "new stateless vocabulary cannot bypass replay tick ceiling");
}
} // namespace
int main() {
    try {
        hand_vectors(); independent_joint_cases(); masks_and_tiny_sources();
        metadata_and_rejection(); resource_contract(); independent_default_goldens();
    } catch (const std::exception& error) {
        std::cerr << "ERROR: " << error.what() << '\n'; return 2;
    }
    if (failures != 0U) { std::cerr << failures << " failed of " << assertions << " structural checks\n"; return 1; }
    std::cout << assertions << " temporal-corruption structural checks passed\n";
    return 0;
}
