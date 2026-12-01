#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace faultmine::core {

using Sha256Digest = std::array<std::uint8_t, 32>;

[[nodiscard]] Sha256Digest sha256(std::span<const std::uint8_t> bytes);
[[nodiscard]] Sha256Digest sha256(std::string_view bytes);
// Same SHA-256 bytes as concatenating the ordered spans, with fixed staging
// storage rather than an input-sized allocation. Empty segments are neutral.
// Throws length_error before reading input if total bytes exceed SHA-256's
// unsigned64 bit-length domain. Existing one-shot implementations stay intact.
[[nodiscard]] Sha256Digest sha256_segments(
    std::span<const std::span<const std::uint8_t>> segments);
[[nodiscard]] std::string sha256_hex(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::string sha256_hex(std::string_view bytes);
[[nodiscard]] std::string digest_to_hex(const Sha256Digest& digest);

}  // namespace faultmine::core
