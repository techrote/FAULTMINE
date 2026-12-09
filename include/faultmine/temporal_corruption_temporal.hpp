#pragma once
#include "faultmine/pipeline.hpp"
#include <optional>
#include <string_view>

namespace faultmine::core {
inline constexpr char kFaultExcitableFracture[] = "temporal.excitable-fracture";
inline constexpr char kFaultMemoryReconstruction[] = "temporal.memory-reconstruction";
// New type-version 1 experiments, topology insertion policy 3 only.
void register_temporal_corruption_temporal(FaultRegistry& registry);
[[nodiscard]] std::optional<OperatorInstance> make_temporal_corruption_temporal_operator(
    std::string_view type_id, InstanceId instance_id);
}  // namespace faultmine::core
