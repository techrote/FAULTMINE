#include "faultmine/renaissance_wave2_structural.hpp"

#include "faultmine/logical_address.hpp"

#include <algorithm>
#include <array>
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
        const auto found = instance.parameters.find(name);
        const auto* value = found == instance.parameters.end() ? nullptr : std::get_if<T>(&found->second);
        if (!value && !error) error = "missing or incorrectly typed parameter '" + std::string{name} + "'";
        return value;
    }
    std::uint64_t u(const std::string_view name, const std::uint64_t low, const std::uint64_t high) {
        const auto* value = read<std::uint64_t>(name);
        if (!value) return low;
        if ((*value < low || *value > high) && !error) error = std::string{name} + " must be in " + std::to_string(low) + ".." + std::to_string(high);
        return *value;
    }
    std::int64_t i(const std::string_view name, const std::int64_t low, const std::int64_t high) {
        const auto* value = read<std::int64_t>(name);
        if (!value) return low;
        if ((*value < low || *value > high) && !error) error = std::string{name} + " must be in " + std::to_string(low) + ".." + std::to_string(high);
        return *value;
    }
    bool b(const std::string_view name) {
        const auto* value = read<bool>(name);
        return value && *value;
    }
    std::string_view choice(const std::string_view name, const std::initializer_list<std::string_view> choices) {
        const auto* value = read<std::string>(name);
        if (!value) return {};
        if (std::find(choices.begin(), choices.end(), *value) == choices.end() && !error) error = "unsupported " + std::string{name} + " value '" + *value + "'";
        return *value;
    }
    BoundaryPolicy boundary() { return parse_boundary_policy(choice("boundary", {"wrap", "clamp", "fill"})).value_or(BoundaryPolicy::fill); }
};

std::optional<std::string> work_limit(const ImageBuffer& input) {
    if (static_cast<std::uint64_t>(input.width) * input.height > kMaximumWave2StructuralPixels)
        return "wave2 structural work exceeds the 4 Mi-pixel CPU ceiling; choose a smaller source or an explicitly noncanonical proxy";
    return std::nullopt;
}
std::size_t pixel_offset(const ImageBuffer& input, const std::uint64_t x, const std::uint64_t y) noexcept {
    return static_cast<std::size_t>((y * input.width + x) * 4U);
}
std::uint8_t luma(const ImageBuffer& input, const std::size_t p) noexcept {
    return static_cast<std::uint8_t>((54U * input.bytes[p] + 183U * input.bytes[p + 1U] + 19U * input.bytes[p + 2U] + 128U) >> 8U);
}
// Positive divisors only. This is mathematical floor, including negative odd
// values; no implementation-defined signed shifts implement the lifting steps.
std::int64_t floor_div(const std::int64_t value, const std::int64_t divisor) noexcept {
    return value / divisor - ((value < 0 && value % divisor != 0) ? 1 : 0);
}
std::uint8_t clamp_byte(const std::int64_t value) noexcept {
    return static_cast<std::uint8_t>(std::clamp<std::int64_t>(value, 0, 255));
}
std::uint8_t wrap_byte(const std::int64_t value) noexcept {
    return static_cast<std::uint8_t>(static_cast<std::uint64_t>(value) & 255U);
}

// The existing spatial-mask-v1 meaning is intentionally reused, privately.
// All mask predicates read the immutable stage input, never partially changed
// reconstruction state. Restoring unselected RGBA happens after reconstruction.
struct Mask { std::string_view mode; std::uint64_t threshold{}, scale{}; bool invert{}; };
Mask read_mask(Arguments& args) {
    return {args.choice("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}),
            args.u("mask_threshold", 0U, 255U), args.u("mask_scale", 1U, 256U), args.b("mask_invert")};
}
bool selected(const ImageBuffer& input, const std::uint64_t x, const std::uint64_t y,
              const Mask& mask, const RootSeed seed, const InstanceId id) {
    bool result = false;
    if (mask.mode == "all") result = true;
    else if (mask.mode == "left") result = x * 256U < static_cast<std::uint64_t>(input.width) * (mask.threshold + 1U);
    else if (mask.mode == "top") result = y * 256U < static_cast<std::uint64_t>(input.height) * (mask.threshold + 1U);
    else if (mask.mode == "checker") result = ((x / mask.scale + y / mask.scale) & 1U) == 0U;
    else if (mask.mode == "luma") result = luma(input, pixel_offset(input, x, y)) >= mask.threshold;
    else if (mask.mode == "bitplane") result = (luma(input, pixel_offset(input, x, y)) & (1U << (mask.threshold % 8U))) != 0U;
    else if (mask.mode == "noise") {
        const std::array<std::uint64_t, 3U> words{x / mask.scale, y / mask.scale, mask.scale};
        result = (derive_stream_seed(seed, id, "renaissance-spatial-mask-v1", words) & 255U) <= mask.threshold;
    } else if (mask.mode == "ellipse") {
        const auto nx = static_cast<std::int64_t>(((2U * x + 1U) * 256U) / input.width) - 256;
        const auto ny = static_cast<std::int64_t>(((2U * y + 1U) * 256U) / input.height) - 256;
        result = nx * nx + ny * ny <= static_cast<std::int64_t>(mask.threshold * 256U);
    }
    return result != mask.invert;
}
void apply_mask(const ImageBuffer& input, ImageBuffer& output, const Mask& mask, const RootSeed seed, const InstanceId id) {
    if (mask.mode == "all" && !mask.invert) return;
    if (mask.mode == "noise" && mask.scale > 1U) {
        // The named entropy address is constant over each mask cell. Evaluate
        // it once, then restore unselected row spans; no pixel meaning changes.
        for (std::uint64_t y = 0U; y < input.height; y += mask.scale) for (std::uint64_t x = 0U; x < input.width; x += mask.scale) {
            if (selected(input, x, y, mask, seed, id)) continue;
            const auto bytes = static_cast<std::size_t>(std::min(mask.scale, static_cast<std::uint64_t>(input.width) - x) * 4U);
            const auto end = std::min(y + mask.scale, static_cast<std::uint64_t>(input.height));
            for (auto row = y; row < end; ++row) {
                const auto p = pixel_offset(input, x, row);
                std::copy_n(input.bytes.data() + p, bytes, output.bytes.data() + p);
            }
        }
        return;
    }
    for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
        if (!selected(input, x, y, mask, seed, id)) {
            const auto p = pixel_offset(input, x, y);
            for (std::size_t c = 0U; c < 4U; ++c) output.bytes[p + c] = input.bytes[p + c];
        }
    }
}

struct WaveletLevel { std::size_t width{}, height{}, low_width{}, low_height{}; };
struct Rectangle { std::size_t x{}, y{}, width{}, height{}; };

// Reversible 5/3 lifting with symmetric extension by the nearest available
// even/detail sample. The strided implementation uses one bounded line buffer.
void lift53(std::vector<std::int64_t>& plane, const std::size_t origin, const std::size_t stride,
            const std::size_t count, std::vector<std::int64_t>& line, const bool inverse) {
    if (count < 2U) return;
    const auto low = (count + 1U) / 2U;
    const auto high = count / 2U;
    const auto read = [&](const std::size_t i) { return plane[origin + i * stride]; };
    if (!inverse) {
        for (std::size_t i = 0U; i < high; ++i)
            line[low + i] = read(i * 2U + 1U) - floor_div(read(i * 2U) + read(std::min(i + 1U, low - 1U) * 2U), 2);
        for (std::size_t i = 0U; i < low; ++i)
            line[i] = read(i * 2U) + floor_div(line[low + (i == 0U ? 0U : i - 1U)] + line[low + std::min(i, high - 1U)] + 2, 4);
    } else {
        for (std::size_t i = 0U; i < low; ++i)
            line[i * 2U] = read(i) - floor_div(read(low + (i == 0U ? 0U : i - 1U)) + read(low + std::min(i, high - 1U)) + 2, 4);
        for (std::size_t i = 0U; i < high; ++i)
            line[i * 2U + 1U] = read(low + i) + floor_div(line[i * 2U] + line[std::min(i + 1U, low - 1U) * 2U], 2);
    }
    for (std::size_t i = 0U; i < count; ++i) plane[origin + i * stride] = line[i];
}

std::optional<std::string> wavelet_bands(const ImageBuffer& input, ImageBuffer& output,
                                       const OperatorInstance& instance, const RootSeed seed) {
    Arguments args{instance, {}};
    const auto requested = args.u("levels", 1U, 6U);
    const auto routing = args.choice("routing", {"identity", "cycle", "coarse"});
    const auto bands = args.choice("bands", {"all", "horizontal", "vertical", "diagonal"});
    const auto active = args.choice("active_levels", {"all", "finest", "coarsest"});
    const auto phase_x = args.i("phase_x", -64, 64), phase_y = args.i("phase_y", -64, 64);
    const auto quant = args.u("quant_step", 1U, 1024U);
    const auto gain = args.i("gain_256", -1024, 1024);
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    if (auto error = work_limit(input)) return error;
    output = input;
    const auto width = static_cast<std::size_t>(input.width), height = static_cast<std::size_t>(input.height);
    std::vector<WaveletLevel> levels;
    for (std::size_t w = width, h = height; levels.size() < requested && (w > 1U || h > 1U);) {
        levels.push_back({w, h, (w + 1U) / 2U, (h + 1U) / 2U});
        w = (w + 1U) / 2U; h = (h + 1U) / 2U;
    }
    if (levels.empty()) return std::nullopt;
    std::vector<std::int64_t> plane(width * height), original(width * height), line(std::max(width, height));
    for (std::size_t channel = 0U; channel < 3U; ++channel) {
        for (std::size_t i = 0U; i < plane.size(); ++i) plane[i] = static_cast<std::int64_t>(input.bytes[i * 4U + channel]) - 128;
        for (const auto& level : levels) {
            for (std::size_t y = 0U; y < level.height; ++y) lift53(plane, y * width, 1U, level.width, line, false);
            for (std::size_t x = 0U; x < level.width; ++x) lift53(plane, x, width, level.height, line, false);
        }
        original = plane;
        for (std::size_t level_index = 0U; level_index < levels.size(); ++level_index) {
            if ((active == "finest" && level_index != 0U) || (active == "coarsest" && level_index + 1U != levels.size())) continue;
            const auto& level = levels[level_index];
            const std::array<Rectangle, 3U> detail{{
                {level.low_width, 0U, level.width - level.low_width, level.low_height},
                {0U, level.low_height, level.low_width, level.height - level.low_height},
                {level.low_width, level.low_height, level.width - level.low_width, level.height - level.low_height}}};
            for (std::size_t band = 0U; band < detail.size(); ++band) {
                if ((bands == "horizontal" && band != 0U) || (bands == "vertical" && band != 1U) || (bands == "diagonal" && band != 2U)) continue;
                const auto& destination = detail[band];
                if (destination.width == 0U || destination.height == 0U) continue;
                auto source = destination;
                if (routing == "cycle") {
                    for (std::size_t step = 1U; step <= detail.size(); ++step) {
                        const auto candidate = detail[(band + step) % detail.size()];
                        if (candidate.width != 0U && candidate.height != 0U) { source = candidate; break; }
                    }
                } else if (routing == "coarse") source = {0U, 0U, levels.back().low_width, levels.back().low_height};
                for (std::size_t y = 0U; y < destination.height; ++y) for (std::size_t x = 0U; x < destination.width; ++x) {
                    const auto sx = *resolve_logical_index(static_cast<std::int64_t>(x * source.width / destination.width) + phase_x, source.width, BoundaryPolicy::wrap);
                    const auto sy = *resolve_logical_index(static_cast<std::int64_t>(y * source.height / destination.height) + phase_y, source.height, BoundaryPolicy::wrap);
                    const auto coefficient = original[(source.y + static_cast<std::size_t>(sy)) * width + source.x + static_cast<std::size_t>(sx)];
                    plane[(destination.y + y) * width + destination.x + x] = (coefficient / static_cast<std::int64_t>(quant) * static_cast<std::int64_t>(quant) * gain) / 256;
                }
            }
        }
        for (auto at = levels.rbegin(); at != levels.rend(); ++at) {
            for (std::size_t x = 0U; x < at->width; ++x) lift53(plane, x, width, at->height, line, true);
            for (std::size_t y = 0U; y < at->height; ++y) lift53(plane, y * width, 1U, at->width, line, true);
        }
        for (std::size_t i = 0U; i < plane.size(); ++i) output.bytes[i * 4U + channel] = clamp_byte(plane[i] + 128);
    }
    apply_mask(input, output, mask, seed, instance.instance_id);
    return std::nullopt;
}

std::int64_t predictor(const std::string_view mode, const std::int64_t left,
                       const std::int64_t up, const std::int64_t diagonal) noexcept {
    if (mode == "none") return 0;
    if (mode == "sub") return left;
    if (mode == "up") return up;
    if (mode == "average") return (left + up) / 2;
    const auto p = left + up - diagonal;
    const auto distance = [](const std::int64_t a, const std::int64_t b) { return a < b ? b - a : a - b; };
    const auto a = distance(p, left), b = distance(p, up), c = distance(p, diagonal);
    return a <= b && a <= c ? left : (b <= c ? up : diagonal);
}

std::optional<std::string> scan_predictor(const ImageBuffer& input, ImageBuffer& output,
                                        const OperatorInstance& instance, const RootSeed seed) {
    Arguments args{instance, {}};
    const auto encoder = args.choice("encode_filter", {"none", "sub", "up", "average", "paeth"});
    const auto decoder = args.choice("decode_filter", {"none", "sub", "up", "average", "paeth"});
    const auto bpp = args.u("decode_bpp", 1U, 8U);
    const auto residual_xor = args.u("residual_xor", 0U, 255U);
    const auto restart = args.u("restart_rows", 0U, 256U);
    const auto scan = args.choice("scan_order", {"forward", "serpentine"});
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    if (auto error = work_limit(input)) return error;
    output = input;
    const auto row_bytes = static_cast<std::uint64_t>(input.width) * 3U;
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        const bool reverse = scan == "serpentine" && (y & 1U) != 0U;
        const bool has_up = y != 0U && (restart == 0U || y % restart != 0U);
        const auto address = [&](const std::uint64_t index, const std::uint64_t row) {
            const auto x = reverse ? input.width - 1U - index / 3U : index / 3U;
            return pixel_offset(input, x, row) + static_cast<std::size_t>(index % 3U);
        };
        for (std::uint64_t j = 0U; j < row_bytes; ++j) {
            const auto p = address(j, y);
            const std::int64_t left = j >= 3U ? input.bytes[address(j - 3U, y)] : 0;
            const std::int64_t up = has_up ? input.bytes[address(j, y - 1U)] : 0;
            const std::int64_t diagonal = has_up && j >= 3U ? input.bytes[address(j - 3U, y - 1U)] : 0;
            const auto residual = static_cast<std::uint64_t>(wrap_byte(static_cast<std::int64_t>(input.bytes[p]) - predictor(encoder, left, up, diagonal))) ^ residual_xor;
            const std::int64_t reconstructed_left = j >= bpp ? output.bytes[address(j - bpp, y)] : 0;
            const std::int64_t reconstructed_up = has_up ? output.bytes[address(j, y - 1U)] : 0;
            const std::int64_t reconstructed_diagonal = has_up && j >= bpp ? output.bytes[address(j - bpp, y - 1U)] : 0;
            output.bytes[p] = wrap_byte(static_cast<std::int64_t>(residual) + predictor(decoder, reconstructed_left, reconstructed_up, reconstructed_diagonal));
        }
    }
    apply_mask(input, output, mask, seed, instance.instance_id);
    return std::nullopt;
}

struct YCoCg { std::int64_t y{}, co{}, cg{}; };
YCoCg to_ycocg(const ImageBuffer& input, const std::size_t p) noexcept {
    const auto co = static_cast<std::int64_t>(input.bytes[p]) - input.bytes[p + 2U];
    const auto t = input.bytes[p + 2U] + floor_div(co, 2);
    const auto cg = input.bytes[p + 1U] - t;
    return {t + floor_div(cg, 2), co, cg};
}
struct Chroma { std::int32_t co{}, cg{}; };

std::optional<std::string> chroma_reconstruction(const ImageBuffer& input, ImageBuffer& output,
                                               const OperatorInstance& instance, const RootSeed seed) {
    Arguments args{instance, {}};
    const auto block_width = args.u("block_width", 1U, 32U), block_height = args.u("block_height", 1U, 32U);
    const auto co_dx = args.i("co_dx", -256, 256), co_dy = args.i("co_dy", -256, 256);
    const auto cg_dx = args.i("cg_dx", -256, 256), cg_dy = args.i("cg_dy", -256, 256);
    const auto order = args.choice("plane_order", {"normal", "swap", "co-as-y", "cg-as-y"});
    const auto quant = args.u("chroma_quant", 1U, 256U);
    const auto gain = args.i("chroma_gain_256", -1024, 1024);
    const auto reconstruction = args.choice("reconstruction", {"nearest", "linear"});
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    if (auto error = work_limit(input)) return error;
    output = input;
    const auto columns = (static_cast<std::uint64_t>(input.width) + block_width - 1U) / block_width;
    const auto rows = (static_cast<std::uint64_t>(input.height) + block_height - 1U) / block_height;
    std::vector<Chroma> grid(static_cast<std::size_t>(columns * rows));
    for (std::uint64_t by = 0U; by < rows; ++by) for (std::uint64_t bx = 0U; bx < columns; ++bx) {
        std::int64_t sum_co = 0, sum_cg = 0, count = 0;
        for (std::uint64_t y = by * block_height; y < std::min((by + 1U) * block_height, static_cast<std::uint64_t>(input.height)); ++y) {
            for (std::uint64_t x = bx * block_width; x < std::min((bx + 1U) * block_width, static_cast<std::uint64_t>(input.width)); ++x) {
                const auto value = to_ycocg(input, pixel_offset(input, x, y));
                sum_co += value.co; sum_cg += value.cg; ++count;
            }
        }
        grid[static_cast<std::size_t>(by * columns + bx)] = {static_cast<std::int32_t>(sum_co / count), static_cast<std::int32_t>(sum_cg / count)};
    }
    struct Axis { std::optional<std::uint64_t> first, second; std::int64_t fraction{}; };
    const bool linear = reconstruction == "linear";
    const auto axis = [&](const std::int64_t coordinate, const std::uint64_t block, const std::uint64_t extent) {
        if (!linear) {
            const auto index = resolve_logical_index(floor_div(coordinate, static_cast<std::int64_t>(block)), extent, boundary);
            return Axis{index, index, 0};
        }
        // Block-centered Q8, including negative/partial-edge coordinates.
        const auto q = floor_div((2 * coordinate + 1 - static_cast<std::int64_t>(block)) * 256, static_cast<std::int64_t>(2U * block));
        const auto i = floor_div(q, 256);
        return Axis{resolve_logical_index(i, extent, boundary), resolve_logical_index(i + 1, extent, boundary), q - i * 256};
    };
    const auto sample = [&](const Axis& x, const Axis& y, const bool co) {
        const auto read = [&](const std::optional<std::uint64_t>& sx, const std::optional<std::uint64_t>& sy) -> std::int64_t {
            if (!sx || !sy) return 0;
            const auto& value = grid[static_cast<std::size_t>(*sy * columns + *sx)];
            return co ? value.co : value.cg;
        };
        if (!linear) return read(x.first, y.first);
        const auto value = read(x.first, y.first) * (256 - x.fraction) * (256 - y.fraction) +
                           read(x.second, y.first) * x.fraction * (256 - y.fraction) +
                           read(x.first, y.second) * (256 - x.fraction) * y.fraction +
                           read(x.second, y.second) * x.fraction * y.fraction;
        return value / 65536;
    };
    for (std::uint64_t y = 0U; y < input.height; ++y) {
        // Vertical coordinates and boundary checks are identical across a row.
        // Hoisting them also avoids resolving each of four sample corners twice.
        const auto co_y = axis(static_cast<std::int64_t>(y) + co_dy, block_height, rows);
        const auto cg_y = axis(static_cast<std::int64_t>(y) + cg_dy, block_height, rows);
        for (std::uint64_t x = 0U; x < input.width; ++x) {
            const auto p = pixel_offset(input, x, y);
            auto value = to_ycocg(input, p);
            value.co = (sample(axis(static_cast<std::int64_t>(x) + co_dx, block_width, columns), co_y, true) / static_cast<std::int64_t>(quant) * static_cast<std::int64_t>(quant) * gain) / 256;
            value.cg = (sample(axis(static_cast<std::int64_t>(x) + cg_dx, block_width, columns), cg_y, false) / static_cast<std::int64_t>(quant) * static_cast<std::int64_t>(quant) * gain) / 256;
            if (order == "swap") std::swap(value.co, value.cg);
            else if (order == "co-as-y") std::swap(value.y, value.co);
            else if (order == "cg-as-y") std::swap(value.y, value.cg);
            const auto t = value.y - floor_div(value.cg, 2);
            const auto blue = t - floor_div(value.co, 2);
            output.bytes[p] = clamp_byte(blue + value.co);
            output.bytes[p + 1U] = clamp_byte(t + value.cg);
            output.bytes[p + 2U] = clamp_byte(blue);
        }
    }
    apply_mask(input, output, mask, seed, instance.instance_id);
    return std::nullopt;
}

struct Gradient { std::int16_t x{}, y{}; };
std::optional<std::string> contour_advection(const ImageBuffer& input, ImageBuffer& output,
                                           const OperatorInstance& instance, const RootSeed seed) {
    Arguments args{instance, {}};
    const auto scale = args.u("field_scale", 1U, 64U), steps = args.u("steps", 1U, 16U);
    const auto step_pixels = args.i("step_pixels", -128, 128);
    const auto mode = args.choice("mode", {"normal", "tangent", "saddle"});
    const auto threshold = args.u("threshold", 0U, 255U);
    const auto channel = args.choice("field_channel", {"luma", "red", "green", "blue"});
    const auto boundary = args.boundary();
    const auto mask = read_mask(args);
    if (args.error) return args.error;
    if (auto error = work_limit(input)) return error;
    output = input;
    if (step_pixels == 0) return std::nullopt;
    const auto columns = (static_cast<std::uint64_t>(input.width) + scale - 1U) / scale;
    const auto rows = (static_cast<std::uint64_t>(input.height) + scale - 1U) / scale;
    std::vector<Gradient> field(static_cast<std::size_t>(columns * rows));
    const auto read = [&](const std::int64_t x, const std::int64_t y) -> std::int64_t {
        const auto sx = resolve_logical_index(x, input.width, boundary), sy = resolve_logical_index(y, input.height, boundary);
        if (!sx || !sy) return 0;
        const auto p = pixel_offset(input, *sx, *sy);
        if (channel == "luma") return luma(input, p);
        return input.bytes[p + (channel == "red" ? 0U : (channel == "green" ? 1U : 2U))];
    };
    for (std::uint64_t by = 0U; by < rows; ++by) for (std::uint64_t bx = 0U; bx < columns; ++bx) {
        const auto x = static_cast<std::int64_t>(std::min(bx * scale + scale / 2U, static_cast<std::uint64_t>(input.width - 1U)));
        const auto y = static_cast<std::int64_t>(std::min(by * scale + scale / 2U, static_cast<std::uint64_t>(input.height - 1U)));
        const auto a = read(x - 1, y - 1), b = read(x, y - 1), c = read(x + 1, y - 1);
        const auto d = read(x - 1, y), f = read(x + 1, y);
        const auto g = read(x - 1, y + 1), h = read(x, y + 1), i = read(x + 1, y + 1);
        field[static_cast<std::size_t>(by * columns + bx)] = {
            static_cast<std::int16_t>((c + 2 * f + i) - (a + 2 * d + g)),
            static_cast<std::int16_t>((g + 2 * h + i) - (a + 2 * b + c))};
    }
    for (std::uint64_t y = 0U; y < input.height; ++y) for (std::uint64_t x = 0U; x < input.width; ++x) {
        std::int64_t qx = static_cast<std::int64_t>(x * 256U), qy = static_cast<std::int64_t>(y * 256U);
        for (std::uint64_t step = 0U; step < steps; ++step) {
            const auto sx = resolve_logical_index(floor_div(qx, 256), input.width, boundary);
            const auto sy = resolve_logical_index(floor_div(qy, 256), input.height, boundary);
            if (!sx || !sy) break;
            const auto& gradient = field[static_cast<std::size_t>((*sy / scale) * columns + *sx / scale)];
            std::int64_t dx = gradient.x, dy = gradient.y;
            const auto magnitude = std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
            if (magnitude < static_cast<std::int64_t>(threshold * 4U)) break;
            if (mode == "tangent") { const auto previous_x = dx; dx = -dy; dy = previous_x; }
            else if (mode == "saddle") dy = -dy;
            qx += (dx * step_pixels * 256) / 1020;
            qy += (dy * step_pixels * 256) / 1020;
        }
        const auto sx = resolve_logical_index(floor_div(qx, 256), input.width, boundary);
        const auto sy = resolve_logical_index(floor_div(qy, 256), input.height, boundary);
        const auto p = pixel_offset(input, x, y);
        for (std::size_t c = 0U; c < 4U; ++c) output.bytes[p + c] = sx && sy ? input.bytes[pixel_offset(input, *sx, *sy) + c] : 0U;
    }
    apply_mask(input, output, mask, seed, instance.instance_id);
    return std::nullopt;
}

ParameterDescriptor ranged_u(const char* name, const std::uint64_t low, const std::uint64_t high) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::unsigned_range;
    metadata.unsigned_min = low; metadata.unsigned_max = high;
    return {name, ParameterKind::unsigned_integer, true, std::move(metadata)};
}
ParameterDescriptor ranged_i(const char* name, const std::int64_t low, const std::int64_t high) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::signed_range;
    metadata.signed_min = low; metadata.signed_max = high;
    return {name, ParameterKind::signed_integer, true, std::move(metadata)};
}
ParameterDescriptor choice(const char* name, std::vector<std::string> values) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::choice;
    metadata.choices = std::move(values);
    return {name, ParameterKind::text, true, std::move(metadata)};
}
ParameterDescriptor toggle(const char* name) {
    MutationMetadata metadata;
    metadata.domain = MutationDomain::toggle;
    return {name, ParameterKind::boolean, true, std::move(metadata)};
}
ParameterDescriptor boundary_parameter() { return choice("boundary", {"wrap", "clamp", "fill"}); }
void register_masked(FaultRegistry& registry, const char* type, std::vector<ParameterDescriptor> parameters, const OperatorExecutor executor) {
    parameters.push_back(choice("mask_mode", {"all", "none", "left", "top", "checker", "luma", "bitplane", "noise", "ellipse"}));
    parameters.push_back(ranged_u("mask_threshold", 0U, 255U));
    parameters.push_back(ranged_u("mask_scale", 1U, 256U));
    parameters.push_back(toggle("mask_invert"));
    OperatorDescriptor descriptor{type, 1U, 1U, std::move(parameters)};
    descriptor.minimum_topology_mutation_policy = 2U;
    std::string error;
    if (!registry.register_operator(std::move(descriptor), executor, &error)) throw std::runtime_error("failed to register wave2 structural fault: " + error);
}

}  // namespace

void register_renaissance_wave2_structural(FaultRegistry& registry) {
    register_masked(registry, kFaultWaveletBands, {
        ranged_u("levels", 1U, 6U), choice("routing", {"identity", "cycle", "coarse"}),
        choice("bands", {"all", "horizontal", "vertical", "diagonal"}), choice("active_levels", {"all", "finest", "coarsest"}),
        ranged_i("phase_x", -64, 64), ranged_i("phase_y", -64, 64), ranged_u("quant_step", 1U, 1024U), ranged_i("gain_256", -1024, 1024)}, wavelet_bands);
    register_masked(registry, kFaultScanPredictor, {
        choice("encode_filter", {"none", "sub", "up", "average", "paeth"}), choice("decode_filter", {"none", "sub", "up", "average", "paeth"}),
        ranged_u("decode_bpp", 1U, 8U), ranged_u("residual_xor", 0U, 255U), ranged_u("restart_rows", 0U, 256U),
        choice("scan_order", {"forward", "serpentine"})}, scan_predictor);
    register_masked(registry, kFaultChromaReconstruction, {
        ranged_u("block_width", 1U, 32U), ranged_u("block_height", 1U, 32U),
        ranged_i("co_dx", -256, 256), ranged_i("co_dy", -256, 256), ranged_i("cg_dx", -256, 256), ranged_i("cg_dy", -256, 256),
        choice("plane_order", {"normal", "swap", "co-as-y", "cg-as-y"}), ranged_u("chroma_quant", 1U, 256U),
        ranged_i("chroma_gain_256", -1024, 1024), choice("reconstruction", {"nearest", "linear"}), boundary_parameter()}, chroma_reconstruction);
    register_masked(registry, kFaultContourAdvection, {
        ranged_u("field_scale", 1U, 64U), ranged_u("steps", 1U, 16U), ranged_i("step_pixels", -128, 128),
        choice("mode", {"normal", "tangent", "saddle"}), ranged_u("threshold", 0U, 255U),
        choice("field_channel", {"luma", "red", "green", "blue"}), boundary_parameter()}, contour_advection);
}

std::optional<OperatorInstance> make_renaissance_wave2_structural_operator(const std::string_view type_id, const InstanceId instance_id) {
    OperatorInstance instance;
    instance.instance_id = instance_id;
    instance.type_id = std::string{type_id};
    instance.parameters = {{"mask_mode", std::string{"all"}}, {"mask_threshold", std::uint64_t{127U}},
                           {"mask_scale", std::uint64_t{16U}}, {"mask_invert", false}};
    const auto add = [&](const std::initializer_list<std::pair<const char*, ParameterValue>> values) {
        for (const auto& value : values) instance.parameters.emplace(value.first, value.second);
    };
    using U = std::uint64_t; using I = std::int64_t; using S = std::string;
    if (type_id == kFaultWaveletBands) {
        add({{"levels", U{4}}, {"routing", S{"cycle"}}, {"bands", S{"all"}}, {"active_levels", S{"all"}},
             {"phase_x", I{1}}, {"phase_y", I{0}}, {"quant_step", U{3}}, {"gain_256", I{384}}});
    } else if (type_id == kFaultScanPredictor) {
        add({{"encode_filter", S{"paeth"}}, {"decode_filter", S{"up"}}, {"decode_bpp", U{4}},
             {"residual_xor", U{0}}, {"restart_rows", U{16}}, {"scan_order", S{"serpentine"}}});
    } else if (type_id == kFaultChromaReconstruction) {
        add({{"block_width", U{8}}, {"block_height", U{2}}, {"co_dx", I{12}}, {"co_dy", I{0}}, {"cg_dx", I{-7}}, {"cg_dy", I{3}},
             {"plane_order", S{"swap"}}, {"chroma_quant", U{4}}, {"chroma_gain_256", I{320}},
             {"reconstruction", S{"linear"}}, {"boundary", S{"wrap"}}});
    } else if (type_id == kFaultContourAdvection) {
        add({{"field_scale", U{2}}, {"steps", U{8}}, {"step_pixels", I{18}}, {"mode", S{"tangent"}},
             {"threshold", U{8}}, {"field_channel", S{"luma"}}, {"boundary", S{"wrap"}}});
    } else return std::nullopt;
    return instance;
}

}  // namespace faultmine::core
