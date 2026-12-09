#pragma once
#include "faultmine/pipeline.hpp"
#include <optional>
#include <string_view>
#include <vector>
namespace faultmine::core {
inline constexpr std::uint32_t kFaultRenaissanceVersion=1;
[[nodiscard]] std::optional<OperatorInstance> make_renaissance_operator(std::string_view type,InstanceId id);
[[nodiscard]] std::vector<std::string_view> fault_macro_names();
// Macro names are authoring conveniences; returns a full ordinary typed genome.
[[nodiscard]] std::optional<Genome> expand_fault_macro(std::string_view name,RootSeed seed);
}
