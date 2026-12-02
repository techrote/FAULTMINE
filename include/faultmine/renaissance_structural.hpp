#pragma once
#include "faultmine/pipeline.hpp"
#include <optional>
#include <string_view>

namespace faultmine::core {
inline constexpr char kFaultMortonTiles[] = "fault.morton-tiles";
inline constexpr char kFaultTileGeometry[] = "fault.tile-geometry";
inline constexpr char kFaultWindowAlias[] = "fault.window-alias";
inline constexpr char kFaultPixelWidth[] = "fault.pixel-width";
inline constexpr char kFaultFixedPointLanes[] = "fault.fixed-point-lanes";
inline constexpr char kFaultHadamardBlocks[] = "fault.hadamard-blocks";
inline constexpr char kFaultPredictiveResidual[] = "fault.predictive-residual";

// Additive operator-v1 contracts; existing operator meanings remain unchanged.
void register_renaissance_structural(FaultRegistry& registry);
// Executable starting values. Unknown type IDs return nullopt; IDs are supplied.
[[nodiscard]] std::optional<OperatorInstance> make_renaissance_structural_operator(
    std::string_view type_id, InstanceId instance_id);
}  // namespace faultmine::core
