#pragma once

#include "faultmine/pipeline.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace faultmine::core {
inline constexpr char kFaultAddressFracture[] = "fault.address-fracture";
inline constexpr char kFaultBitplaneCoupling[] = "fault.bitplane-coupling";
inline constexpr char kFaultErasureReconstruction[] = "fault.erasure-reconstruction";
inline constexpr std::uint64_t kMaximumCorruptionStructuralPixels = 4ULL * 1024ULL * 1024ULL;
inline constexpr std::uint64_t kMaximumCorruptionStructuralVisits = 64ULL * 1024ULL * 1024ULL;

struct TemporalCorruptionStructuralCost {
    std::size_t output_bytes{};
    std::size_t scratch_bytes{};
    std::uint64_t bounded_visits{};
};
// Validates before image-sized allocation. Payloads include ordinary output
// and private maps; borrowed input, pipeline state, allocator bookkeeping and
// less than 1 KiB of fixed local objects are separate from these payloads.
[[nodiscard]] std::optional<std::string> estimate_temporal_corruption_structural_cost(
    const ImageBuffer& input, const OperatorInstance& instance,
    TemporalCorruptionStructuralCost& cost);

// Additive operator-v1 contracts. New topology requires policy 3; historical
// policy-1/2 populations and every existing operator meaning remain unchanged.
void register_temporal_corruption_structural(FaultRegistry& registry);
// Defaults are ordinary persisted parameters. No seed or ID is invented.
[[nodiscard]] std::optional<OperatorInstance> make_temporal_corruption_structural_operator(
    std::string_view type_id, InstanceId instance_id);
}  // namespace faultmine::core
