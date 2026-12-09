#pragma once
#include "faultmine/genome.hpp"
#include <optional>
#include <string_view>
#include <vector>
namespace faultmine::core {
// Separate catalogue: the R1 foundry macro order and output remain frozen.
[[nodiscard]] std::vector<std::string_view> wave2_macro_names();
[[nodiscard]] std::optional<Genome> expand_wave2_macro(std::string_view name, RootSeed seed);
}
