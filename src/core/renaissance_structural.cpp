#include "faultmine/renaissance_structural.hpp"
#include "faultmine/logical_address.hpp"

#include <algorithm>
#include <array>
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

// Validate persisted values before shifts, division, allocation or addressing.
struct Arguments {
    const OperatorInstance& instance;
    std::optional<std::string> error;
    template <typename T> const T* read(const std::string_view name) {
        const auto found = instance.parameters.find(name);
        const T* value = found == instance.parameters.end() ? nullptr : std::get_if<T>(&found->second);
        if (value == nullptr && !error) error = "missing or incorrectly typed parameter '" + std::string{name} + "'";
        return value;
    }
    std::uint64_t u(const std::string_view name, const std::uint64_t low, const std::uint64_t high) {
        const auto* value = read<std::uint64_t>(name);
        if (value == nullptr) return low;
        if ((*value < low || *value > high) && !error) error = std::string{name} + " must be in " + std::to_string(low) + ".." + std::to_string(high);
        return *value;
    }
    std::int64_t i(const std::string_view name, const std::int64_t low, const std::int64_t high) {
        const auto* value = read<std::int64_t>(name);
        if (value == nullptr) return low;
        if ((*value < low || *value > high) && !error) error = std::string{name} + " must be in " + std::to_string(low) + ".." + std::to_string(high);
        return *value;
    }
    bool b(const std::string_view name) {
        const auto* value = read<bool>(name);
        return value != nullptr && *value;
    }
    std::string_view choice(const std::string_view name, const std::initializer_list<std::string_view> choices) {
        const auto* value = read<std::string>(name);
        if (value == nullptr) return {};
        if (std::find(choices.begin(), choices.end(), *value) == choices.end() && !error) error = "unsupported " + std::string{name} + " value '" + *value + "'";
        return *value;
    }
    BoundaryPolicy boundary() {
        return parse_boundary_policy(choice("boundary", {"wrap", "clamp", "fill"})).value_or(BoundaryPolicy::fill);
    }
};

struct SpatialMask {
    std::string_view mode;
    std::uint64_t threshold{};
    std::uint64_t scale{};
    bool invert{};
};
SpatialMask read_mask(Arguments& args) {
    return {args.choice("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}),
            args.u("mask_threshold", 0U, 255U), args.u("mask_scale", 1U, 256U), args.b("mask_invert")};
}
std::size_t offset(const ImageBuffer& image, const std::uint64_t x, const std::uint64_t y) noexcept {
    return static_cast<std::size_t>((y * image.width + x) * 4U);
}
std::uint8_t luminance(const ImageBuffer& image, const std::size_t p) noexcept {
    return static_cast<std::uint8_t>((54U * image.bytes[p] + 183U * image.bytes[p + 1U] + 19U * image.bytes[p + 2U] + 128U) >> 8U);
}
bool mask_selects(const ImageBuffer& input, const std::uint64_t x, const std::uint64_t y,
                  const SpatialMask& mask, const RootSeed root_seed, const InstanceId id) {
    bool selected = false;
    if (mask.mode == "all") selected = true;
    else if (mask.mode == "left") selected = x * 256U < static_cast<std::uint64_t>(input.width) * (mask.threshold + 1U);
    else if (mask.mode == "top") selected = y * 256U < static_cast<std::uint64_t>(input.height) * (mask.threshold + 1U);
    else if (mask.mode == "checker") selected = ((x / mask.scale + y / mask.scale) & 1U) == 0U;
    else if (mask.mode == "luma") selected = luminance(input, offset(input, x, y)) >= mask.threshold;
    else if (mask.mode == "bitplane") selected = (luminance(input, offset(input, x, y)) & (1U << (mask.threshold % 8U))) != 0U;
    else if (mask.mode == "noise") {
        const std::array<std::uint64_t, 3> words{x / mask.scale, y / mask.scale, mask.scale};
        selected = (derive_stream_seed(root_seed, id, "renaissance-spatial-mask-v1", words) & 255U) <= mask.threshold;
    } else if (mask.mode == "ellipse") {
        const auto nx = static_cast<std::int64_t>(((2U * x + 1U) * 256U) / input.width) - 256;
        const auto ny = static_cast<std::int64_t>(((2U * y + 1U) * 256U) / input.height) - 256;
        selected = nx * nx + ny * ny <= static_cast<std::int64_t>(mask.threshold * 256U);
    }
    return selected != mask.invert;
}
void apply_mask(const ImageBuffer& input, ImageBuffer& output, const SpatialMask& mask,
                const RootSeed root_seed, const InstanceId id) {
    if (mask.mode == "all" && !mask.invert) return;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            if (!mask_selects(input, x, y, mask, root_seed, id)) {
                const auto p = offset(input, x, y);
                for (std::size_t c = 0U; c < 4U; ++c) output.bytes[p + c] = input.bytes[p + c];
            }
        }
    }
}
void copy_sample(const ImageBuffer& input, ImageBuffer& output, const std::size_t destination,
                 const std::int64_t x, const std::int64_t y, const BoundaryPolicy boundary) {
    const auto sx = resolve_logical_index(x, input.width, boundary);
    const auto sy = resolve_logical_index(y, input.height, boundary);
    for (std::size_t c = 0U; c < 4U; ++c) output.bytes[destination + c] = sx && sy ? input.bytes[offset(input, *sx, *sy) + c] : 0U;
}
std::uint8_t clamp_byte(const std::int64_t value) noexcept { return static_cast<std::uint8_t>(std::clamp<std::int64_t>(value, 0, 255)); }

std::optional<std::string> execute_morton(const ImageBuffer& input, ImageBuffer& output,
                                         const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto log2 = args.u("tile_log2", 1U, 8U);
    const auto direction = args.choice("direction", {"row-as-morton", "morton-as-row"});
    const auto address_xor = args.u("address_xor", 0U, 65535U);
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    const std::uint64_t side = 1ULL << log2;
    const std::uint64_t index_mask = side * side - 1U;
    output = input;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto lx = x % side;
            const auto ly = y % side;
            std::uint64_t sx = 0U;
            std::uint64_t sy = 0U;
            if (direction == "row-as-morton") {
                const auto index = (ly * side + lx) ^ (address_xor & index_mask);
                for (std::uint64_t bit = 0U; bit < log2; ++bit) {
                    sx |= ((index >> (2U * bit)) & 1U) << bit;
                    sy |= ((index >> (2U * bit + 1U)) & 1U) << bit;
                }
            } else {
                std::uint64_t index = 0U;
                for (std::uint64_t bit = 0U; bit < log2; ++bit) {
                    index |= ((lx >> bit) & 1U) << (2U * bit);
                    index |= ((ly >> bit) & 1U) << (2U * bit + 1U);
                }
                index ^= address_xor & index_mask;
                sx = index % side;
                sy = index / side;
            }
            copy_sample(input, output, offset(input, x, y), static_cast<std::int64_t>((x / side) * side + sx),
                        static_cast<std::int64_t>((y / side) * side + sy), boundary);
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

std::optional<std::string> execute_geometry(const ImageBuffer& input, ImageBuffer& output,
                                           const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto side = args.u("tile_size", 1U, 256U);
    const auto mode = args.choice("mode", {"rotate90", "rotate180", "transpose", "shear", "fold"});
    const auto shear = args.i("shear", -256, 256);
    const auto stagger = args.b("stagger");
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    output = input;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto lx = static_cast<std::int64_t>(x % side);
            const auto ly = static_cast<std::int64_t>(y % side);
            const auto last = static_cast<std::int64_t>(side) - 1;
            std::int64_t sx = lx;
            std::int64_t sy = ly;
            const bool alternate = stagger && ((x / side + y / side) & 1U) != 0U;
            if (mode == "rotate90") { sx = alternate ? last - ly : ly; sy = alternate ? lx : last - lx; }
            else if (mode == "rotate180") { sx = last - lx; sy = last - ly; }
            else if (mode == "transpose") { sx = ly; sy = lx; }
            else if (mode == "shear") {
                const auto shifted = lx + (alternate ? -shear : shear) * ly;
                sx = static_cast<std::int64_t>(*resolve_logical_index(shifted, side, BoundaryPolicy::wrap));
            } else {
                sx = std::min(lx, last - lx) * 2;
                sy = std::min(ly, last - ly) * 2;
                if (alternate) { sx = last - sx; sy = last - sy; }
            }
            copy_sample(input, output, offset(input, x, y), static_cast<std::int64_t>((x / side) * side) + sx,
                        static_cast<std::int64_t>((y / side) * side) + sy, boundary);
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

std::optional<std::string> execute_alias(const ImageBuffer& input, ImageBuffer& output,
                                        const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto width = args.u("window_width", 1U, 4096U);
    const auto height = args.u("window_height", 1U, 4096U);
    const auto origin_x = args.i("origin_x", -8192, 8192);
    const auto origin_y = args.i("origin_y", -8192, 8192);
    const auto row_step = args.i("row_step", -256, 256);
    const auto mirror_x = args.b("mirror_x");
    const auto mirror_y = args.b("mirror_y");
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    output = input;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto lx = mirror_x && (x / width & 1U) != 0U ? width - 1U - x % width : x % width;
            const auto ly = mirror_y && (y / height & 1U) != 0U ? height - 1U - y % height : y % height;
            // UINT32_MAX rows * 256 plus bounded origins fits signed 64 bits.
            copy_sample(input, output, offset(input, x, y), origin_x + static_cast<std::int64_t>(lx) + static_cast<std::int64_t>(y / height) * row_step,
                        origin_y + static_cast<std::int64_t>(ly), boundary);
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

std::optional<std::string> execute_pixel_width(const ImageBuffer& input, ImageBuffer& output,
                                              const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto pixel_bytes = args.u("pixel_bytes", 1U, 8U);
    const auto phase = args.i("channel_phase", -32, 32);
    const auto source_layout = args.choice("source_layout", {"rgb", "rgba"});
    const auto reset_rows = args.b("reset_rows");
    const auto preserve_alpha = args.b("preserve_alpha");
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    const std::uint64_t source_channels = source_layout == "rgb" ? 3U : 4U;
    const std::uint64_t extent = static_cast<std::uint64_t>(input.width) * input.height * source_channels;
    output = input;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        const std::uint64_t row_origin = y * input.width * (reset_rows ? source_channels : pixel_bytes);
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto p = offset(input, x, y);
            for (std::uint64_t channel = 0U; channel < (preserve_alpha ? 3U : 4U); ++channel) {
                const auto logical = static_cast<std::int64_t>(row_origin + x * pixel_bytes + channel) + phase;
                const auto resolved = resolve_logical_index(logical, extent, boundary);
                output.bytes[p + static_cast<std::size_t>(channel)] = resolved
                    ? input.bytes[static_cast<std::size_t>((*resolved / source_channels) * 4U + *resolved % source_channels)] : 0U;
            }
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

std::optional<std::string> execute_fixed_point(const ImageBuffer& input, ImageBuffer& output,
                                              const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto fraction_bits = args.u("fraction_bits", 0U, 15U);
    const auto endian = args.choice("endian", {"little", "big"});
    const auto signed_word = args.b("signed_word");
    const auto gain = args.i("gain", -8, 8);
    const auto bias = args.i("bias", -255, 255);
    const auto overflow = args.choice("overflow", {"wrap", "clamp"});
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    output = input;
    const std::int64_t divisor = 1LL << fraction_bits;
    for (std::size_t p = 0U; p < input.bytes.size(); p += 4U) {
        for (std::size_t channel = 0U; channel < 3U; ++channel) {
            const std::uint64_t a = input.bytes[p + channel];
            const std::uint64_t b = input.bytes[p + (channel + 1U) % 3U];
            const auto packed = static_cast<std::int64_t>(endian == "little" ? a + 256U * b : 256U * a + b);
            const auto interpreted = signed_word && packed >= 32768 ? packed - 65536 : packed;
            const auto decoded = (interpreted * gain) / divisor + bias;
            output.bytes[p + channel] = overflow == "clamp" ? clamp_byte(decoded)
                : static_cast<std::uint8_t>(*resolve_logical_index(decoded, 256U, BoundaryPolicy::wrap));
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

// Separable Sylvester Hadamard, natural coefficient ordering; H*H = side*I.
// Signed intermediates are bounded by 128 * 16^2 * 4 * 16^2 < 2^26.
void hadamard(std::array<std::int64_t, 256>& values, const std::size_t side) noexcept {
    for (std::size_t y = 0U; y < side; ++y) {
        for (std::size_t span = 1U; span < side; span *= 2U) {
            for (std::size_t start = 0U; start < side; start += span * 2U) {
                for (std::size_t j = 0U; j < span; ++j) {
                    const auto a = y * side + start + j;
                    const auto b = a + span;
                    const auto left = values[a];
                    const auto right = values[b];
                    values[a] = left + right;
                    values[b] = left - right;
                }
            }
        }
    }
    for (std::size_t x = 0U; x < side; ++x) {
        for (std::size_t span = 1U; span < side; span *= 2U) {
            for (std::size_t start = 0U; start < side; start += span * 2U) {
                for (std::size_t j = 0U; j < span; ++j) {
                    const auto a = (start + j) * side + x;
                    const auto b = a + span * side;
                    const auto top = values[a];
                    const auto bottom = values[b];
                    values[a] = top + bottom;
                    values[b] = top - bottom;
                }
            }
        }
    }
}

std::optional<std::string> execute_hadamard(const ImageBuffer& input, ImageBuffer& output,
                                           const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto log2 = args.u("block_log2", 1U, 4U);
    const auto mode = args.choice("mode", {"retain", "rotate-ac", "swap-dc", "transpose", "reverse"});
    const auto shift = args.u("coefficient_shift", 0U, 255U);
    const auto keep_percent = args.u("keep_percent", 0U, 100U);
    const auto quant_step = args.u("quant_step", 1U, 4096U);
    const auto gain = args.i("gain_256", -1024, 1024);
    const auto preserve_dc = args.b("preserve_dc");
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    const std::uint64_t side = 1ULL << log2;
    const std::uint64_t grid_x = (static_cast<std::uint64_t>(input.width) + side - 1U) / side;
    const std::uint64_t grid_y = (static_cast<std::uint64_t>(input.height) + side - 1U) / side;
    constexpr std::uint64_t maximum_padded_pixels = 16ULL * 1024ULL * 1024ULL;
    if (grid_x * grid_y > maximum_padded_pixels / (side * side)) return "Hadamard padded block area exceeds the 16 Mi-pixel work ceiling";
    output = input;
    const auto n = static_cast<std::size_t>(side);
    const auto count = n * n;
    for (std::uint64_t by = 0U; by < grid_y; ++by) {
        for (std::uint64_t bx = 0U; bx < grid_x; ++bx) {
            for (std::size_t channel = 0U; channel < 3U; ++channel) {
                std::array<std::int64_t, 256> coefficients{};
                std::array<std::int64_t, 256> damaged{};
                for (std::size_t y = 0U; y < n; ++y) {
                    for (std::size_t x = 0U; x < n; ++x) {
                        const auto sx = std::min<std::uint64_t>(bx * side + x, input.width - 1U);
                        const auto sy = std::min<std::uint64_t>(by * side + y, input.height - 1U);
                        coefficients[y * n + x] = static_cast<std::int64_t>(input.bytes[offset(input, sx, sy) + channel]) - 128;
                    }
                }
                hadamard(coefficients, n);
                for (std::size_t i = 0U; i < count; ++i) {
                    std::size_t source_i = i;
                    if (mode == "rotate-ac" && i != 0U) source_i = 1U + (i - 1U + static_cast<std::size_t>(shift)) % (count - 1U);
                    else if (mode == "swap-dc") {
                        const auto ac = 1U + static_cast<std::size_t>(shift) % (count - 1U);
                        source_i = i == 0U ? ac : (i == ac ? 0U : i);
                    } else if (mode == "transpose") source_i = (i % n) * n + i / n;
                    else if (mode == "reverse") source_i = count - 1U - i;
                    const auto coefficient = coefficients[source_i];
                    damaged[i] = i * 100U < count * keep_percent
                        ? ((coefficient / static_cast<std::int64_t>(quant_step)) * static_cast<std::int64_t>(quant_step) * gain) / 256 : 0;
                }
                if (preserve_dc) damaged[0] = coefficients[0];
                hadamard(damaged, n);
                for (std::size_t y = 0U; y < n && by * side + y < input.height; ++y) {
                    for (std::size_t x = 0U; x < n && bx * side + x < input.width; ++x) {
                        output.bytes[offset(input, bx * side + x, by * side + y) + channel] =
                            clamp_byte(damaged[y * n + x] / static_cast<std::int64_t>(count) + 128);
                    }
                }
            }
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

std::optional<std::string> execute_residual(const ImageBuffer& input, ImageBuffer& output,
                                           const OperatorInstance& instance, const RootSeed root_seed) {
    Arguments args{instance, {}};
    const auto block_size = args.u("block_size", 1U, 256U);
    const auto dx = args.i("reference_dx", -64, 64);
    const auto dy = args.i("reference_dy", -64, 64);
    const auto gain = args.i("residual_gain_256", -512, 768);
    const auto quant_step = args.u("residual_quant", 1U, 128U);
    const auto channel_shift = args.u("prediction_channel_shift", 0U, 2U);
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    output = input;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto bx = (x / block_size) * block_size;
            const auto by = (y / block_size) * block_size;
            const auto sx = resolve_logical_index(static_cast<std::int64_t>(bx) + dx * static_cast<std::int64_t>(block_size), input.width, boundary);
            const auto sy = resolve_logical_index(static_cast<std::int64_t>(by) + dy * static_cast<std::int64_t>(block_size), input.height, boundary);
            const auto p = offset(input, x, y);
            const auto anchor = offset(input, bx, by);
            for (std::size_t channel = 0U; channel < 3U; ++channel) {
                const auto pc = (channel + static_cast<std::size_t>(channel_shift)) % 3U;
                const std::int64_t prediction = sx && sy ? input.bytes[offset(input, *sx, *sy) + pc] : 0;
                const auto residual = static_cast<std::int64_t>(input.bytes[p + channel]) - input.bytes[anchor + channel];
                const auto quantized = (residual / static_cast<std::int64_t>(quant_step)) * static_cast<std::int64_t>(quant_step);
                output.bytes[p + channel] = clamp_byte(prediction + (quantized * gain) / 256);
            }
        }
    }
    apply_mask(input, output, mask, root_seed, instance.instance_id);
    return std::nullopt;
}

ParameterDescriptor ranged_u(const char* name, const std::uint64_t low, const std::uint64_t high) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::unsigned_range;
    metadata.unsigned_min = low;
    metadata.unsigned_max = high;
    return {name, ParameterKind::unsigned_integer, true, std::move(metadata)};
}
ParameterDescriptor ranged_i(const char* name, const std::int64_t low, const std::int64_t high) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::signed_range;
    metadata.signed_min = low;
    metadata.signed_max = high;
    return {name, ParameterKind::signed_integer, true, std::move(metadata)};
}
ParameterDescriptor choice(const char* name, std::vector<std::string> choices) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::choice;
    metadata.choices = std::move(choices);
    return {name, ParameterKind::text, true, std::move(metadata)};
}
ParameterDescriptor boolean(const char* name) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::toggle;
    return {name, ParameterKind::boolean, true, std::move(metadata)};
}
ParameterDescriptor boundary_parameter() { return choice("boundary", {"wrap", "clamp", "fill"}); }
void register_masked(FaultRegistry& registry, const char* type,
                     std::vector<ParameterDescriptor> parameters, const OperatorExecutor executor) {
    parameters.push_back(choice("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}));
    parameters.push_back(ranged_u("mask_threshold", 0U, 255U));
    parameters.push_back(ranged_u("mask_scale", 1U, 256U));
    parameters.push_back(boolean("mask_invert"));
    OperatorDescriptor descriptor{type, 1U, 1U, std::move(parameters)};
    descriptor.minimum_topology_mutation_policy = 2U;
    std::string error;
    if (!registry.register_operator(std::move(descriptor), executor, &error)) {
        throw std::runtime_error("failed to register Renaissance structural operator: " + error);
    }
}

}  // namespace

void register_renaissance_structural(FaultRegistry& registry) {
    register_masked(registry, kFaultMortonTiles,
        {ranged_u("tile_log2", 1U, 8U), choice("direction", {"row-as-morton", "morton-as-row"}),
         ranged_u("address_xor", 0U, 65535U), boundary_parameter()}, execute_morton);
    register_masked(registry, kFaultTileGeometry,
        {ranged_u("tile_size", 1U, 256U), choice("mode", {"rotate90", "rotate180", "transpose", "shear", "fold"}),
         ranged_i("shear", -256, 256), boolean("stagger"), boundary_parameter()}, execute_geometry);
    register_masked(registry, kFaultWindowAlias,
        {ranged_u("window_width", 1U, 4096U), ranged_u("window_height", 1U, 4096U),
         ranged_i("origin_x", -8192, 8192), ranged_i("origin_y", -8192, 8192), ranged_i("row_step", -256, 256),
         boolean("mirror_x"), boolean("mirror_y"), boundary_parameter()}, execute_alias);
    register_masked(registry, kFaultPixelWidth,
        {ranged_u("pixel_bytes", 1U, 8U), ranged_i("channel_phase", -32, 32), choice("source_layout", {"rgb", "rgba"}),
         boolean("reset_rows"), boolean("preserve_alpha"), boundary_parameter()}, execute_pixel_width);
    register_masked(registry, kFaultFixedPointLanes,
        {ranged_u("fraction_bits", 0U, 15U), choice("endian", {"little", "big"}), boolean("signed_word"),
         ranged_i("gain", -8, 8), ranged_i("bias", -255, 255), choice("overflow", {"wrap", "clamp"})}, execute_fixed_point);
    register_masked(registry, kFaultHadamardBlocks,
        {ranged_u("block_log2", 1U, 4U), choice("mode", {"retain", "rotate-ac", "swap-dc", "transpose", "reverse"}),
         ranged_u("coefficient_shift", 0U, 255U), ranged_u("keep_percent", 0U, 100U),
         ranged_u("quant_step", 1U, 4096U), ranged_i("gain_256", -1024, 1024), boolean("preserve_dc")}, execute_hadamard);
    register_masked(registry, kFaultPredictiveResidual,
        {ranged_u("block_size", 1U, 256U), ranged_i("reference_dx", -64, 64), ranged_i("reference_dy", -64, 64),
         ranged_i("residual_gain_256", -512, 768), ranged_u("residual_quant", 1U, 128U),
         ranged_u("prediction_channel_shift", 0U, 2U), boundary_parameter()}, execute_residual);
}

std::optional<OperatorInstance> make_renaissance_structural_operator(const std::string_view type_id, const InstanceId instance_id) {
    OperatorInstance instance;
    instance.instance_id = instance_id;
    instance.type_id = std::string{type_id};
    instance.parameters = {{"mask_mode", std::string{"all"}}, {"mask_threshold", std::uint64_t{127U}},
                           {"mask_scale", std::uint64_t{16U}}, {"mask_invert", false}};
    const auto add = [&instance](std::initializer_list<std::pair<const char*, ParameterValue>> values) {
        for (const auto& value : values) instance.parameters.emplace(value.first, value.second);
    };
    if (type_id == kFaultMortonTiles) {
        add({{"tile_log2", std::uint64_t{5U}}, {"direction", std::string{"row-as-morton"}},
             {"address_xor", std::uint64_t{0U}}, {"boundary", std::string{"wrap"}}});
    } else if (type_id == kFaultTileGeometry) {
        add({{"tile_size", std::uint64_t{32U}}, {"mode", std::string{"rotate90"}},
             {"shear", std::int64_t{1}}, {"stagger", true}, {"boundary", std::string{"wrap"}}});
    } else if (type_id == kFaultWindowAlias) {
        add({{"window_width", std::uint64_t{64U}}, {"window_height", std::uint64_t{48U}},
             {"origin_x", std::int64_t{0}}, {"origin_y", std::int64_t{0}}, {"row_step", std::int64_t{7}},
             {"mirror_x", true}, {"mirror_y", true}, {"boundary", std::string{"wrap"}}});
    } else if (type_id == kFaultPixelWidth) {
        add({{"pixel_bytes", std::uint64_t{3U}}, {"channel_phase", std::int64_t{0}},
             {"source_layout", std::string{"rgba"}}, {"reset_rows", true}, {"preserve_alpha", true},
             {"boundary", std::string{"wrap"}}});
    } else if (type_id == kFaultFixedPointLanes) {
        add({{"fraction_bits", std::uint64_t{6U}}, {"endian", std::string{"little"}}, {"signed_word", true},
             {"gain", std::int64_t{1}}, {"bias", std::int64_t{128}}, {"overflow", std::string{"wrap"}}});
    } else if (type_id == kFaultHadamardBlocks) {
        add({{"block_log2", std::uint64_t{3U}}, {"mode", std::string{"rotate-ac"}},
             {"coefficient_shift", std::uint64_t{1U}}, {"keep_percent", std::uint64_t{65U}},
             {"quant_step", std::uint64_t{16U}}, {"gain_256", std::int64_t{320}}, {"preserve_dc", true}});
    } else if (type_id == kFaultPredictiveResidual) {
        add({{"block_size", std::uint64_t{16U}}, {"reference_dx", std::int64_t{1}}, {"reference_dy", std::int64_t{0}},
             {"residual_gain_256", std::int64_t{128}}, {"residual_quant", std::uint64_t{16U}},
             {"prediction_channel_shift", std::uint64_t{1U}}, {"boundary", std::string{"wrap"}}});
    } else return std::nullopt;
    return instance;
}
}  // namespace faultmine::core
