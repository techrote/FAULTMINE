#include "faultmine/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace faultmine::core {
namespace {

constexpr std::array<std::uint32_t, 64> kRoundConstants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U,
    0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
    0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U,
    0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U,
    0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
    0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
    0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU,
    0x5b9cca4fU, 0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

[[nodiscard]] constexpr std::uint32_t rotate_right(const std::uint32_t value, const unsigned shift) noexcept {
    return (value >> shift) | (value << (32U - shift));
}

// Independent block path for segmented hashing. The accepted one-shot
// implementation below remains verbatim as an equivalence baseline.
void compress_segment_block(const std::span<const std::uint8_t, 64U> block,
    std::array<std::uint32_t, 8U>& state) noexcept {
    std::array<std::uint32_t, 64U> words{};
    for (std::size_t index = 0U; index < 16U; ++index) {
        const std::size_t offset = index * 4U;
        words[index] = (static_cast<std::uint32_t>(block[offset]) << 24U) |
            (static_cast<std::uint32_t>(block[offset + 1U]) << 16U) |
            (static_cast<std::uint32_t>(block[offset + 2U]) << 8U) |
            static_cast<std::uint32_t>(block[offset + 3U]);
    }
    for (std::size_t index = 16U; index < words.size(); ++index) {
        const auto s0 = rotate_right(words[index - 15U], 7U) ^ rotate_right(words[index - 15U], 18U) ^ (words[index - 15U] >> 3U);
        const auto s1 = rotate_right(words[index - 2U], 17U) ^ rotate_right(words[index - 2U], 19U) ^ (words[index - 2U] >> 10U);
        words[index] = words[index - 16U] + s0 + words[index - 7U] + s1;
    }
    auto a = state[0U], b = state[1U], c = state[2U], d = state[3U];
    auto e = state[4U], f = state[5U], g = state[6U], h = state[7U];
    for (std::size_t round = 0U; round < words.size(); ++round) {
        const auto sigma1 = rotate_right(e, 6U) ^ rotate_right(e, 11U) ^ rotate_right(e, 25U);
        const auto choose = (e & f) ^ ((~e) & g);
        const auto t1 = h + sigma1 + choose + kRoundConstants[round] + words[round];
        const auto sigma0 = rotate_right(a, 2U) ^ rotate_right(a, 13U) ^ rotate_right(a, 22U);
        const auto majority = (a & b) ^ (a & c) ^ (b & c);
        const auto t2 = sigma0 + majority;
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    state[0U] += a; state[1U] += b; state[2U] += c; state[3U] += d;
    state[4U] += e; state[5U] += f; state[6U] += g; state[7U] += h;
}

}  // namespace

Sha256Digest sha256(const std::span<const std::uint8_t> bytes) {
    std::vector<std::uint8_t> message(bytes.begin(), bytes.end());
    const std::uint64_t bit_length = static_cast<std::uint64_t>(message.size()) * 8ULL;

    message.push_back(0x80U);
    while ((message.size() % 64U) != 56U) {
        message.push_back(0U);
    }

    for (int shift = 56; shift >= 0; shift -= 8) {
        message.push_back(static_cast<std::uint8_t>((bit_length >> static_cast<unsigned>(shift)) & 0xffU));
    }

    std::array<std::uint32_t, 8> state{
        0x6a09e667U,
        0xbb67ae85U,
        0x3c6ef372U,
        0xa54ff53aU,
        0x510e527fU,
        0x9b05688cU,
        0x1f83d9abU,
        0x5be0cd19U};

    for (std::size_t chunk = 0; chunk < message.size(); chunk += 64U) {
        std::array<std::uint32_t, 64> words{};
        for (std::size_t index = 0; index < 16U; ++index) {
            const std::size_t offset = chunk + (index * 4U);
            words[index] =
                (static_cast<std::uint32_t>(message[offset]) << 24U) |
                (static_cast<std::uint32_t>(message[offset + 1U]) << 16U) |
                (static_cast<std::uint32_t>(message[offset + 2U]) << 8U) |
                static_cast<std::uint32_t>(message[offset + 3U]);
        }

        for (std::size_t index = 16U; index < words.size(); ++index) {
            const std::uint32_t s0 =
                rotate_right(words[index - 15U], 7U) ^
                rotate_right(words[index - 15U], 18U) ^
                (words[index - 15U] >> 3U);
            const std::uint32_t s1 =
                rotate_right(words[index - 2U], 17U) ^
                rotate_right(words[index - 2U], 19U) ^
                (words[index - 2U] >> 10U);
            words[index] = words[index - 16U] + s0 + words[index - 7U] + s1;
        }

        std::uint32_t a = state[0];
        std::uint32_t b = state[1];
        std::uint32_t c = state[2];
        std::uint32_t d = state[3];
        std::uint32_t e = state[4];
        std::uint32_t f = state[5];
        std::uint32_t g = state[6];
        std::uint32_t h = state[7];

        for (std::size_t round = 0; round < 64U; ++round) {
            const std::uint32_t sigma1 =
                rotate_right(e, 6U) ^ rotate_right(e, 11U) ^ rotate_right(e, 25U);
            const std::uint32_t choose = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = h + sigma1 + choose + kRoundConstants[round] + words[round];
            const std::uint32_t sigma0 =
                rotate_right(a, 2U) ^ rotate_right(a, 13U) ^ rotate_right(a, 22U);
            const std::uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = sigma0 + majority;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }

    Sha256Digest digest{};
    for (std::size_t index = 0; index < state.size(); ++index) {
        digest[(index * 4U)] = static_cast<std::uint8_t>((state[index] >> 24U) & 0xffU);
        digest[(index * 4U) + 1U] = static_cast<std::uint8_t>((state[index] >> 16U) & 0xffU);
        digest[(index * 4U) + 2U] = static_cast<std::uint8_t>((state[index] >> 8U) & 0xffU);
        digest[(index * 4U) + 3U] = static_cast<std::uint8_t>(state[index] & 0xffU);
    }
    return digest;
}

Sha256Digest sha256(const std::string_view bytes) {
    const auto* data = reinterpret_cast<const std::uint8_t*>(bytes.data());
    return sha256(std::span<const std::uint8_t>{data, bytes.size()});
}

std::string digest_to_hex(const Sha256Digest& digest) {
    constexpr char kHexDigits[] = "0123456789abcdef";
    std::string text;
    text.resize(digest.size() * 2U);
    for (std::size_t index = 0; index < digest.size(); ++index) {
        text[index * 2U] = kHexDigits[(digest[index] >> 4U) & 0x0fU];
        text[(index * 2U) + 1U] = kHexDigits[digest[index] & 0x0fU];
    }
    return text;
}

std::string sha256_hex(const std::span<const std::uint8_t> bytes) {
    return digest_to_hex(sha256(bytes));
}

std::string sha256_hex(const std::string_view bytes) {
    return digest_to_hex(sha256(bytes));
}

Sha256Digest sha256_segments(const std::span<const std::span<const std::uint8_t>> segments) {
    constexpr auto maximum_bytes = std::numeric_limits<std::uint64_t>::max() / 8U;
    std::uint64_t total_bytes{};
    for (const auto segment : segments) {
        if (segment.size() > maximum_bytes - total_bytes) {
            throw std::length_error("segmented SHA-256 input exceeds unsigned64 bit-length domain");
        }
        total_bytes += static_cast<std::uint64_t>(segment.size());
    }
    std::array<std::uint32_t, 8U> state{
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
    std::array<std::uint8_t, 64U> staging{};
    std::size_t buffered{};
    for (auto remaining : segments) {
        if (remaining.empty()) continue;
        if (buffered != 0U) {
            const auto count = std::min(staging.size() - buffered, remaining.size());
            std::copy_n(remaining.begin(), count, staging.begin() + static_cast<std::ptrdiff_t>(buffered));
            buffered += count; remaining = remaining.subspan(count);
            if (buffered == staging.size()) { compress_segment_block(staging, state); buffered = 0U; }
        }
        while (remaining.size() >= staging.size()) {
            compress_segment_block(std::span<const std::uint8_t, 64U>{remaining.data(), 64U}, state);
            remaining = remaining.subspan(64U);
        }
        if (!remaining.empty()) {
            std::copy(remaining.begin(), remaining.end(), staging.begin());
            buffered = remaining.size();
        }
    }
    staging[buffered++] = 0x80U;
    std::fill(staging.begin() + static_cast<std::ptrdiff_t>(buffered), staging.end(), std::uint8_t{0U});
    if (buffered > 56U) { compress_segment_block(staging, state); staging.fill(0U); }
    const auto bits = total_bytes * 8U;
    for (unsigned i = 0U; i < 8U; ++i) {
        staging[56U + i] = static_cast<std::uint8_t>((bits >> ((7U - i) * 8U)) & 0xffU);
    }
    compress_segment_block(staging, state);
    Sha256Digest digest{};
    for (std::size_t index = 0U; index < state.size(); ++index) {
        digest[index * 4U] = static_cast<std::uint8_t>(state[index] >> 24U);
        digest[index * 4U + 1U] = static_cast<std::uint8_t>(state[index] >> 16U);
        digest[index * 4U + 2U] = static_cast<std::uint8_t>(state[index] >> 8U);
        digest[index * 4U + 3U] = static_cast<std::uint8_t>(state[index]);
    }
    return digest;
}

}  // namespace faultmine::core
