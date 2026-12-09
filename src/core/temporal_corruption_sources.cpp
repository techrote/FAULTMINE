#include "faultmine/temporal_corruption_sources.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace faultmine::core {
namespace {
using Colour = std::array<std::uint32_t, 3U>;

std::uint32_t triangle(const std::uint32_t value, const std::uint32_t period) {
    const auto p = value % period;
    return std::min(p, period - p) * 512U / period;
}
Colour mix(const Colour a, const Colour b, const std::uint32_t amount) {
    Colour result{};
    for (std::size_t c = 0U; c < 3U; ++c) result[c] = (a[c] * (256U - amount) + b[c] * amount + 128U) / 256U;
    return result;
}
std::uint32_t distance(const std::uint32_t a, const std::uint32_t b) {
    return a > b ? a - b : b - a;
}
}  // namespace

std::vector<std::string_view> temporal_corruption_source_families() {
    return {"vault", "terraced-city", "tidal-contours", "woven-garden", "spectral-ramp"};
}

ImageCreateResult generate_temporal_corruption_source(const TemporalCorruptionSourceSpec& spec) {
    const auto families = temporal_corruption_source_families();
    if (std::find(families.begin(), families.end(), spec.family) == families.end()) {
        return {std::nullopt, ImageError{ImageErrorCode::invalid_dimensions, "unknown temporal study source family"}};
    }
    if (spec.width == 0U || spec.height == 0U || spec.width > 1024U || spec.height > 1024U) {
        return {std::nullopt, ImageError{ImageErrorCode::invalid_dimensions, "temporal study sources require dimensions in 1..1024"}};
    }
    auto created = make_rgba8_image(spec.width, spec.height);
    if (!created.ok()) return created;
    auto& image = *created.image;
    const auto phase = static_cast<std::uint32_t>(mix64(spec.seed.value) % 256U);
    constexpr Colour ink{9U, 17U, 29U}, teal{39U, 149U, 148U}, bone{230U, 218U, 173U};
    constexpr Colour rust{189U, 86U, 53U}, violet{103U, 73U, 123U}, pale{167U, 209U, 190U};
    for (std::uint32_t y = 0U; y < image.height; ++y) {
        const auto v = static_cast<std::uint32_t>(static_cast<std::uint64_t>(y) * 1024U / image.height);
        for (std::uint32_t x = 0U; x < image.width; ++x) {
            const auto u = static_cast<std::uint32_t>(static_cast<std::uint64_t>(x) * 1024U / image.width);
            Colour colour = mix(ink, teal, v / 8U);
            if (spec.family == "vault") {
                const auto dx = distance(u, 512U);
                const auto dy = distance(v, 496U);
                const auto radius2 = dx * dx + dy * dy;
                colour = mix(ink, violet, 48U + v / 12U);
                // Nested architectural arches, tapered columns and empty bays.
                if (v < 496U && radius2 < 228000U && radius2 > 36000U) {
                    const auto band = (radius2 / 12000U) % 7U;
                    colour = mix(teal, bone, 32U + band * 24U);
                    if (radius2 % 12000U < 1400U) colour = bone;
                }
                if (v >= 496U && dx > 176U && dx < 472U) {
                    const auto rib = (dx - 176U) % 56U;
                    colour = mix(teal, bone, 28U + rib * 3U);
                    if (rib < 5U) colour = pale;
                }
                if (dx < 112U && v > 280U && v < 864U) {
                    colour = mix(rust, bone, (v - 280U) * 256U / 584U);
                    if (distance(u % 64U, 32U) > 28U || v % 80U < 6U) colour = ink;
                }
                if (v > 896U) colour = mix(ink, teal, (u / 48U + v / 32U) % 2U ? 80U : 24U);
            } else if (spec.family == "terraced-city") {
                const auto col = u / 64U;
                const auto roof = 144U + static_cast<std::uint32_t>(mix64(spec.seed.value + col * 71U) % 8U) * 64U;
                colour = mix(ink, violet, v / 5U);
                if (v >= roof) {
                    colour = mix(teal, rust, (col % 5U) * 48U);
                    colour = mix(colour, ink, (u % 64U) * 2U);
                    if (u % 64U < 4U || (v - roof) % 64U < 4U) colour = bone;
                    if (u % 32U > 10U && u % 32U < 22U && v % 48U > 16U && v % 48U < 28U) colour = pale;
                }
                if (v > 864U && (u + v / 2U) % 160U < 9U) colour = rust;
            } else if (spec.family == "tidal-contours") {
                const auto a = triangle(u + phase + triangle(v, 512U), 384U);
                const auto b = triangle(v + triangle(u + phase, 640U), 448U);
                const auto field = (a * 3U + b * 2U + u / 8U + v / 16U) % 768U;
                colour = mix(ink, teal, std::min(256U, field / 2U));
                if (field > 384U) colour = mix(teal, rust, std::min(256U, field - 384U));
                if (field % 48U < 5U) colour = bone;
                if (field % 48U >= 5U && field % 48U < 9U) colour = ink;
            } else if (spec.family == "woven-garden") {
                const auto cellx = u / 128U, celly = v / 128U;
                const auto dx = distance(u % 128U, 64U), dy = distance(v % 128U, 64U);
                const auto ring = dx * dx + dy * dy;
                const auto tone = static_cast<std::uint32_t>(mix64(spec.seed.value + cellx + celly * 31U) % 192U);
                colour = mix(ink, violet, 40U);
                if (ring < 3400U) colour = mix(teal, rust, tone);
                if (ring > 2000U && ring < 2600U) colour = bone;
                if ((dx < 8U && dy < 52U) || (dy < 8U && dx < 52U)) colour = pale;
                if ((u + v + phase) % 256U < 5U) colour = rust;
            } else {
                // Analytic smooth gradient with a small geometric calibration
                // subject; corruption cannot hide behind random source texture.
                colour = mix(ink, teal, u / 4U);
                colour = mix(colour, bone, v / 5U);
                const auto dx = distance(u, 512U), dy = distance(v, 512U);
                const auto r2 = dx * dx + dy * dy;
                if (r2 > 70000U && r2 < 100000U) colour = rust;
                if (dx < 8U || dy < 8U) colour = pale;
                if (u > 80U && u < 272U && v > 688U && v < 880U) colour = violet;
            }
            const auto offset = (static_cast<std::size_t>(y) * image.width + x) * 4U;
            for (std::size_t c = 0U; c < 3U; ++c) image.bytes[offset + c] = static_cast<std::uint8_t>(colour[c]);
            image.bytes[offset + 3U] = 255U;
        }
    }
    return created;
}

std::string serialize_temporal_corruption_source(const TemporalCorruptionSourceSpec& spec) {
    return "{\"format\":\"faultmine-temporal-study-source\",\"version\":1,\"family\":\"" + spec.family +
        "\",\"width\":" + std::to_string(spec.width) + ",\"height\":" + std::to_string(spec.height) +
        ",\"seed\":\"" + spec.seed.to_string() + "\"}\n";
}

}  // namespace faultmine::core
