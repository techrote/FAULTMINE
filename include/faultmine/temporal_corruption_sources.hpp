#pragma once

#include "faultmine/determinism.hpp"
#include "faultmine/image.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {

// Original integer-authored study inputs, separate from frozen source-lab v1.
struct TemporalCorruptionSourceSpec {
    std::string family{"vault"};
    std::uint32_t width{384U}, height{256U};
    RootSeed seed{20261208U};
};
[[nodiscard]] std::vector<std::string_view> temporal_corruption_source_families();
[[nodiscard]] ImageCreateResult generate_temporal_corruption_source(
    const TemporalCorruptionSourceSpec& spec);
[[nodiscard]] std::string serialize_temporal_corruption_source(
    const TemporalCorruptionSourceSpec& spec);

}  // namespace faultmine::core
