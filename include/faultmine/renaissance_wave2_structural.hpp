#pragma once

#include "faultmine/pipeline.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace faultmine::core {

inline constexpr char kFaultWaveletBands[] = "fault.wavelet-bands";
inline constexpr char kFaultScanPredictor[] = "fault.scan-predictor";
inline constexpr char kFaultChromaReconstruction[] = "fault.chroma-reconstruction";
inline constexpr char kFaultContourAdvection[] = "fault.contour-advection";

// Additive CPU operator-v1 contracts. Existing R1/v1 operators are untouched.
// Bounded scratch/work is checked before allocation; no hidden reduced render.
inline constexpr std::uint64_t kMaximumWave2StructuralPixels = 4ULL * 1024ULL * 1024ULL;

void register_renaissance_wave2_structural(FaultRegistry& registry);

// Returns explicit starting parameters and preserves the caller-supplied ID.
// All registered types require topology mutation policy 2. Unknown IDs return
// nullopt; this factory never samples entropy or mutates a genome implicitly.
[[nodiscard]] std::optional<OperatorInstance> make_renaissance_wave2_structural_operator(
    std::string_view type_id, InstanceId instance_id);

}  // namespace faultmine::core
