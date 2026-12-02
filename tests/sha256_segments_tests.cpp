#include "faultmine/image.hpp"
#include "faultmine/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
int failures{};
void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
std::vector<std::uint8_t> bytes(const std::string_view text) {
    return {text.begin(), text.end()};
}
std::uint64_t next_random(std::uint64_t& state) noexcept {
    state ^= state << 13U; state ^= state >> 7U; state ^= state << 17U; return state;
}
std::string segmented(const std::span<const std::uint8_t> input) {
    const std::array<std::span<const std::uint8_t>, 1U> spans{input};
    return digest_to_hex(sha256_segments(spans));
}

void test_known_answers() {
    const std::array<std::pair<std::string_view, std::string_view>, 3U> cases{{
        {"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
        {"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
        {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"}
    }};
    for (const auto& [message, expected] : cases) {
        const auto input = bytes(message);
        expect(segmented(input) == expected && sha256_hex(input) == expected, "segmented and accepted one-shot paths match published SHA-256 answers");
        std::vector<std::span<const std::uint8_t>> spans{std::span<const std::uint8_t>{}};
        for (std::size_t i = 0U; i < input.size(); ++i) {
            spans.push_back(std::span<const std::uint8_t>{input}.subspan(i, 1U)); spans.push_back({});
        }
        expect(digest_to_hex(sha256_segments(spans)) == expected, "one-byte segments and null empty segments preserve known answer");
    }
    expect(digest_to_hex(sha256_segments({})) == cases[0U].second, "zero segments hash the empty byte string");
    const std::array<std::span<const std::uint8_t>, 7U> empty{};
    expect(digest_to_hex(sha256_segments(empty)) == cases[0U].second, "multiple empty spans have no hidden framing bytes");
    const std::vector<std::uint8_t> million(1000000U, static_cast<std::uint8_t>('a'));
    expect(segmented(million) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
        "million-byte known answer exercises long direct blocks and final length");
}

void test_padding_and_splits() {
    std::vector<std::uint8_t> input(8193U);
    std::uint64_t random = 0x19a45ed27b83c601ULL;
    for (auto& value : input) value = static_cast<std::uint8_t>(next_random(random) & 255U);
    for (std::size_t length = 0U; length <= 193U; ++length) {
        const auto range = std::span<const std::uint8_t>{input}.first(length); const auto expected = sha256(range);
        for (std::size_t split = 0U; split <= length; ++split) {
            const std::array<std::span<const std::uint8_t>, 5U> spans{{{}, range.first(split), {}, range.subspan(split), {}}};
            expect(sha256_segments(spans) == expected, "every two-part split through three block/padding boundaries matches accepted path");
        }
    }
    const std::array<std::size_t, 21U> lengths{1U, 2U, 7U, 31U, 54U, 55U, 56U, 57U, 63U, 64U, 65U,
        119U, 120U, 127U, 128U, 129U, 255U, 256U, 1024U, 8192U, 8193U};
    for (const auto length : lengths) {
        const auto range = std::span<const std::uint8_t>{input}.first(length); const auto expected = sha256(range);
        for (std::size_t trial = 0U; trial < 32U; ++trial) {
            std::vector<std::span<const std::uint8_t>> spans;
            std::size_t cursor{};
            while (cursor < length) {
                const auto count = std::min(length - cursor, static_cast<std::size_t>(next_random(random) % 91U) + 1U);
                spans.push_back({}); spans.push_back(range.subspan(cursor, count)); cursor += count;
            }
            spans.push_back({}); expect(sha256_segments(spans) == expected, "deterministically randomized segment shapes match one-shot independent baseline");
        }
    }
    const auto a = bytes("abc"), b = bytes("def");
    const std::array<std::span<const std::uint8_t>, 2U> forwards{a, b}, backwards{b, a};
    expect(digest_to_hex(sha256_segments(forwards)) == sha256_hex("abcdef") &&
        digest_to_hex(sha256_segments(backwards)) == sha256_hex("defabc") && sha256_segments(forwards) != sha256_segments(backwards),
        "ordered spans concatenate without length framing and preserve source order");
}

std::string old_source_identity(const ImageBuffer& image) {
    auto material = bytes("FAULTMINE-SOURCE-RGBA8-v1");
    for (const auto dimension : {image.width, image.height}) {
        for (unsigned shift = 0U; shift < 32U; shift += 8U) material.push_back(static_cast<std::uint8_t>(dimension >> shift));
    }
    material.insert(material.end(), image.bytes.begin(), image.bytes.end());
    return sha256_hex(material);
}
ImageBuffer patterned_image(const std::uint32_t width, const std::uint32_t height) {
    auto made = make_rgba8_image(width, height);
    if (!made.ok()) throw std::runtime_error(made.error->message);
    for (std::size_t i = 0U; i < made.image->bytes.size(); ++i) made.image->bytes[i] = static_cast<std::uint8_t>(i & 255U);
    return std::move(*made.image);
}

void test_source_identity() {
    const std::array<std::uint8_t, 48U> legacy_pixels{
        10U,20U,30U,255U, 40U,50U,60U,255U, 70U,80U,90U,255U, 100U,110U,120U,255U,
        130U,140U,150U,255U, 160U,170U,180U,255U, 190U,200U,210U,255U, 220U,230U,240U,255U,
        1U,2U,3U,255U, 4U,5U,6U,255U, 7U,8U,9U,255U, 11U,12U,13U,255U};
    const auto legacy = make_rgba8_image(4U, 3U, legacy_pixels);
    expect(legacy.ok() && source_identity_hex(*legacy.image) == "c428aed50243cec1d9847a3d677577caba1a4999068cfa6f22e91c178a04a6b8",
        "accepted FM-003 normalized source golden remains byte-for-byte unchanged");
    for (std::uint32_t width = 1U; width <= 33U; ++width) {
        for (std::uint32_t height = 1U; height <= 7U; ++height) {
            const auto input = patterned_image(width, height);
            expect(source_identity_hex(input) == old_source_identity(input),
                "all source-domain/dimension/pixel segment boundaries preserve old canonical identity");
        }
    }
    const auto first = patterned_image(8U, 4U), rearranged = patterned_image(4U, 8U);
    expect(first.bytes == rearranged.bytes && source_identity_hex(first) != source_identity_hex(rearranged),
        "little-endian width/height remain semantic even with identical flattened bytes");
    auto alpha = first; alpha.bytes[3U] ^= 1U;
    expect(source_identity_hex(alpha) != source_identity_hex(first) && source_identity_hex(alpha) == old_source_identity(alpha),
        "straight alpha bytes retain their canonical identity contribution");
    auto malformed = first; malformed.row_stride += 4U; bool rejected{};
    try { (void)source_identity_hex(malformed); } catch (const std::invalid_argument&) { rejected = true; }
    expect(rejected, "invalid canonical source is rejected before segmented hashing");
    auto small = patterned_image(1U, 1U); small.bytes = {10U, 10U, 10U, 255U};
    expect(source_identity_hex(small) == "aa6013bed024b759eb8295ecb7d9fe03d964ed4ed1aa7a471ef251210afe6317",
        "existing score source identity vector remains unchanged");
    {
        const auto input = patterned_image(1920U, 1080U);
        expect(source_identity_hex(input) == "93b61cb2d8a302448f6f194aa5a49ab5aca03859db08193fdb7d3d63dbf19aff",
            "1080p normalized source matches independent Python/hashlib domain+LE-dimensions+pixels answer");
    }
    {
        const auto input = patterned_image(4096U, 4096U);
        expect(source_identity_hex(input) == "e02f3d22bc64b8514d661729a37e6b20dd4bdab383bdbb310000f59568efe375",
            "64 MiB normalized source matches independent Python/hashlib answer without input-sized hash copies");
    }
}

}  // namespace

int main() {
    try {
        test_known_answers(); test_padding_and_splits(); test_source_identity();
        if (failures != 0) return 1;
        std::cout << "FAULTMINE segmented SHA-256/source identity equivalence passed\n"; return 0;
    } catch (const std::exception& exception) {
        std::cerr << "ERROR: " << exception.what() << '\n'; return 2;
    }
}
