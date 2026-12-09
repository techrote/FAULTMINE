#pragma once
#include "faultmine/genome.hpp"
#include <cstdint>
#include <string_view>

namespace faultmine::core {
// Curated experimental edition 2; call only when the caller explicitly selects
// that edition. Ordinals are zero-based positions in the 20-study catalogue.
// This edits existing parameters only, preserving seed, IDs and stack topology.
[[nodiscard]] Genome refine_temporal_corruption_study(
    Genome genome, std::uint64_t ordinal, unsigned phase);
// Returned replacements are static literals; otherwise the supplied view is
// returned unchanged. These helpers do not change source-generator contracts.
[[nodiscard]] std::string_view refined_temporal_source_family(
    std::uint64_t ordinal, std::string_view original) noexcept;
[[nodiscard]] std::string_view refined_temporal_study_name(
    std::uint64_t ordinal, std::string_view original) noexcept;
} // namespace faultmine::core

