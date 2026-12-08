#include "faultmine/temporal_corruption_structural.hpp"
#include "faultmine/logical_address.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace faultmine::core {
namespace {
struct Arguments {
    const OperatorInstance& instance;
    std::optional<std::string> error;
    template <typename T> const T* read(const std::string_view name) {
        const auto at = instance.parameters.find(name);
        const auto* value = at == instance.parameters.end() ? nullptr : std::get_if<T>(&at->second);
        if (!value && !error) error = "missing or incorrectly typed parameter '" + std::string{name} + "'";
        return value;
    }
    std::uint64_t u(const std::string_view name, const std::uint64_t low, const std::uint64_t high) {
        const auto* value = read<std::uint64_t>(name);
        if (!value) return low;
        if ((*value < low || *value > high) && !error)
            error = std::string{name} + " must be in " + std::to_string(low) + ".." + std::to_string(high);
        return *value;
    }
    std::int64_t i(const std::string_view name, const std::int64_t low, const std::int64_t high) {
        const auto* value = read<std::int64_t>(name);
        if (!value) return low;
        if ((*value < low || *value > high) && !error)
            error = std::string{name} + " must be in " + std::to_string(low) + ".." + std::to_string(high);
        return *value;
    }
    bool b(const std::string_view name) { const auto* value = read<bool>(name); return value && *value; }
    std::string_view choice(const std::string_view name, const std::initializer_list<std::string_view> choices) {
        const auto* value = read<std::string>(name);
        if (!value) return {};
        if (std::find(choices.begin(), choices.end(), *value) == choices.end() && !error)
            error = "unsupported " + std::string{name} + " value '" + *value + "'";
        return *value;
    }
};
struct Mask { std::string_view mode; std::uint64_t threshold{}, scale{}; bool invert{}; };
struct Common { BoundaryPolicy boundary{BoundaryPolicy::fill}; Mask mask; };
Common read_common(Arguments& args) {
    const auto boundary = args.choice("boundary", {"wrap", "clamp", "fill"});
    return {parse_boundary_policy(boundary).value_or(BoundaryPolicy::fill),
            {args.choice("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}),
             args.u("mask_threshold", 0U, 255U), args.u("mask_scale", 1U, 256U), args.b("mask_invert")}};
}
struct FieldGate { std::string_view mode; std::uint64_t threshold{}, phase{}; };
FieldGate read_gate(Arguments& args) {
    return {args.choice("gate", {"all", "luma-high", "luma-low", "bitplane"}),
            args.u("threshold", 0U, 255U), args.u("field_phase", 0U, 255U)};
}
struct Fracture {
    std::uint64_t page_log2{}, levels{}, amount{};
    std::string_view axes, routing;
    FieldGate gate; Common common;
};
Fracture read_fracture(Arguments& args) {
    return {args.u("page_log2", 1U, 8U), args.u("levels", 1U, 6U), args.u("fracture_256", 0U, 256U),
            args.choice("axes", {"x", "y", "xy", "alternating"}),
            args.choice("routing", {"swap", "fold-low", "fold-high", "carry-positive", "carry-negative"}),
            read_gate(args), read_common(args)};
}
struct Coupling {
    std::uint64_t plane_mask{}, plane_shift{}, channel_shift{};
    std::int64_t dx{}, dy{};
    std::string_view spacing, rule; Common common;
};
Coupling read_coupling(Arguments& args) {
    return {args.u("plane_mask", 0U, 255U), args.u("plane_shift", 0U, 7U), args.u("channel_shift", 0U, 2U),
            args.i("step_x", -64, 64), args.i("step_y", -64, 64),
            args.choice("spacing", {"linear", "dyadic"}), args.choice("rule", {"replace", "xor", "majority"}), read_common(args)};
}
struct Erasure {
    std::uint64_t width{}, height{}, amount{}, radius{}, retained_bits{};
    std::string_view axes, reconstruction; FieldGate gate; Common common;
};
Erasure read_erasure(Arguments& args) {
    return {args.u("tile_width", 1U, 64U), args.u("tile_height", 1U, 64U), args.u("loss_256", 0U, 256U),
            args.u("search_radius", 1U, 32U), args.u("retained_bits", 0U, 255U),
            args.choice("axes", {"horizontal", "vertical", "cross"}),
            args.choice("reconstruction", {"nearest", "linear", "parity"}), read_gate(args), read_common(args)};
}
std::size_t offset(const ImageBuffer& image, const std::uint64_t x, const std::uint64_t y) noexcept {
    return static_cast<std::size_t>((y * image.width + x) * 4U);
}
std::uint8_t luma(const ImageBuffer& image, const std::size_t p) noexcept {
    return static_cast<std::uint8_t>((54U * image.bytes[p] + 183U * image.bytes[p + 1U] + 19U * image.bytes[p + 2U] + 128U) >> 8U);
}
std::optional<std::size_t> sample(const ImageBuffer& image, const std::int64_t x, const std::int64_t y, const BoundaryPolicy boundary) noexcept {
    const auto sx = resolve_logical_index(x, image.width, boundary), sy = resolve_logical_index(y, image.height, boundary);
    if (!sx || !sy) return std::nullopt;
    return offset(image, *sx, *sy);
}
bool gate_selected(const FieldGate& gate, const std::uint64_t value) noexcept {
    if (gate.mode == "all") return true;
    if (gate.mode == "luma-high") return value >= gate.threshold;
    if (gate.mode == "luma-low") return value <= gate.threshold;
    return (value & (1ULL << (gate.threshold % 8U))) != 0U;
}
// Spatial-mask-v1: immutable stage input determines selection. Unselected
// destinations recover all four input channels after complete reconstruction.
bool mask_selected(const ImageBuffer& image, const std::uint64_t x, const std::uint64_t y,
                   const Mask& mask, const RootSeed seed, const InstanceId id) {
    bool result = false;
    if (mask.mode == "all") result = true;
    else if (mask.mode == "left") result = x * 256U < static_cast<std::uint64_t>(image.width) * (mask.threshold + 1U);
    else if (mask.mode == "top") result = y * 256U < static_cast<std::uint64_t>(image.height) * (mask.threshold + 1U);
    else if (mask.mode == "checker") result = ((x / mask.scale + y / mask.scale) & 1U) == 0U;
    else if (mask.mode == "luma") result = luma(image, offset(image, x, y)) >= mask.threshold;
    else if (mask.mode == "bitplane") result = (luma(image, offset(image, x, y)) & (1U << (mask.threshold % 8U))) != 0U;
    else if (mask.mode == "noise") {
        const std::array<std::uint64_t, 3U> words{x / mask.scale, y / mask.scale, mask.scale};
        result = (derive_stream_seed(seed, id, "renaissance-spatial-mask-v1", words) & 255U) <= mask.threshold;
    } else if (mask.mode == "ellipse") {
        const auto nx = static_cast<std::int64_t>(((2U * x + 1U) * 256U) / image.width) - 256;
        const auto ny = static_cast<std::int64_t>(((2U * y + 1U) * 256U) / image.height) - 256;
        result = nx * nx + ny * ny <= static_cast<std::int64_t>(mask.threshold * 256U);
    }
    return result != mask.invert;
}
void apply_mask(const ImageBuffer& input, ImageBuffer& output, const Mask& mask, const RootSeed seed, const InstanceId id) {
    if (mask.mode == "all" && !mask.invert) return;
    const auto stride = mask.mode == "noise" ? mask.scale : 1U;
    for (std::uint64_t y = 0U; y < input.height; y += stride) for (std::uint64_t x = 0U; x < input.width; x += stride) {
        if (mask_selected(input, x, y, mask, seed, id)) continue;
        const auto span = static_cast<std::size_t>(std::min(stride, static_cast<std::uint64_t>(input.width) - x) * 4U);
        const auto bottom = std::min(y + stride, static_cast<std::uint64_t>(input.height));
        for (auto row = y; row < bottom; ++row) {
            const auto at = offset(input, x, row);
            std::copy_n(input.bytes.data() + at, span, output.bytes.data() + at);
        }
    }
}
std::optional<std::string> image_cost(const ImageBuffer& input, const OperatorInstance& instance, TemporalCorruptionStructuralCost& cost) {
    cost = {};
    if (const auto error = validate_canonical_image(input)) return "invalid corruption source: " + error->message;
    if (instance.type_version != 1U) return "unsupported temporal-corruption structural operator version";
    if (static_cast<std::uint64_t>(input.width) * input.height > kMaximumCorruptionStructuralPixels)
        return "temporal-corruption structural source exceeds the 4 Mi-pixel ceiling; use a smaller source or an explicitly noncanonical proxy";
    cost.output_bytes = input.bytes.size();
    return std::nullopt;
}
std::optional<std::string> finish_cost(const TemporalCorruptionStructuralCost& cost) {
    if (cost.bounded_visits > kMaximumCorruptionStructuralVisits)
        return "temporal-corruption structural work exceeds 64 Mi sample/search visits; reduce image extent, search radius or active directions";
    return std::nullopt;
}
std::optional<std::string> calculate_cost(const ImageBuffer& input, const Fracture& config, TemporalCorruptionStructuralCost& cost) {
    if (config.amount == 0U) return std::nullopt;
    for (std::uint64_t level = 0U; level < config.levels; ++level) {
        const auto side = 1ULL << (config.page_log2 + level);
        cost.scratch_bytes += static_cast<std::size_t>(((input.width + side - 1U) / side) * ((input.height + side - 1U) / side));
    }
    cost.bounded_visits = static_cast<std::uint64_t>(input.width) * input.height * config.levels + cost.scratch_bytes;
    return finish_cost(cost);
}
std::optional<std::string> calculate_cost(const ImageBuffer& input, const Coupling& config, TemporalCorruptionStructuralCost& cost) {
    const auto bits = static_cast<std::uint64_t>(std::popcount(config.plane_mask));
    cost.bounded_visits = static_cast<std::uint64_t>(input.width) * input.height * bits * (config.rule == "majority" ? 2U : 1U);
    return finish_cost(cost);
}
std::optional<std::string> calculate_cost(const ImageBuffer& input, const Erasure& config, TemporalCorruptionStructuralCost& cost) {
    if (config.amount == 0U || config.retained_bits == 255U) return std::nullopt;
    const auto columns = (input.width + config.width - 1U) / config.width, rows = (input.height + config.height - 1U) / config.height;
    const auto pixels = static_cast<std::uint64_t>(input.width) * input.height;
    cost.scratch_bytes = static_cast<std::size_t>(columns * rows);
    cost.bounded_visits = (columns * rows * config.radius + pixels) * (config.axes == "cross" ? 4U : 2U);
    if (config.gate.mode != "all") cost.bounded_visits += pixels;
    return finish_cost(cost);
}
struct PageMap { std::uint64_t side{}, columns{}; std::vector<std::uint8_t> active; };
std::int64_t remap_address(const std::uint64_t coordinate, const std::uint64_t half, const std::string_view routing) noexcept {
    if (routing == "swap") return static_cast<std::int64_t>(coordinate ^ half);
    if (routing == "fold-low") return static_cast<std::int64_t>(coordinate & ~half);
    if (routing == "fold-high") return static_cast<std::int64_t>(coordinate | half);
    if (routing == "carry-positive") return static_cast<std::int64_t>(coordinate + half);
    return static_cast<std::int64_t>(coordinate) - static_cast<std::int64_t>(half);
}
std::optional<std::string> address_fracture(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance, const RootSeed seed) {
    if (&input == &output) return "address-fracture requires distinct immutable input and output buffers";
    if (instance.type_id != kFaultAddressFracture) return "address-fracture executor received the wrong operator type";
    Arguments args{instance, {}}; const auto config = read_fracture(args);
    if (args.error) return args.error;
    TemporalCorruptionStructuralCost cost;
    if (auto error = image_cost(input, instance, cost)) return error;
    if (auto error = calculate_cost(input, config, cost)) return error;
    output = input;
    if (config.amount == 0U) return std::nullopt;
    std::array<PageMap, 6U> maps;
    for (std::uint64_t level = 0U; level < config.levels; ++level) {
        auto& map = maps[static_cast<std::size_t>(level)];
        map.side = 1ULL << (config.page_log2 + level); map.columns = (input.width + map.side - 1U) / map.side;
        const auto rows = (input.height + map.side - 1U) / map.side;
        map.active.resize(static_cast<std::size_t>(map.columns * rows));
        for (std::uint64_t y = 0U; y < rows; ++y) for (std::uint64_t x = 0U; x < map.columns; ++x) {
            const std::array<std::uint64_t, 3U> words{x, y, map.side};
            const auto key = derive_stream_seed(seed, instance.instance_id, "temporal-corruption-address-page-v1", words);
            const auto cx = std::min(x * map.side + map.side / 2U, static_cast<std::uint64_t>(input.width) - 1U);
            const auto cy = std::min(y * map.side + map.side / 2U, static_cast<std::uint64_t>(input.height) - 1U);
            map.active[static_cast<std::size_t>(y * map.columns + x)] = static_cast<std::uint8_t>(
                ((key + config.gate.phase) & 255U) < config.amount && gate_selected(config.gate, luma(input, offset(input, cx, cy))));
        }
    }
    for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
        auto sx = static_cast<std::int64_t>(x), sy = static_cast<std::int64_t>(y);
        bool present = true;
        for (std::uint64_t remaining = config.levels; remaining != 0U; --remaining) {
            const auto level = remaining - 1U;
            const auto rx = resolve_logical_index(sx, input.width, config.common.boundary), ry = resolve_logical_index(sy, input.height, config.common.boundary);
            if (!rx || !ry) { present = false; break; }
            sx = static_cast<std::int64_t>(*rx); sy = static_cast<std::int64_t>(*ry);
            const auto& map = maps[static_cast<std::size_t>(level)];
            if (map.active[static_cast<std::size_t>((*ry / map.side) * map.columns + *rx / map.side)] == 0U) continue;
            const bool affect_x = config.axes == "x" || config.axes == "xy" || (config.axes == "alternating" && level % 2U == 0U);
            const bool affect_y = config.axes == "y" || config.axes == "xy" || (config.axes == "alternating" && level % 2U != 0U);
            if (affect_x) sx = remap_address(*rx, map.side / 2U, config.routing);
            if (affect_y) sy = remap_address(*ry, map.side / 2U, config.routing);
        }
        const auto source = present ? sample(input, sx, sy, config.common.boundary) : std::nullopt;
        const auto destination = offset(input, x, y);
        for (std::size_t c = 0U; c < 4U; ++c) output.bytes[destination + c] = source ? input.bytes[*source + c] : 0U;
    }
    apply_mask(input, output, config.common.mask, seed, instance.instance_id);
    return std::nullopt;
}
std::optional<std::string> bitplane_coupling(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance, const RootSeed seed) {
    if (&input == &output) return "bitplane-coupling requires distinct immutable input and output buffers";
    if (instance.type_id != kFaultBitplaneCoupling) return "bitplane-coupling executor received the wrong operator type";
    Arguments args{instance, {}}; const auto config = read_coupling(args);
    if (args.error) return args.error;
    TemporalCorruptionStructuralCost cost;
    if (auto error = image_cost(input, instance, cost)) return error;
    if (auto error = calculate_cost(input, config, cost)) return error;
    output = input;
    for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
        const auto destination = offset(input, x, y);
        for (std::uint64_t bit = 0U; bit < 8U; ++bit) {
            const auto mask = 1ULL << bit;
            if ((config.plane_mask & mask) == 0U) continue;
            const auto distance = static_cast<std::int64_t>(config.spacing == "dyadic" ? mask : bit + 1U);
            const auto dx = config.dx * distance, dy = config.dy * distance;
            const auto a = sample(input, static_cast<std::int64_t>(x) + dx, static_cast<std::int64_t>(y) + dy, config.common.boundary);
            const auto b = config.rule == "majority" ? sample(input, static_cast<std::int64_t>(x) - dx, static_cast<std::int64_t>(y) - dy, config.common.boundary) : std::nullopt;
            const auto source_bit = (bit + config.plane_shift) % 8U;
            for (std::size_t channel = 0U; channel < 3U; ++channel) {
                const auto source_channel = (channel + static_cast<std::size_t>(config.channel_shift)) % 3U;
                const auto own = (static_cast<std::uint64_t>(input.bytes[destination + channel]) >> bit) & 1U;
                const auto first = a ? (static_cast<std::uint64_t>(input.bytes[*a + source_channel]) >> source_bit) & 1U : 0U;
                const auto second = b ? (static_cast<std::uint64_t>(input.bytes[*b + source_channel]) >> source_bit) & 1U : 0U;
                const auto coupled = config.rule == "replace" ? first : (config.rule == "xor" ? own ^ first : static_cast<std::uint64_t>(own + first + second >= 2U));
                output.bytes[destination + channel] = static_cast<std::uint8_t>((output.bytes[destination + channel] & (255U ^ mask)) | (coupled << bit));
            }
        }
    }
    apply_mask(input, output, config.common.mask, seed, instance.instance_id);
    return std::nullopt;
}
struct Donor { std::uint64_t x{}, y{}, distance{}; bool available{}; };
std::uint64_t interpolated(const std::uint64_t a, const std::uint64_t b, const Donor& left, const Donor& right) noexcept {
    if (!left.available) return b;
    if (!right.available) return a;
    const auto denominator = left.distance + right.distance;
    return (a * right.distance + b * left.distance + denominator / 2U) / denominator;
}
std::optional<std::string> erasure_reconstruction(const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance, const RootSeed seed) {
    if (&input == &output) return "erasure-reconstruction requires distinct immutable input and output buffers";
    if (instance.type_id != kFaultErasureReconstruction) return "erasure-reconstruction executor received the wrong operator type";
    Arguments args{instance, {}}; const auto config = read_erasure(args);
    if (args.error) return args.error;
    TemporalCorruptionStructuralCost cost;
    if (auto error = image_cost(input, instance, cost)) return error;
    if (auto error = calculate_cost(input, config, cost)) return error;
    output = input;
    if (config.amount == 0U || config.retained_bits == 255U) return std::nullopt;
    const auto columns = (input.width + config.width - 1U) / config.width, rows = (input.height + config.height - 1U) / config.height;
    std::vector<std::uint8_t> lost(static_cast<std::size_t>(columns * rows));
    for (std::uint64_t by = 0U; by < rows; ++by) for (std::uint64_t bx = 0U; bx < columns; ++bx) {
        const std::array<std::uint64_t, 4U> words{bx, by, config.width, config.height};
        const auto key = derive_stream_seed(seed, instance.instance_id, "temporal-corruption-erasure-packet-v1", words);
        std::uint64_t sum = 0U, count = 0U;
        if (config.gate.mode != "all") {
            for (auto y = by * config.height; y < std::min((by + 1U) * config.height, static_cast<std::uint64_t>(input.height)); ++y)
                for (auto x = bx * config.width; x < std::min((bx + 1U) * config.width, static_cast<std::uint64_t>(input.width)); ++x) { sum += luma(input, offset(input, x, y)); ++count; }
        }
        const auto mean = count == 0U ? 0U : (sum + count / 2U) / count;
        lost[static_cast<std::size_t>(by * columns + bx)] = static_cast<std::uint8_t>(
            ((key + config.gate.phase) & 255U) < config.amount && gate_selected(config.gate, mean));
    }
    constexpr std::array<std::array<std::int64_t, 2U>, 4U> directions{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
    for (std::uint64_t by = 0U; by < rows; ++by) for (std::uint64_t bx = 0U; bx < columns; ++bx) {
        if (lost[static_cast<std::size_t>(by * columns + bx)] == 0U) continue;
        std::array<Donor, 4U> donors{};
        for (std::size_t direction = 0U; direction < directions.size(); ++direction) {
            if ((config.axes == "horizontal" && direction >= 2U) || (config.axes == "vertical" && direction < 2U)) continue;
            for (std::uint64_t distance = 1U; distance <= config.radius; ++distance) {
                const auto x = resolve_logical_index(static_cast<std::int64_t>(bx) + directions[direction][0U] * static_cast<std::int64_t>(distance), columns, config.common.boundary);
                const auto y = resolve_logical_index(static_cast<std::int64_t>(by) + directions[direction][1U] * static_cast<std::int64_t>(distance), rows, config.common.boundary);
                if (!x || !y || lost[static_cast<std::size_t>(*y * columns + *x)] != 0U) continue;
                donors[direction] = {*x, *y, distance, true}; break;
            }
        }
        std::size_t nearest = 0U;
        for (std::size_t direction = 0U; direction < donors.size(); ++direction)
            if (donors[direction].available && (!donors[nearest].available || donors[direction].distance < donors[nearest].distance)) nearest = direction;
        for (auto y = by * config.height; y < std::min((by + 1U) * config.height, static_cast<std::uint64_t>(input.height)); ++y)
            for (auto x = bx * config.width; x < std::min((bx + 1U) * config.width, static_cast<std::uint64_t>(input.width)); ++x) {
                const auto destination = offset(input, x, y);
                std::array<std::optional<std::size_t>, 4U> samples{};
                for (std::size_t direction = 0U; direction < donors.size(); ++direction) if (donors[direction].available)
                    samples[direction] = sample(input, static_cast<std::int64_t>(donors[direction].x * config.width + x % config.width),
                                                static_cast<std::int64_t>(donors[direction].y * config.height + y % config.height), config.common.boundary);
                for (std::size_t channel = 0U; channel < 3U; ++channel) {
                    std::array<std::uint64_t, 4U> values{};
                    for (std::size_t direction = 0U; direction < donors.size(); ++direction) if (samples[direction]) values[direction] = input.bytes[*samples[direction] + channel];
                    std::uint64_t recovered = 0U;
                    if (config.reconstruction == "nearest") recovered = values[nearest];
                    else if (config.reconstruction == "parity") recovered = values[0U] ^ values[1U] ^ values[2U] ^ values[3U];
                    else {
                        const bool horizontal = donors[0U].available || donors[1U].available, vertical = donors[2U].available || donors[3U].available;
                        const auto h = interpolated(values[0U], values[1U], donors[0U], donors[1U]);
                        const auto v = interpolated(values[2U], values[3U], donors[2U], donors[3U]);
                        recovered = horizontal && vertical ? (h + v + 1U) / 2U : (horizontal ? h : v);
                    }
                    output.bytes[destination + channel] = static_cast<std::uint8_t>(
                        (input.bytes[destination + channel] & config.retained_bits) | (recovered & (255U ^ config.retained_bits)));
                }
            }
    }
    apply_mask(input, output, config.common.mask, seed, instance.instance_id);
    return std::nullopt;
}
ParameterDescriptor ranged_u(const char* name, const std::uint64_t low, const std::uint64_t high) {
    MutationMetadata metadata; metadata.domain = MutationDomain::unsigned_range; metadata.unsigned_min = low; metadata.unsigned_max = high;
    return {name, ParameterKind::unsigned_integer, true, std::move(metadata)};
}
ParameterDescriptor ranged_i(const char* name, const std::int64_t low, const std::int64_t high) {
    MutationMetadata metadata; metadata.domain = MutationDomain::signed_range; metadata.signed_min = low; metadata.signed_max = high;
    return {name, ParameterKind::signed_integer, true, std::move(metadata)};
}
ParameterDescriptor choice(const char* name, std::vector<std::string> values) {
    MutationMetadata metadata; metadata.domain = MutationDomain::choice; metadata.choices = std::move(values);
    return {name, ParameterKind::text, true, std::move(metadata)};
}
ParameterDescriptor toggle(const char* name) {
    MutationMetadata metadata; metadata.domain = MutationDomain::toggle;
    return {name, ParameterKind::boolean, true, std::move(metadata)};
}
void add_gate(std::vector<ParameterDescriptor>& parameters) {
    parameters.push_back(choice("gate", {"all", "luma-high", "luma-low", "bitplane"}));
    parameters.push_back(ranged_u("threshold", 0U, 255U)); parameters.push_back(ranged_u("field_phase", 0U, 255U));
}
std::optional<std::string> workspace_estimate(const ImageBuffer& input, const OperatorInstance& instance, OperatorWorkspaceEstimate& estimate) {
    estimate = {};
    TemporalCorruptionStructuralCost cost;
    if (auto error = estimate_temporal_corruption_structural_cost(input, instance, cost)) return error;
    estimate.scratch_bytes = cost.scratch_bytes;
    return std::nullopt;
}
void register_masked(FaultRegistry& registry, const char* type, std::vector<ParameterDescriptor> parameters, const OperatorExecutor executor) {
    parameters.push_back(choice("boundary", {"wrap", "clamp", "fill"}));
    parameters.push_back(choice("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}));
    parameters.push_back(ranged_u("mask_threshold", 0U, 255U)); parameters.push_back(ranged_u("mask_scale", 1U, 256U)); parameters.push_back(toggle("mask_invert"));
    OperatorDescriptor descriptor{type, 1U, 1U, std::move(parameters)}; descriptor.minimum_topology_mutation_policy = 3U;
    std::string error;
    if (!registry.register_operator(std::move(descriptor), executor, &error, workspace_estimate)) throw std::runtime_error("failed to register temporal-corruption structural fault: " + error);
}
}  // namespace

std::optional<std::string> estimate_temporal_corruption_structural_cost(const ImageBuffer& input, const OperatorInstance& instance, TemporalCorruptionStructuralCost& cost) {
    if (auto error = image_cost(input, instance, cost)) return error;
    Arguments args{instance, {}};
    if (instance.type_id == kFaultAddressFracture) { const auto config = read_fracture(args); return args.error ? args.error : calculate_cost(input, config, cost); }
    if (instance.type_id == kFaultBitplaneCoupling) { const auto config = read_coupling(args); return args.error ? args.error : calculate_cost(input, config, cost); }
    if (instance.type_id == kFaultErasureReconstruction) { const auto config = read_erasure(args); return args.error ? args.error : calculate_cost(input, config, cost); }
    return "unknown temporal-corruption structural operator";
}
void register_temporal_corruption_structural(FaultRegistry& registry) {
    std::vector<ParameterDescriptor> fracture{
        ranged_u("page_log2", 1U, 8U), ranged_u("levels", 1U, 6U), ranged_u("fracture_256", 0U, 256U),
        choice("axes", {"x", "y", "xy", "alternating"}), choice("routing", {"swap", "fold-low", "fold-high", "carry-positive", "carry-negative"})};
    add_gate(fracture); register_masked(registry, kFaultAddressFracture, std::move(fracture), address_fracture);
    register_masked(registry, kFaultBitplaneCoupling, {
        ranged_u("plane_mask", 0U, 255U), ranged_i("step_x", -64, 64), ranged_i("step_y", -64, 64), ranged_u("plane_shift", 0U, 7U), ranged_u("channel_shift", 0U, 2U),
        choice("spacing", {"linear", "dyadic"}), choice("rule", {"replace", "xor", "majority"})}, bitplane_coupling);
    std::vector<ParameterDescriptor> erasure{
        ranged_u("tile_width", 1U, 64U), ranged_u("tile_height", 1U, 64U), ranged_u("loss_256", 0U, 256U), ranged_u("search_radius", 1U, 32U), ranged_u("retained_bits", 0U, 255U),
        choice("axes", {"horizontal", "vertical", "cross"}), choice("reconstruction", {"nearest", "linear", "parity"})};
    add_gate(erasure); register_masked(registry, kFaultErasureReconstruction, std::move(erasure), erasure_reconstruction);
}
std::optional<OperatorInstance> make_temporal_corruption_structural_operator(const std::string_view type_id, const InstanceId instance_id) {
    OperatorInstance instance; instance.instance_id = instance_id; instance.type_id = std::string{type_id};
    instance.parameters = {{"mask_mode", std::string{"all"}}, {"mask_threshold", std::uint64_t{127U}}, {"mask_scale", std::uint64_t{16U}}, {"mask_invert", false}, {"boundary", std::string{"wrap"}}};
    const auto add = [&](const std::initializer_list<std::pair<const char*, ParameterValue>> values) { for (const auto& value : values) instance.parameters.emplace(value.first, value.second); };
    using U = std::uint64_t; using I = std::int64_t; using S = std::string;
    if (type_id == kFaultAddressFracture) {
        add({{"page_log2", U{3}}, {"levels", U{4}}, {"fracture_256", U{160}}, {"axes", S{"alternating"}}, {"routing", S{"fold-low"}}, {"gate", S{"all"}}, {"threshold", U{128}}, {"field_phase", U{0}}});
    } else if (type_id == kFaultBitplaneCoupling) {
        add({{"plane_mask", U{224}}, {"step_x", I{1}}, {"step_y", I{-1}}, {"plane_shift", U{0}}, {"channel_shift", U{1}}, {"spacing", S{"dyadic"}}, {"rule", S{"majority"}}});
    } else if (type_id == kFaultErasureReconstruction) {
        add({{"tile_width", U{16}}, {"tile_height", U{8}}, {"loss_256", U{144}}, {"search_radius", U{8}}, {"retained_bits", U{15}}, {"axes", S{"cross"}}, {"reconstruction", S{"linear"}}, {"gate", S{"all"}}, {"threshold", U{128}}, {"field_phase", U{0}}});
    } else return std::nullopt;
    return instance;
}
}  // namespace faultmine::core
