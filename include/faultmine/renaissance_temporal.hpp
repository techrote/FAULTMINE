#pragma once

#include "faultmine/pipeline.hpp"

#include <optional>
#include <string_view>

namespace faultmine::core {

inline constexpr char kFaultChannelTime[] = "temporal.channel-time";
inline constexpr char kFaultHistoryCombine[] = "temporal.history-combine";
inline constexpr char kFaultCodecPrediction[] = "temporal.codec-prediction";
inline constexpr char kFaultRasterSync[] = "temporal.raster-sync";
inline constexpr char kFaultMotionLattice[] = "temporal.motion-lattice";

// Additive operator type versions; pre-existing genomes and operator versions
// retain their canonical meaning. All arithmetic is integer and CPU-owned.
void register_renaissance_temporal(FaultRegistry& registry);

[[nodiscard]] std::optional<OperatorInstance> make_renaissance_temporal_operator(
    std::string_view type_id,
    InstanceId instance_id);

}  // namespace faultmine::core
