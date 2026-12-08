#include "faultmine/temporal_corruption_temporal.hpp"
#include "faultmine/determinism.hpp"
#include "faultmine/logical_address.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace faultmine::core {
namespace {

class Arguments {
public:
    explicit Arguments(const OperatorInstance& value) : instance(value) {}
    std::uint64_t u(const char* name, const std::uint64_t low, const std::uint64_t high) {
        const auto* value = get<std::uint64_t>(name);
        if (value == nullptr || *value < low || *value > high) {
            fail(std::string{name} + " must be u64 in [" + std::to_string(low) + "," + std::to_string(high) + "]");
            return low;
        }
        return *value;
    }
    std::int64_t i(const char* name, const std::int64_t low, const std::int64_t high) {
        const auto* value = get<std::int64_t>(name);
        if (value == nullptr || *value < low || *value > high) {
            fail(std::string{name} + " must be i64 in [" + std::to_string(low) + "," + std::to_string(high) + "]");
            return low;
        }
        return *value;
    }
    bool boolean(const char* name) {
        const auto* value = get<bool>(name);
        if (value == nullptr) { fail(std::string{name} + " must be bool"); return false; }
        return *value;
    }
    std::string_view text(const char* name, const std::initializer_list<std::string_view> choices) {
        const auto* value = get<std::string>(name);
        if (value == nullptr || std::find(choices.begin(), choices.end(), *value) == choices.end()) {
            fail(std::string{name} + " is not a supported choice");
            return *choices.begin();
        }
        return *value;
    }
    BoundaryPolicy boundary() { return *parse_boundary_policy(text("boundary", {"wrap", "clamp", "fill"})); }
    std::optional<std::string> error;
private:
    const OperatorInstance& instance;
    void fail(std::string value) { if (!error) error = std::move(value); }
    template <typename T> const T* get(const char* name) const {
        const auto found = instance.parameters.find(name);
        return found == instance.parameters.end() ? nullptr : std::get_if<T>(&found->second);
    }
};

struct Mask { std::string_view mode; std::uint64_t threshold{}, scale{}; bool invert{}; };
Mask read_mask(Arguments& args) {
    return {args.text("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}),
        args.u("mask_threshold", 0U, 255U), args.u("mask_scale", 1U, 256U), args.boolean("mask_invert")};
}
std::size_t offset(const ImageBuffer& image, const std::uint64_t x, const std::uint64_t y) noexcept {
    return static_cast<std::size_t>((y * image.width + x) * 4U);
}
std::uint8_t luminance(const ImageBuffer& image, const std::size_t index) noexcept {
    return static_cast<std::uint8_t>((54U * image.bytes[index] + 183U * image.bytes[index + 1U] + 19U * image.bytes[index + 2U] + 128U) / 256U);
}
bool selected(const ImageBuffer& input, const std::uint64_t x, const std::uint64_t y,
    const Mask& mask, const RootSeed seed, const InstanceId id) {
    bool value{};
    if (mask.mode == "all") value = true;
    else if (mask.mode == "left") value = x * 256U < static_cast<std::uint64_t>(input.width) * (mask.threshold + 1U);
    else if (mask.mode == "top") value = y * 256U < static_cast<std::uint64_t>(input.height) * (mask.threshold + 1U);
    else if (mask.mode == "checker") value = ((x / mask.scale + y / mask.scale) % 2U) == 0U;
    else if (mask.mode == "luma") value = luminance(input, offset(input, x, y)) >= mask.threshold;
    else if (mask.mode == "bitplane") value = (luminance(input, offset(input, x, y)) & (1U << (mask.threshold % 8U))) != 0U;
    else if (mask.mode == "noise") {
        const std::array<std::uint64_t, 3U> words{x / mask.scale, y / mask.scale, mask.scale};
        value = (derive_stream_seed(seed, id, "renaissance-spatial-mask-v1", words) & 255U) <= mask.threshold;
    } else if (mask.mode == "ellipse") {
        const auto nx = static_cast<std::int64_t>(((2U * x + 1U) * 256U) / input.width) - 256;
        const auto ny = static_cast<std::int64_t>(((2U * y + 1U) * 256U) / input.height) - 256;
        value = nx * nx + ny * ny <= static_cast<std::int64_t>(mask.threshold * 256U);
    }
    return value != mask.invert;
}
std::uint8_t clamp_byte(const std::int64_t value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, std::int64_t{0}, std::int64_t{255}));
}
std::uint8_t blend(const std::uint8_t a, const std::uint8_t b, const std::uint64_t weight_b) noexcept {
    return static_cast<std::uint8_t>((a * (256U - weight_b) + b * weight_b + 128U) / 256U);
}
std::optional<std::size_t> displaced(const ImageBuffer& input, const std::uint64_t x, const std::uint64_t y,
    const std::int64_t dx, const std::int64_t dy, const BoundaryPolicy policy) {
    const auto sx = resolve_displaced_index(x, dx, input.width, policy);
    const auto sy = resolve_displaced_index(y, dy, input.height, policy);
    if (!sx || !sy) return std::nullopt;
    return offset(input, *sx, *sy);
}
std::optional<std::string> validate_state(const ImageBuffer& input, const OperatorTemporalState* previous) {
    if (const auto invalid = validate_canonical_image(input)) return invalid->message;
    if (input.bytes.size() > kMaximumOperatorHistoryBytes / 2U) return "temporal-corruption output and private field exceed the unchanged 64 MiB per-operator state limit";
    if (previous == nullptr) return std::nullopt;
    if (!previous->history.empty() || !previous->previous_output || !previous->private_field) return "temporal-corruption state requires exactly one previous output and one private field";
    const std::array<const ImageBuffer*, 2U> frames{&*previous->previous_output, previous->private_field.get()};
    for (const auto* image : frames) {
        if (const auto invalid = validate_canonical_image(*image)) return "invalid temporal-corruption state: " + invalid->message;
        if (image->width != input.width || image->height != input.height || image->format != input.format ||
            image->row_stride != input.row_stride || image->bytes.size() != input.bytes.size()) return "temporal-corruption state canvas differs from the current input";
    }
    return std::nullopt;
}
std::optional<std::string> validate_ownership(const ImageBuffer& input, const ImageBuffer& output,
    const OperatorTemporalState* previous, const OperatorTemporalState& next) {
    if (&input == &output) return "temporal-corruption requires distinct immutable input and output buffers";
    if (previous != nullptr && (previous == &next ||
        (previous->previous_output && &*previous->previous_output == &output) || previous->private_field.get() == &output)) {
        return "temporal-corruption requires distinct previous and next state ownership";
    }
    return std::nullopt;
}
void retain(const ImageBuffer& output, ImageBuffer field, OperatorTemporalState& next) {
    next.history.clear();
    next.previous_output = output;
    next.private_field = std::make_shared<const ImageBuffer>(std::move(field));
}
void clear_field_pixel(ImageBuffer& field, const std::size_t index, const std::uint8_t luma) {
    field.bytes[index] = 0U; field.bytes[index + 1U] = 0U; field.bytes[index + 2U] = 0U; field.bytes[index + 3U] = luma;
}

struct Fracture {
    std::uint64_t clock{}, spread{}, threshold{}, decay{}, coupling{}, active{}, refractory{}, trigger{};
    std::string_view seed_mode, direction;
    std::uint64_t seed_x{}, seed_y{}, radius{}, seed_threshold{}, xor_mask{}, recovery{};
    std::int64_t step{};
    BoundaryPolicy boundary{};
    Mask mask;
};
Fracture read_fracture(Arguments& args) {
    Fracture p;
    p.clock = args.u("clock_frames", 1U, 64U); p.spread = args.u("spread_pixels", 1U, 16U);
    p.threshold = args.u("activation_threshold", 1U, 255U); p.decay = args.u("charge_decay", 0U, 255U);
    p.coupling = args.u("coupling", 0U, 255U); p.active = args.u("active_ticks", 1U, 255U);
    p.refractory = args.u("refractory_ticks", 0U, 255U); p.trigger = args.u("trigger_threshold", 0U, 255U);
    p.seed_mode = args.text("seed_mode", {"point", "line", "luma", "noise", "none"});
    p.seed_x = args.u("seed_x_256", 0U, 256U); p.seed_y = args.u("seed_y_256", 0U, 256U);
    p.radius = args.u("seed_radius", 0U, 128U); p.seed_threshold = args.u("seed_threshold", 0U, 255U);
    p.direction = args.text("direction", {"all", "horizontal", "vertical", "right", "down"});
    p.step = args.i("address_step", -128, 128); p.xor_mask = args.u("xor_mask", 0U, 255U);
    p.recovery = args.u("recovery_256", 0U, 256U); p.boundary = args.boundary(); p.mask = read_mask(args);
    return p;
}
bool seed_fracture(const ImageBuffer& input, const std::uint64_t x, const std::uint64_t y,
    const Fracture& p, const RootSeed seed, const InstanceId id) {
    const auto sx = static_cast<std::int64_t>((input.width - 1ULL) * p.seed_x / 256U);
    const auto sy = static_cast<std::int64_t>((input.height - 1ULL) * p.seed_y / 256U);
    const auto dx = static_cast<std::int64_t>(x) - sx, dy = static_cast<std::int64_t>(y) - sy;
    if (p.seed_mode == "point") return dx * dx + dy * dy <= static_cast<std::int64_t>(p.radius * p.radius);
    if (p.seed_mode == "line") return (p.direction == "vertical" || p.direction == "down") ?
        dy >= -static_cast<std::int64_t>(p.radius) && dy <= static_cast<std::int64_t>(p.radius) :
        dx >= -static_cast<std::int64_t>(p.radius) && dx <= static_cast<std::int64_t>(p.radius);
    if (p.seed_mode == "luma") return luminance(input, offset(input, x, y)) >= p.seed_threshold;
    if (p.seed_mode == "noise") {
        const auto scale = p.radius + 1U;
        const std::array<std::uint64_t, 3U> words{x / scale, y / scale, scale};
        return (derive_stream_seed(seed, id, "temporal-corruption-fracture-seed-v1", words) & 255U) >= p.seed_threshold;
    }
    return false;
}
std::optional<std::string> excitable_fracture(const ImageBuffer& input, ImageBuffer& output,
    const OperatorInstance& instance, const RootSeed seed, const std::uint64_t frame,
    const OperatorTemporalState* previous, OperatorTemporalState& next) {
    if (const auto invalid = validate_ownership(input, output, previous, next)) return invalid;
    Arguments args(instance);
    const auto p = read_fracture(args);
    if (args.error) return args.error;
    if (const auto invalid = validate_state(input, previous)) return invalid;
    output = input;
    auto made = make_rgba8_image(input.width, input.height);
    if (!made.ok()) return made.error->message;
    auto field = std::move(*made.image);
    if (previous == nullptr) {
        for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto index = offset(input, x, y);
            field.bytes[index + 3U] = luminance(input, index);
            if (selected(input, x, y, p.mask, seed, instance.instance_id) && seed_fracture(input, x, y, p, seed, instance.instance_id)) field.bytes[index + 1U] = static_cast<std::uint8_t>(p.active);
        }
        retain(output, std::move(field), next);
        return std::nullopt;
    }
    const auto& old = *previous->private_field;
    const auto& memory = *previous->previous_output;
    const bool advance = frame % p.clock == 0U;
    const auto step = static_cast<std::int64_t>(p.spread);
    const std::array<std::int64_t, 4U> nx{step, -step, 0, 0}, ny{0, 0, step, -step};
    for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
        const auto index = offset(input, x, y);
        const auto luma = luminance(input, index);
        if (!selected(input, x, y, p.mask, seed, instance.instance_id)) { clear_field_pixel(field, index, luma); continue; }
        if (old.bytes[index + 1U] != 0U && old.bytes[index + 2U] != 0U) return "excitable-fracture state cannot be active and refractory simultaneously";
        if (!advance) {
            std::copy_n(old.bytes.begin() + static_cast<std::ptrdiff_t>(index), 4U, field.bytes.begin() + static_cast<std::ptrdiff_t>(index));
            std::copy_n(memory.bytes.begin() + static_cast<std::ptrdiff_t>(index), 3U, output.bytes.begin() + static_cast<std::ptrdiff_t>(index));
            continue;
        }
        std::array<std::int64_t, 4U> neighbors{};
        for (std::size_t n = 0U; n < 4U; ++n) {
            const bool enabled = p.direction == "all" || (p.direction == "horizontal" && n < 2U) ||
                (p.direction == "vertical" && n >= 2U) || (p.direction == "right" && n == 0U) || (p.direction == "down" && n == 2U);
            if (!enabled) continue;
            const auto sx = resolve_displaced_index(x, nx[n], input.width, p.boundary), sy = resolve_displaced_index(y, ny[n], input.height, p.boundary);
            if (sx && sy && selected(input, *sx, *sy, p.mask, seed, instance.instance_id)) neighbors[n] = old.bytes[offset(input, *sx, *sy) + 1U] != 0U ? 1 : 0;
        }
        std::uint64_t charge = old.bytes[index], active = old.bytes[index + 1U], refractory = old.bytes[index + 2U];
        if (active != 0U) {
            --active;
            if (active == 0U) refractory = p.refractory;
            charge = 0U;
        } else if (refractory != 0U) { --refractory; charge = 0U; }
        else {
            charge = charge > p.decay ? charge - p.decay : 0U;
            const auto count = neighbors[0] + neighbors[1] + neighbors[2] + neighbors[3];
            const auto difference = luma > old.bytes[index + 3U] ? luma - old.bytes[index + 3U] : old.bytes[index + 3U] - luma;
            const std::uint64_t event = p.trigger != 0U && static_cast<std::uint64_t>(difference) >= p.trigger ? 255U : 0U;
            charge = std::min(std::uint64_t{255U}, charge + static_cast<std::uint64_t>(count) * p.coupling + event);
            if (charge >= p.threshold) { active = p.active; charge = 0U; }
        }
        field.bytes[index] = static_cast<std::uint8_t>(charge); field.bytes[index + 1U] = static_cast<std::uint8_t>(active);
        field.bytes[index + 2U] = static_cast<std::uint8_t>(refractory); field.bytes[index + 3U] = luma;
        if (active != 0U) {
            auto dx = (neighbors[0] - neighbors[1]) * p.step, dy = (neighbors[2] - neighbors[3]) * p.step;
            if (dx == 0 && dy == 0) {
                if (p.direction == "vertical" || p.direction == "down") dy = p.step;
                else dx = p.step;
            }
            const auto sample = displaced(input, x, y, dx, dy, p.boundary);
            for (std::size_t c = 0U; c < 3U; ++c) {
                const auto value = sample ? memory.bytes[*sample + c] : std::uint8_t{0U};
                output.bytes[index + c] = static_cast<std::uint8_t>(static_cast<std::uint64_t>(value) ^ p.xor_mask);
            }
        } else {
            for (std::size_t c = 0U; c < 3U; ++c) output.bytes[index + c] = blend(memory.bytes[index + c], input.bytes[index + c], p.recovery);
        }
    }
    retain(output, std::move(field), next);
    return std::nullopt;
}

struct Memory {
    std::uint64_t clock{}, age_period{}, decay{}, high{}, low{}, damage{}, repair{}, repair_mix{}, coupling{}, trigger{};
    std::uint64_t bit_mask{}, initial{}, variation{}, cell{};
    std::int64_t dx{}, dy{};
    BoundaryPolicy boundary{};
    Mask mask;
};
Memory read_memory(Arguments& args) {
    Memory p;
    p.clock = args.u("clock_frames", 1U, 64U); p.age_period = args.u("age_period", 1U, 255U);
    p.decay = args.u("decay_256", 0U, 256U); p.high = args.u("failure_high", 1U, 255U);
    p.low = args.u("recovery_low", 0U, 254U); p.damage = args.u("damage_rate", 0U, 255U);
    p.repair = args.u("repair_rate", 1U, 255U); p.repair_mix = args.u("repair_mix_256", 1U, 256U);
    p.coupling = args.u("neighbor_coupling", 0U, 255U); p.trigger = args.u("trigger_threshold", 0U, 255U);
    p.dx = args.i("memory_dx", -128, 128); p.dy = args.i("memory_dy", -128, 128);
    p.bit_mask = args.u("bit_mask", 0U, 255U); p.initial = args.u("initial_stress", 0U, 255U);
    p.variation = args.u("initial_variation", 0U, 255U); p.cell = args.u("cell_size", 1U, 256U);
    p.boundary = args.boundary(); p.mask = read_mask(args);
    return p;
}
std::optional<std::string> memory_reconstruction(const ImageBuffer& input, ImageBuffer& output,
    const OperatorInstance& instance, const RootSeed seed, const std::uint64_t frame,
    const OperatorTemporalState* previous, OperatorTemporalState& next) {
    if (const auto invalid = validate_ownership(input, output, previous, next)) return invalid;
    Arguments args(instance);
    const auto p = read_memory(args);
    if (args.error) return args.error;
    if (p.low >= p.high) return "memory-reconstruction requires recovery_low < failure_high for explicit hysteresis";
    if (const auto invalid = validate_state(input, previous)) return invalid;
    output = input;
    auto made = make_rgba8_image(input.width, input.height);
    if (!made.ok()) return made.error->message;
    auto field = std::move(*made.image);
    if (previous == nullptr) {
        for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto index = offset(input, x, y);
            field.bytes[index + 3U] = luminance(input, index);
            if (!selected(input, x, y, p.mask, seed, instance.instance_id)) continue;
            const std::array<std::uint64_t, 3U> words{x / p.cell, y / p.cell, p.cell};
            auto stream = make_named_stream(seed, instance.instance_id, "temporal-corruption-memory-initial-v1", words);
            const auto damage = std::min(std::uint64_t{255U}, p.initial + stream.uniform_below(p.variation + 1U));
            field.bytes[index + 1U] = static_cast<std::uint8_t>(damage); field.bytes[index + 2U] = damage >= p.high ? 1U : 0U;
        }
        retain(output, std::move(field), next);
        return std::nullopt;
    }
    const auto& old = *previous->private_field;
    const auto& memory = *previous->previous_output;
    const bool advance = frame % p.clock == 0U;
    constexpr std::array<std::int64_t, 4U> nx{1, -1, 0, 0}, ny{0, 0, 1, -1};
    for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
        const auto index = offset(input, x, y);
        const auto luma = luminance(input, index);
        if (!selected(input, x, y, p.mask, seed, instance.instance_id)) { clear_field_pixel(field, index, luma); continue; }
        if (old.bytes[index + 2U] > 1U) return "memory-reconstruction recovery latch must be zero or one";
        if (!advance) {
            std::copy_n(old.bytes.begin() + static_cast<std::ptrdiff_t>(index), 4U, field.bytes.begin() + static_cast<std::ptrdiff_t>(index));
            // Protected bitplanes always follow current input, including held
            // clock frames. A zero bit mask is an exact neutral control.
            for (std::size_t c = 0U; c < 3U; ++c) {
                output.bytes[index + c] = static_cast<std::uint8_t>(
                    (static_cast<std::uint64_t>(input.bytes[index + c]) & (255U ^ p.bit_mask)) |
                    (static_cast<std::uint64_t>(memory.bytes[index + c]) & p.bit_mask));
            }
            continue;
        }
        std::int64_t neighbors{};
        for (std::size_t n = 0U; n < 4U; ++n) {
            const auto sx = resolve_displaced_index(x, nx[n], input.width, p.boundary), sy = resolve_displaced_index(y, ny[n], input.height, p.boundary);
            if (sx && sy && selected(input, *sx, *sy, p.mask, seed, instance.instance_id)) neighbors += old.bytes[offset(input, *sx, *sy) + 1U];
        }
        const auto old_damage = static_cast<std::int64_t>(old.bytes[index + 1U]);
        const bool was_repairing = old.bytes[index + 2U] != 0U;
        const auto coupling = ((neighbors / 4 - old_damage) * static_cast<std::int64_t>(p.coupling)) / 256;
        const auto difference = luma > old.bytes[index + 3U] ? luma - old.bytes[index + 3U] : old.bytes[index + 3U] - luma;
        const std::int64_t event = p.trigger != 0U && static_cast<std::uint64_t>(difference) >= p.trigger ? difference : 0;
        const auto damage = clamp_byte(old_damage + coupling + event + (was_repairing ? -static_cast<std::int64_t>(p.repair) : static_cast<std::int64_t>(p.damage)));
        const bool latched = was_repairing ? damage > p.low : damage >= p.high;
        const bool repairing = was_repairing || latched;
        const std::uint64_t age = repairing ? 0U : std::min(std::uint64_t{255U}, static_cast<std::uint64_t>(old.bytes[index]) + 1U);
        field.bytes[index] = static_cast<std::uint8_t>(age); field.bytes[index + 1U] = damage;
        field.bytes[index + 2U] = latched ? 1U : 0U; field.bytes[index + 3U] = luma;
        const auto sample = displaced(input, x, y, p.dx, p.dy, p.boundary);
        const auto lost_bits = std::min(std::uint64_t{7U}, age / p.age_period);
        const auto keep = 255U ^ ((std::uint64_t{1U} << lost_bits) - 1U);
        for (std::size_t c = 0U; c < 3U; ++c) {
            std::uint64_t candidate{};
            if (repairing) candidate = blend(memory.bytes[index + c], input.bytes[index + c], p.repair_mix);
            else {
                const auto value = sample ? memory.bytes[*sample + c] : std::uint8_t{0U};
                candidate = ((static_cast<std::uint64_t>(value) * p.decay + 128U) / 256U) & keep;
            }
            output.bytes[index + c] = static_cast<std::uint8_t>((static_cast<std::uint64_t>(input.bytes[index + c]) & (255U ^ p.bit_mask)) | (candidate & p.bit_mask));
        }
    }
    retain(output, std::move(field), next);
    return std::nullopt;
}

std::optional<std::string> history_estimate(const ImageBuffer& input, const OperatorInstance& instance, std::size_t& bytes) {
    Arguments args(instance);
    if (instance.type_id == kFaultExcitableFracture) static_cast<void>(read_fracture(args));
    else if (instance.type_id == kFaultMemoryReconstruction) {
        const auto p = read_memory(args);
        if (!args.error && p.low >= p.high) return "memory-reconstruction requires recovery_low < failure_high for explicit hysteresis";
    } else return "unknown temporal-corruption type";
    if (args.error) return args.error;
    if (const auto invalid = validate_state(input, nullptr)) return invalid;
    bytes = input.bytes.size() * 2U;
    return std::nullopt;
}
std::optional<std::string> workspace_estimate(const ImageBuffer& input, const OperatorInstance& instance, OperatorWorkspaceEstimate& estimate) {
    std::size_t bytes{};
    if (const auto invalid = history_estimate(input, instance, bytes)) return invalid;
    estimate = {0U, bytes, input.bytes.size()};
    return std::nullopt;
}
ParameterDescriptor u(const char* name, const std::uint64_t low, const std::uint64_t high) {
    MutationMetadata m; m.domain = MutationDomain::unsigned_range; m.unsigned_min = low; m.unsigned_max = high;
    return ParameterDescriptor{name, ParameterKind::unsigned_integer, true, std::move(m)};
}
ParameterDescriptor i(const char* name, const std::int64_t low, const std::int64_t high) {
    MutationMetadata m; m.domain = MutationDomain::signed_range; m.signed_min = low; m.signed_max = high;
    return ParameterDescriptor{name, ParameterKind::signed_integer, true, std::move(m)};
}
ParameterDescriptor text(const char* name, std::vector<std::string> choices) {
    MutationMetadata m; m.domain = MutationDomain::choice; m.choices = std::move(choices);
    return ParameterDescriptor{name, ParameterKind::text, true, std::move(m)};
}
ParameterDescriptor boolean(const char* name) {
    MutationMetadata m; m.domain = MutationDomain::toggle;
    return ParameterDescriptor{name, ParameterKind::boolean, true, std::move(m)};
}
void add(FaultRegistry& registry, const char* type, std::vector<ParameterDescriptor> parameters, const TemporalOperatorExecutor executor) {
    parameters.push_back(text("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}));
    parameters.push_back(u("mask_threshold", 0U, 255U)); parameters.push_back(u("mask_scale", 1U, 256U)); parameters.push_back(boolean("mask_invert"));
    OperatorDescriptor descriptor; descriptor.type_id = type; descriptor.parameters = std::move(parameters); descriptor.minimum_topology_mutation_policy = 3U;
    std::string error;
    if (!registry.register_temporal_operator(std::move(descriptor), executor, &error, true, history_estimate, workspace_estimate)) throw std::runtime_error("cannot register temporal-corruption operator: " + error);
}
}  // namespace

void register_temporal_corruption_temporal(FaultRegistry& registry) {
    add(registry, kFaultExcitableFracture, {
        u("clock_frames", 1U, 64U), u("spread_pixels", 1U, 16U), u("activation_threshold", 1U, 255U), u("charge_decay", 0U, 255U),
        u("coupling", 0U, 255U), u("active_ticks", 1U, 255U), u("refractory_ticks", 0U, 255U), u("trigger_threshold", 0U, 255U),
        text("seed_mode", {"point", "line", "luma", "noise", "none"}), u("seed_x_256", 0U, 256U), u("seed_y_256", 0U, 256U),
        u("seed_radius", 0U, 128U), u("seed_threshold", 0U, 255U), text("direction", {"all", "horizontal", "vertical", "right", "down"}),
        i("address_step", -128, 128), u("xor_mask", 0U, 255U), u("recovery_256", 0U, 256U), text("boundary", {"wrap", "clamp", "fill"})}, excitable_fracture);
    add(registry, kFaultMemoryReconstruction, {
        u("clock_frames", 1U, 64U), u("age_period", 1U, 255U), u("decay_256", 0U, 256U), u("failure_high", 1U, 255U),
        u("recovery_low", 0U, 254U), u("damage_rate", 0U, 255U), u("repair_rate", 1U, 255U), u("repair_mix_256", 1U, 256U),
        u("neighbor_coupling", 0U, 255U), u("trigger_threshold", 0U, 255U), i("memory_dx", -128, 128), i("memory_dy", -128, 128),
        u("bit_mask", 0U, 255U), u("initial_stress", 0U, 255U), u("initial_variation", 0U, 255U), u("cell_size", 1U, 256U),
        text("boundary", {"wrap", "clamp", "fill"})}, memory_reconstruction);
}
std::optional<OperatorInstance> make_temporal_corruption_temporal_operator(const std::string_view type_id, const InstanceId instance_id) {
    OperatorInstance op; op.type_id = type_id; op.instance_id = instance_id;
    using U = std::uint64_t; using I = std::int64_t; using S = std::string;
    if (type_id == kFaultExcitableFracture) op.parameters = {
        {"clock_frames", U{1}}, {"spread_pixels", U{2}}, {"activation_threshold", U{64}}, {"charge_decay", U{16}}, {"coupling", U{96}},
        {"active_ticks", U{4}}, {"refractory_ticks", U{24}}, {"trigger_threshold", U{48}}, {"seed_mode", S{"point"}},
        {"seed_x_256", U{128}}, {"seed_y_256", U{128}}, {"seed_radius", U{4}}, {"seed_threshold", U{192}}, {"direction", S{"all"}},
        {"address_step", I{6}}, {"xor_mask", U{64}}, {"recovery_256", U{32}}, {"boundary", S{"wrap"}}};
    else if (type_id == kFaultMemoryReconstruction) op.parameters = {
        {"clock_frames", U{1}}, {"age_period", U{12}}, {"decay_256", U{252}}, {"failure_high", U{160}}, {"recovery_low", U{24}},
        {"damage_rate", U{3}}, {"repair_rate", U{12}}, {"repair_mix_256", U{96}}, {"neighbor_coupling", U{96}}, {"trigger_threshold", U{48}},
        {"memory_dx", I{1}}, {"memory_dy", I{0}}, {"bit_mask", U{255}}, {"initial_stress", U{0}}, {"initial_variation", U{64}},
        {"cell_size", U{8}}, {"boundary", S{"wrap"}}};
    else return std::nullopt;
    op.parameters.emplace("mask_mode", S{"all"}); op.parameters.emplace("mask_threshold", U{128});
    op.parameters.emplace("mask_scale", U{16}); op.parameters.emplace("mask_invert", false);
    return op;
}
}  // namespace faultmine::core
