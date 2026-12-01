#pragma once

#include "faultmine/image.hpp"
#include "faultmine/mutation.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {

// Additive research contracts; FM-014 descriptor v1 and FM-009/FM-010 policies
// remain unchanged for existing projects.
inline constexpr std::uint32_t kPhenotypeDescriptorVersion = 1U;
inline constexpr std::size_t kPhenotypeDimensions = 48U;
inline constexpr std::size_t kPhenotypeDistanceGroups = 8U;
inline constexpr std::uint32_t kExplorationPolicyVersion = 1U;
inline constexpr std::size_t kMaximumPhenotypePopulation = 4096U;
inline constexpr std::size_t kMaximumTrajectoryPoints = 256U;

struct PhenotypeDescriptor {
    std::uint32_t version{kPhenotypeDescriptorVersion};
    bool has_temporal_reference{};
    std::array<std::uint32_t, kPhenotypeDimensions> values{};
    bool operator==(const PhenotypeDescriptor&) const = default;
};
struct PhenotypeResult {
    std::optional<PhenotypeDescriptor> descriptor;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return descriptor.has_value() && error.empty(); }
};
// previous is an explicit same-size reference, never implicit session history.
[[nodiscard]] PhenotypeResult describe_phenotype(
    const ImageBuffer& image, const ImageBuffer* previous = nullptr);
[[nodiscard]] std::string_view phenotype_feature_name(std::size_t index) noexcept;
[[nodiscard]] std::string_view phenotype_distance_group_name(std::size_t index) noexcept;
struct PhenotypeWeights {
    // luminance, colour, layout, edges, channels, symmetry, texture, temporal.
    // Each weight is 0..1024; this is diversity, never aesthetic scoring.
    std::array<std::uint32_t, kPhenotypeDistanceGroups> values{1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U};
};
struct PhenotypeDistance {
    std::array<std::uint32_t, kPhenotypeDistanceGroups> components{};
    std::uint64_t weighted_total{};
};
[[nodiscard]] std::optional<PhenotypeDistance> phenotype_distance(
    const PhenotypeDescriptor& left, const PhenotypeDescriptor& right,
    const PhenotypeWeights& weights = {}) noexcept;
enum class PhenotypeAxis : std::uint8_t {
    brightness, edge_energy, colour_separation, spatial_variation,
    asymmetry, block_seams, temporal_change,
};
[[nodiscard]] std::string_view phenotype_axis_name(PhenotypeAxis axis) noexcept;
[[nodiscard]] std::optional<std::array<std::uint32_t, 2U>> project_phenotype(
    const PhenotypeDescriptor& descriptor,
    PhenotypeAxis x = PhenotypeAxis::edge_energy,
    PhenotypeAxis y = PhenotypeAxis::colour_separation) noexcept;
struct PhenotypeSpecimen {
    std::uint64_t ordinal{};
    std::string genome_identity;
    std::string pixel_identity;
    PhenotypeDescriptor descriptor;
};
struct NoveltySelection {
    // Input indices, ordered by farthest-point selection; exact pixels dedupe.
    std::vector<std::size_t> indices;
    std::vector<std::uint64_t> entry_distances;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};
[[nodiscard]] NoveltySelection select_phenotype_novelty(
    std::span<const PhenotypeSpecimen> population,
    std::size_t count, const PhenotypeWeights& weights = {},
    std::span<const PhenotypeDescriptor> archive = {});

enum class GeneFamily : std::uint8_t { all, structure, representation, colour, temporal, mask };
[[nodiscard]] std::string_view gene_family_name(GeneFamily family) noexcept;
[[nodiscard]] std::optional<GeneFamily> parse_gene_family(std::string_view name) noexcept;
[[nodiscard]] GeneFamily operator_gene_family(std::string_view type_id) noexcept;
[[nodiscard]] GeneFamily parameter_gene_family(
    std::string_view type_id, std::string_view parameter_name) noexcept;
struct ExcavationRequest {
    RootSeed seed{};
    std::uint64_t ordinal{};
    MutationRadius radius{MutationRadius::low};
    GeneFamily family{GeneFamily::all};
    // -1 decreasing numeric genes, 0 typed mutation, +1 increasing numeric.
    // Directional requests preserve all nonnumeric genes.
    int direction{};
    MutationLocks locks;
};
struct MorphRequest {
    std::uint32_t numerator{};
    std::uint32_t denominator{1U};
    MutationLocks locks;
};
struct FamilyCrossoverRequest {
    // Copy this family from the second ordered parent onto the first scaffold.
    GeneFamily family{GeneFamily::structure};
    MutationLocks locks;
};
struct ExplorationRecord {
    std::uint32_t policy_version{kExplorationPolicyVersion};
    std::string operation;
    std::vector<std::string> ordered_parent_identities;
    std::string result_genome_identity;
    RootSeed seed{};
    std::uint64_t ordinal{};
    MutationRadius radius{MutationRadius::low};
    GeneFamily family{GeneFamily::all};
    int direction{};
    std::uint32_t numerator{};
    std::uint32_t denominator{1U};
    MutationLocks locks;
};
struct ExplorationResult {
    std::optional<Genome> genome;
    ExplorationRecord record;
    bool changed{};
    std::string no_change_reason;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return genome.has_value() && error.empty(); }
};
// Topology/root seed remain the parent's exact scaffold.
[[nodiscard]] ExplorationResult excavate_genome(
    const Genome& parent, const OperatorRegistry& registry, const ExcavationRequest& request);
// Compatible: equal ordered type/version/instance IDs and parameter keys.
// Ranged numeric genes interpolate rationally; all other genes/enabled flags
// switch at halfway. Primary locks/root seed take precedence.
[[nodiscard]] ExplorationResult morph_genomes(
    const Genome& first, const Genome& second, const OperatorRegistry& registry,
    const MorphRequest& request);
[[nodiscard]] ExplorationResult crossover_gene_family(
    const Genome& first, const Genome& second, const OperatorRegistry& registry,
    const FamilyCrossoverRequest& request);
struct TrajectoryResult {
    std::vector<ExplorationResult> points;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};
// Morph point k uses k/(count-1). Independent excavation ordinal = begin+k;
// expanding walks low -> medium -> high in equal integer thirds.
[[nodiscard]] TrajectoryResult morph_trajectory(
    const Genome& first, const Genome& second, const OperatorRegistry& registry,
    std::size_t count, const MutationLocks& locks = {});
[[nodiscard]] TrajectoryResult excavation_trajectory(
    const Genome& parent, const OperatorRegistry& registry,
    ExcavationRequest request, std::size_t count, bool expanding = true);
[[nodiscard]] std::string serialize_exploration_record(const ExplorationRecord& record);
struct ExplorationRecordParseResult {
    std::optional<ExplorationRecord> record;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return record.has_value() && error.empty(); }
};
[[nodiscard]] ExplorationRecordParseResult parse_exploration_record(std::string_view text);
[[nodiscard]] ExplorationResult replay_exploration(
    const ExplorationRecord& record, std::span<const Genome> ordered_parents,
    const OperatorRegistry& registry);

}  // namespace faultmine::core
