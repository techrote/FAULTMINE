// Developer-only probe: compile the same file against old/new core objects.
// Memory/time measurements are nonsemantic and never affect a source hash.
#include "faultmine/image.hpp"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    const std::string_view mode{argv[1]};
    if (mode != "baseline" && mode != "hash") return 2;
    const auto dimension = [](const std::string_view text, std::uint32_t& value) {
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
        return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && value != 0U;
    };
    std::uint32_t width{}, height{};
    if (!dimension(argv[2], width) || !dimension(argv[3], height)) return 2;
    const auto size = faultmine::core::canonical_rgba8_byte_size(width, height);
    if (!size || *size > 64U * 1024U * 1024U) return 2;
    auto made = faultmine::core::make_rgba8_image(width, height);
    if (!made.ok()) return 3;
    for (std::size_t i = 0U; i < made.image->bytes.size(); ++i) made.image->bytes[i] = static_cast<std::uint8_t>(i & 255U);
    const auto begin = std::chrono::steady_clock::now();
    const auto identity = mode == "hash" ? faultmine::core::source_identity_hex(*made.image) : std::string{};
    const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    std::cout << "{\"mode\":\"" << mode << "\",\"width\":" << width << ",\"height\":" << height
        << ",\"bytes\":" << made.image->bytes.size() << ",\"identity\":\"" << identity
        << "\",\"hash_ms\":" << elapsed << ",\"last_byte\":" << static_cast<unsigned>(made.image->bytes.back()) << "}\n";
}
