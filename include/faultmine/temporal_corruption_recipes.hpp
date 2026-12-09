#pragma once

#include "faultmine/genome.hpp"

#include <optional>
#include <string_view>
#include <vector>

namespace faultmine::core {

// Explicit research compositions. This separate catalogue never changes the
// frozen R1/Wave2 macro order or historical mutation-selection populations.
[[nodiscard]] std::vector<std::string_view> temporal_corruption_macro_names();
[[nodiscard]] std::optional<Genome> expand_temporal_corruption_macro(
    std::string_view name, RootSeed seed);

}  // namespace faultmine::core
