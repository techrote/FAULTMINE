#include "faultmine/renaissance_temporal.hpp"

#include "faultmine/determinism.hpp"
#include "faultmine/logical_address.hpp"
#include "faultmine/temporal.hpp"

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

class Parameters {
public:
    explicit Parameters(const OperatorInstance& instance) : instance_(instance) {}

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
    std::string_view text(const char* name, const std::initializer_list<std::string_view> choices) {
        const auto* value = get<std::string>(name);
        if (value == nullptr || std::find(choices.begin(), choices.end(), *value) == choices.end()) {
            fail(std::string{name} + " is not a supported choice");
            return *choices.begin();
        }
        return *value;
    }
    BoundaryPolicy boundary() {
        const auto value = text("boundary", {"wrap", "clamp", "fill"});
        return *parse_boundary_policy(value);
    }
    std::optional<std::string> error;

private:
    const OperatorInstance& instance_;
    void fail(std::string message) { if (!error.has_value()) error = std::move(message); }
    template <typename T> const T* get(const char* name) const {
        const auto found = instance_.parameters.find(name);
        return found == instance_.parameters.end() ? nullptr : std::get_if<T>(&found->second);
    }
};

std::optional<std::string> check_history(
    const ImageBuffer& input,
    const OperatorTemporalState* previous,
    const std::size_t depth) {
    if (const auto error = validate_canonical_image(input); error.has_value()) return error->message;
    if (depth > kMaximumTemporalHistoryFrames ||
        (depth > 0U && input.bytes.size() > kMaximumOperatorHistoryBytes / depth)) {
        return "requested temporal history exceeds 8 frames or 64 MiB; reduce history depth or source dimensions";
    }
    if (previous == nullptr) return std::nullopt;
    if (previous->history.size() > depth) return "previous temporal history exceeds this operator's declared depth";
    for (const auto& frame : previous->history) {
        if (!frame || frame->width != input.width || frame->height != input.height ||
            frame->format != input.format || frame->row_stride != input.row_stride || frame->bytes.size() != input.bytes.size()) {
            return "previous temporal history does not match canonical input dimensions";
        }
    }
    return std::nullopt;
}

const ImageBuffer& delayed(
    const ImageBuffer& input,
    const OperatorTemporalState* previous,
    const std::size_t lag) {
    if (lag == 0U || previous == nullptr || previous->history.empty()) return input;
    return *previous->history[std::min(lag, previous->history.size()) - 1U];
}

void retain(
    const ImageBuffer& frame,
    const OperatorTemporalState* previous,
    const std::size_t depth,
    OperatorTemporalState& next) {
    next.previous_output.reset();
    next.history.clear();
    if (depth == 0U) return;
    next.history.reserve(depth);
    next.history.push_back(std::make_shared<const ImageBuffer>(frame));
    if (previous != nullptr) {
        const auto count = std::min(depth - 1U, previous->history.size());
        next.history.insert(next.history.end(), previous->history.begin(), previous->history.begin() + static_cast<std::ptrdiff_t>(count));
    }
}

std::size_t offset(const ImageBuffer& image, const std::uint64_t x, const std::uint64_t y) {
    return static_cast<std::size_t>((y * image.width + x) * 4U);
}

std::optional<std::size_t> displaced_offset(
    const ImageBuffer& image, const std::uint64_t x, const std::uint64_t y,
    const std::int64_t dx, const std::int64_t dy, const BoundaryPolicy boundary) {
    const auto sx = resolve_displaced_index(x, dx, image.width, boundary);
    const auto sy = resolve_displaced_index(y, dy, image.height, boundary);
    if (!sx.has_value() || !sy.has_value()) return std::nullopt;
    return offset(image, *sx, *sy);
}

std::uint8_t mix(const std::uint8_t current, const std::uint8_t previous, const std::uint64_t weight) {
    return static_cast<std::uint8_t>((current * (256U - weight) + previous * weight + 128U) / 256U);
}

std::uint8_t clamp_byte(const std::int64_t value) {
    return static_cast<std::uint8_t>(std::clamp(value, std::int64_t{0}, std::int64_t{255}));
}

std::int64_t luma(const ImageBuffer& image, const std::size_t index) {
    return (54LL * image.bytes[index] + 183LL * image.bytes[index + 1U] + 19LL * image.bytes[index + 2U] + 128LL) / 256LL;
}

std::optional<std::string> channel_time(
    const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance,
    RootSeed, std::uint64_t, const OperatorTemporalState* previous, OperatorTemporalState& next) {
    Parameters p(instance);
    const std::array<std::size_t, 4> lag{
        static_cast<std::size_t>(p.u("r_delay", 0U, 8U)), static_cast<std::size_t>(p.u("g_delay", 0U, 8U)),
        static_cast<std::size_t>(p.u("b_delay", 0U, 8U)), static_cast<std::size_t>(p.u("a_delay", 0U, 8U))};
    if (p.error) return p.error;
    const auto depth = *std::max_element(lag.begin(), lag.end());
    if (auto error = check_history(input, previous, depth); error) return error;
    output = input;
    for (std::size_t channel = 0U; channel < 4U; ++channel) {
        const auto& source = delayed(input, previous, lag[channel]);
        for (std::size_t i = channel; i < output.bytes.size(); i += 4U) output.bytes[i] = source.bytes[i];
    }
    retain(input, previous, depth, next);
    return std::nullopt;
}

std::optional<std::string> history_combine(
    const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance,
    RootSeed, std::uint64_t, const OperatorTemporalState* previous, OperatorTemporalState& next) {
    Parameters p(instance);
    const auto taps = static_cast<std::size_t>(p.u("taps", 1U, 8U));
    const auto mode = p.text("mode", {"min", "max", "median", "xor", "bitplanes"});
    const auto channels = p.text("channels", {"r", "g", "b", "a", "rgb", "rgba"});
    const auto weight = p.u("mix_256", 0U, 256U);
    if (p.error) return p.error;
    if (auto error = check_history(input, previous, taps - 1U); error) return error;
    output = input;
    const std::size_t count = std::min(taps, 1U + (previous == nullptr ? 0U : previous->history.size()));
    constexpr std::string_view names = "rgba";
    for (std::size_t i = 0U; i < output.bytes.size(); ++i) {
        if (channels.find(names[i % 4U]) == std::string_view::npos) continue;
        std::array<std::uint8_t, 8> values{};
        for (std::size_t tap = 0U; tap < count; ++tap) values[tap] = delayed(input, previous, tap).bytes[i];
        std::uint8_t value = values[0];
        if (mode == "min") value = *std::min_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
        else if (mode == "max") value = *std::max_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
        else if (mode == "median") {
            // At most eight values: explicit insertion sort has small fixed
            // work and avoids library small-range vectorization warnings.
            for (std::size_t j = 1U; j < count; ++j) {
                const auto item = values[j];
                std::size_t k = j;
                while (k > 0U && values[k - 1U] > item) { values[k] = values[k - 1U]; --k; }
                values[k] = item;
            }
            value = values[(count - 1U) / 2U];
        } else if (mode == "xor") {
            for (std::size_t j = 1U; j < count; ++j) value ^= values[j];
        } else {
            value = 0U;
            for (std::size_t bit = 0U; bit < 8U; ++bit) {
                value = static_cast<std::uint8_t>(value | (values[bit % count] & (1U << bit)));
            }
        }
        output.bytes[i] = mix(input.bytes[i], value, weight);
    }
    retain(input, previous, taps - 1U, next);
    return std::nullopt;
}

std::optional<std::string> codec_prediction(
    const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance,
    const RootSeed seed, const std::uint64_t frame, const OperatorTemporalState* previous, OperatorTemporalState& next) {
    Parameters p(instance);
    const auto block = p.u("block_size", 1U, 128U);
    const auto lag = static_cast<std::size_t>(p.u("delay", 1U, 8U));
    const auto radius = p.u("vector_radius", 0U, 64U);
    const auto refresh = p.u("refresh_period", 1U, 256U);
    const auto failure = p.u("failure_256", 0U, 256U);
    const auto residual = p.u("residual_256", 0U, 512U);
    const auto quantizer = static_cast<std::int64_t>(p.u("quantizer", 1U, 128U));
    const auto mode = p.text("mode", {"residual", "hold", "luma-only"});
    const auto boundary = p.boundary();
    if (p.error) return p.error;
    if (auto error = check_history(input, previous, lag); error) return error;
    output = input;
    if (frame != 0U && frame % refresh != 0U && previous != nullptr && !previous->history.empty()) {
        const auto& reference = delayed(input, previous, lag);
        for (std::uint64_t by = 0U; by < input.height; by += block) {
            for (std::uint64_t bx = 0U; bx < input.width; bx += block) {
                const std::array<std::uint64_t, 3> words{bx / block, by / block, frame};
                auto stream = make_named_stream(seed, instance.instance_id, "renaissance-codec-block-v1", words);
                if (stream.uniform_below(256U) >= failure) continue;
                const auto dx = static_cast<std::int64_t>(stream.uniform_below(radius * 2U + 1U)) - static_cast<std::int64_t>(radius);
                const auto dy = static_cast<std::int64_t>(stream.uniform_below(radius * 2U + 1U)) - static_cast<std::int64_t>(radius);
                for (std::uint64_t y = by; y < std::min(by + block, static_cast<std::uint64_t>(input.height)); ++y) {
                    for (std::uint64_t x = bx; x < std::min(bx + block, static_cast<std::uint64_t>(input.width)); ++x) {
                        const auto dest = offset(input, x, y);
                        const auto wrong = displaced_offset(reference, x, y, dx, dy, boundary);
                        const auto lumadelta = luma(input, dest) - luma(reference, dest);
                        for (std::size_t c = 0U; c < 3U; ++c) {
                            const std::int64_t predictor = wrong ? reference.bytes[*wrong + c] : 0;
                            std::int64_t delta = mode == "luma-only" ? lumadelta :
                                static_cast<std::int64_t>(input.bytes[dest + c]) - reference.bytes[dest + c];
                            delta = (delta / quantizer) * quantizer; // signed division truncates toward zero
                            if (mode == "hold") delta = 0;
                            output.bytes[dest + c] = clamp_byte(predictor + (delta * static_cast<std::int64_t>(residual)) / 256);
                        }
                    }
                }
            }
        }
    }
    retain(output, previous, lag, next);
    return std::nullopt;
}

std::optional<std::string> raster_sync(
    const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance,
    const RootSeed seed, const std::uint64_t frame, const OperatorTemporalState* previous, OperatorTemporalState& next) {
    Parameters p(instance);
    const auto period = p.u("period_frames", 1U, 256U);
    const auto hsync = static_cast<std::int64_t>(p.u("hsync_pixels", 0U, 4096U));
    const auto pitch = p.i("line_pitch_delta", -4096, 4096);
    const auto roll = p.i("roll_pixels", -256, 256);
    const auto field_offset = p.i("field_offset", -4096, 4096);
    const auto mode = p.text("field_mode", {"progressive", "weave", "bob"});
    const auto boundary = p.boundary();
    if (p.error) return p.error;
    const std::size_t depth = mode == "weave" ? 1U : 0U;
    if (auto error = check_history(input, previous, depth); error) return error;
    output = input;
    const auto pixels = input.bytes.size() / 4U;
    const auto parity = frame % 2U;
    const auto roll_offset = roll * static_cast<std::int64_t>(frame % input.height);
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        std::int64_t shift{};
        if (auto error = evaluate_temporal_modulator("triangle", frame, period, y % period, hsync,
                seed, instance.instance_id, "renaissance-raster-sync-v1", shift); error) return error;
        const std::uint64_t field_y = mode == "bob" ? (y / 2U) * 2U + parity : y;
        const auto sy = resolve_displaced_index(field_y, roll_offset, input.height, boundary);
        const bool old_field = mode == "weave" && y % 2U != parity;
        const auto& source = delayed(input, previous, old_field ? 1U : 0U);
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto dest = offset(input, x, y);
            std::optional<std::uint64_t> address;
            if (sy) {
                const auto logical = static_cast<std::int64_t>(*sy) * (static_cast<std::int64_t>(input.width) + pitch) +
                    static_cast<std::int64_t>(x) - shift - (y % 2U == 1U ? field_offset : 0);
                address = resolve_logical_index(logical, pixels, boundary);
            }
            for (std::size_t c = 0U; c < 4U; ++c) output.bytes[dest + c] = address ? source.bytes[static_cast<std::size_t>(*address) * 4U + c] : 0U;
        }
    }
    retain(input, previous, depth, next);
    return std::nullopt;
}

struct Vector { std::int64_t x{}; std::int64_t y{}; };

Vector lattice_vector(const RootSeed seed, const InstanceId id, const std::uint64_t x,
    const std::uint64_t y, const std::uint64_t bucket, const std::uint64_t amplitude) {
    const std::array<std::uint64_t, 3> words{x, y, bucket};
    auto stream = make_named_stream(seed, id, "renaissance-motion-lattice-v1", words);
    return Vector{
        static_cast<std::int64_t>(stream.uniform_below(amplitude * 2U + 1U)) - static_cast<std::int64_t>(amplitude),
        static_cast<std::int64_t>(stream.uniform_below(amplitude * 2U + 1U)) - static_cast<std::int64_t>(amplitude)};
}

std::optional<std::string> motion_lattice(
    const ImageBuffer& input, ImageBuffer& output, const OperatorInstance& instance,
    const RootSeed seed, const std::uint64_t frame, const OperatorTemporalState* previous, OperatorTemporalState& next) {
    Parameters p(instance);
    const auto cell = p.u("cell_size", 4U, 256U);
    const auto amplitude = p.u("amplitude_pixels", 0U, 128U);
    const auto period = p.u("period_frames", 1U, 256U);
    const auto lag = static_cast<std::size_t>(p.u("history_delay", 0U, 8U));
    const auto weight = p.u("mix_256", 0U, 256U);
    const auto decay = p.u("decay_256", 0U, 256U);
    const auto boundary = p.boundary();
    if (p.error) return p.error;
    if (auto error = check_history(input, previous, lag); error) return error;
    const auto nx = static_cast<std::uint64_t>(input.width) / cell + 2U;
    const auto ny = static_cast<std::uint64_t>(input.height) / cell + 2U;
    constexpr std::uint64_t maximum_nodes = 1024U * 1024U;
    if (nx > maximum_nodes / ny) return "motion lattice exceeds 1048576 control nodes; increase cell_size or reduce source dimensions";
    std::vector<Vector> field(static_cast<std::size_t>(nx * ny));
    const auto phase = static_cast<std::int64_t>(frame % period);
    const auto denominator = static_cast<std::int64_t>(period);
    const auto bucket = frame / period;
    for (std::uint64_t y = 0U; y < ny; ++y) {
        for (std::uint64_t x = 0U; x < nx; ++x) {
            const auto a = lattice_vector(seed, instance.instance_id, x, y, bucket, amplitude);
            const auto b = lattice_vector(seed, instance.instance_id, x, y, bucket + 1U, amplitude);
            field[static_cast<std::size_t>(y * nx + x)] = Vector{
                (a.x * (denominator - phase) + b.x * phase) / denominator,
                (a.y * (denominator - phase) + b.y * phase) / denominator};
        }
    }
    output = input;
    const auto& source = delayed(input, previous, lag);
    const auto size = static_cast<std::int64_t>(cell);
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto node = static_cast<std::size_t>((y / cell) * nx + x / cell);
            const auto fx = static_cast<std::int64_t>(x % cell);
            const auto fy = static_cast<std::int64_t>(y % cell);
            const auto a = field[node]; const auto b = field[node + 1U];
            const auto c = field[node + static_cast<std::size_t>(nx)];
            const auto d = field[node + static_cast<std::size_t>(nx) + 1U];
            const auto blend = [&](const std::int64_t av, const std::int64_t bv, const std::int64_t cv, const std::int64_t dv) {
                return (av * (size - fx) * (size - fy) + bv * fx * (size - fy) + cv * (size - fx) * fy + dv * fx * fy) / (size * size);
            };
            const auto sample = displaced_offset(source, x, y, blend(a.x, b.x, c.x, d.x), blend(a.y, b.y, c.y, d.y), boundary);
            const auto dest = offset(input, x, y);
            for (std::size_t ch = 0U; ch < 3U; ++ch) {
                const auto value = static_cast<std::uint8_t>(sample ? (source.bytes[*sample + ch] * decay + 128U) / 256U : 0U);
                output.bytes[dest + ch] = mix(input.bytes[dest + ch], value, weight);
            }
        }
    }
    retain(output, previous, lag, next);
    return std::nullopt;
}

ParameterDescriptor u(const char* name, const std::uint64_t low, const std::uint64_t high) {
    MutationMetadata m;
    m.domain = MutationDomain::unsigned_range; m.unsigned_min = low; m.unsigned_max = high;
    return ParameterDescriptor{name, ParameterKind::unsigned_integer, true, std::move(m)};
}
ParameterDescriptor i(const char* name, const std::int64_t low, const std::int64_t high) {
    MutationMetadata m;
    m.domain = MutationDomain::signed_range; m.signed_min = low; m.signed_max = high;
    return ParameterDescriptor{name, ParameterKind::signed_integer, true, std::move(m)};
}
ParameterDescriptor text(const char* name, std::vector<std::string> choices) {
    MutationMetadata m; m.domain = MutationDomain::choice; m.choices = std::move(choices);
    return ParameterDescriptor{name, ParameterKind::text, true, std::move(m)};
}
std::optional<std::string> estimate_history(const ImageBuffer& input, const OperatorInstance& op, std::size_t& bytes) {
    Parameters p(op);
    std::uint64_t depth = 0U;
    if (op.type_id == kFaultChannelTime) {
        depth = std::max({p.u("r_delay", 0U, 8U), p.u("g_delay", 0U, 8U), p.u("b_delay", 0U, 8U), p.u("a_delay", 0U, 8U)});
    } else if (op.type_id == kFaultHistoryCombine) depth = p.u("taps", 1U, 8U) - 1U;
    else if (op.type_id == kFaultCodecPrediction) depth = p.u("delay", 1U, 8U);
    else if (op.type_id == kFaultRasterSync) depth = p.text("field_mode", {"progressive", "weave", "bob"}) == "weave" ? 1U : 0U;
    else if (op.type_id == kFaultMotionLattice) depth = p.u("history_delay", 0U, 8U);
    if (p.error) return p.error;
    if (auto error = check_history(input, nullptr, static_cast<std::size_t>(depth)); error) return error;
    bytes = input.bytes.size() * static_cast<std::size_t>(depth);
    return std::nullopt;
}
void add(FaultRegistry& registry, const char* type, std::vector<ParameterDescriptor> parameters, const TemporalOperatorExecutor executor) {
    OperatorDescriptor descriptor;
    descriptor.type_id = type;
    descriptor.parameters = std::move(parameters);
    descriptor.minimum_topology_mutation_policy = 2U;
    std::string error;
    if (!registry.register_temporal_operator(std::move(descriptor), executor, &error, true, estimate_history)) {
        throw std::runtime_error("cannot register renaissance temporal operator: " + error);
    }
}

}  // namespace

void register_renaissance_temporal(FaultRegistry& registry) {
    add(registry, kFaultChannelTime, {u("r_delay", 0U, 8U), u("g_delay", 0U, 8U), u("b_delay", 0U, 8U), u("a_delay", 0U, 8U)}, channel_time);
    add(registry, kFaultHistoryCombine, {u("taps", 1U, 8U), text("mode", {"min", "max", "median", "xor", "bitplanes"}),
        text("channels", {"r", "g", "b", "a", "rgb", "rgba"}), u("mix_256", 0U, 256U)}, history_combine);
    add(registry, kFaultCodecPrediction, {u("block_size", 1U, 128U), u("delay", 1U, 8U), u("vector_radius", 0U, 64U),
        u("refresh_period", 1U, 256U), u("failure_256", 0U, 256U), u("residual_256", 0U, 512U), u("quantizer", 1U, 128U),
        text("mode", {"residual", "hold", "luma-only"}), text("boundary", {"wrap", "clamp", "fill"})}, codec_prediction);
    add(registry, kFaultRasterSync, {u("period_frames", 1U, 256U), u("hsync_pixels", 0U, 4096U),
        i("line_pitch_delta", -4096, 4096), i("roll_pixels", -256, 256), i("field_offset", -4096, 4096),
        text("field_mode", {"progressive", "weave", "bob"}), text("boundary", {"wrap", "clamp", "fill"})}, raster_sync);
    add(registry, kFaultMotionLattice, {u("cell_size", 4U, 256U), u("amplitude_pixels", 0U, 128U), u("period_frames", 1U, 256U),
        u("history_delay", 0U, 8U), u("mix_256", 0U, 256U), u("decay_256", 0U, 256U), text("boundary", {"wrap", "clamp", "fill"})}, motion_lattice);
}

std::optional<OperatorInstance> make_renaissance_temporal_operator(const std::string_view type_id, const InstanceId instance_id) {
    OperatorInstance op;
    op.type_id = type_id;
    op.instance_id = instance_id;
    using U = std::uint64_t;
    using I = std::int64_t;
    using S = std::string;
    if (type_id == kFaultChannelTime) op.parameters = {{"r_delay", U{0}}, {"g_delay", U{2}}, {"b_delay", U{5}}, {"a_delay", U{0}}};
    else if (type_id == kFaultHistoryCombine) op.parameters = {{"taps", U{5}}, {"mode", S{"bitplanes"}}, {"channels", S{"rgb"}}, {"mix_256", U{224}}};
    else if (type_id == kFaultCodecPrediction) op.parameters = {{"block_size", U{16}}, {"delay", U{2}}, {"vector_radius", U{12}},
        {"refresh_period", U{24}}, {"failure_256", U{224}}, {"residual_256", U{96}}, {"quantizer", U{12}}, {"mode", S{"residual"}}, {"boundary", S{"wrap"}}};
    else if (type_id == kFaultRasterSync) op.parameters = {{"period_frames", U{24}}, {"hsync_pixels", U{12}}, {"line_pitch_delta", I{1}},
        {"roll_pixels", I{1}}, {"field_offset", I{5}}, {"field_mode", S{"weave"}}, {"boundary", S{"wrap"}}};
    else if (type_id == kFaultMotionLattice) op.parameters = {{"cell_size", U{24}}, {"amplitude_pixels", U{16}}, {"period_frames", U{12}},
        {"history_delay", U{1}}, {"mix_256", U{224}}, {"decay_256", U{248}}, {"boundary", S{"wrap"}}};
    else return std::nullopt;
    return op;
}

}  // namespace faultmine::core
