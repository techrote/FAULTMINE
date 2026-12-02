#pragma once
#include "faultmine/exploration.hpp"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {
inline constexpr std::uint32_t kExplorationCampaignVersion = 1U;
inline constexpr std::uint32_t kMaximumCampaignCandidates = 1024U;
inline constexpr std::uint32_t kMaximumCampaignEpochSize = 64U;
inline constexpr std::size_t kMaximumCampaignCheckpointBytes = 8U * 1024U * 1024U;
inline constexpr std::size_t kMaximumCampaignGenomeBytes = 16U * 1024U * 1024U;
// Reserved archive/lineage reference, never a mutation address.
inline constexpr std::uint64_t kCampaignAnchorOrdinal = std::numeric_limits<std::uint64_t>::max();

struct IlluminationGrid {
    PhenotypeAxis x_axis{PhenotypeAxis::edge_energy}, y_axis{PhenotypeAxis::colour_separation};
    std::uint32_t x_bins{8U}, y_bins{8U};
    std::uint32_t x_min{}, x_max{65535U}, y_min{}, y_max{65535U};
    bool operator==(const IlluminationGrid&) const = default;
};
struct IlluminationCell {
    std::uint32_t x{}, y{};
    std::uint64_t representative_ordinal{};
    // Normalized L1 distance to integer cell centre; geometry, never art quality.
    std::uint32_t representative_centre_distance{};
    std::vector<std::uint64_t> member_ordinals;
};
struct IlluminationArchive {
    IlluminationGrid grid;
    std::vector<IlluminationCell> cells; // Row-major nonempty cells.
    std::vector<std::uint64_t> duplicate_pixel_ordinals, unmapped_ordinals;
    std::size_t input_count{}, unique_pixel_count{};
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};
[[nodiscard]] std::optional<PhenotypeAxis> parse_phenotype_axis(std::string_view name) noexcept;
[[nodiscard]] IlluminationArchive illuminate_phenotypes(
    std::span<const PhenotypeSpecimen> population, const IlluminationGrid& grid = {});

enum class PhenotypeSearchMode : std::uint8_t { coverage, neighbour, directional };
[[nodiscard]] std::string_view phenotype_search_mode_name(PhenotypeSearchMode mode) noexcept;
[[nodiscard]] std::optional<PhenotypeSearchMode> parse_phenotype_search_mode(std::string_view name) noexcept;
struct PhenotypeConstraint {
    PhenotypeAxis axis{PhenotypeAxis::brightness};
    std::uint32_t minimum{}, maximum{65535U};
    bool operator==(const PhenotypeConstraint&) const = default;
};
struct PhenotypeSearchIntent {
    PhenotypeSearchMode mode{PhenotypeSearchMode::coverage};
    // Campaign start fills an absent reference with the anchor descriptor.
    std::optional<PhenotypeDescriptor> reference;
    PhenotypeWeights weights;
    std::optional<std::uint64_t> maximum_distance;
    PhenotypeAxis direction_axis{PhenotypeAxis::edge_energy};
    int direction{1}; // Phenotype direction; distinct from numeric gene direction.
    std::uint32_t minimum_progress{};
    std::vector<PhenotypeConstraint> constraints; // One interval per axis at most.
};
struct PhenotypeAssessment {
    bool admissible{};
    std::optional<PhenotypeDistance> distance;
    std::optional<std::int32_t> directional_progress;
    std::vector<PhenotypeAxis> failed_constraints;
    bool outside_neighbourhood{}, below_directional_progress{};
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};
[[nodiscard]] PhenotypeAssessment assess_phenotype(
    const PhenotypeDescriptor& descriptor, const PhenotypeSearchIntent& intent);
struct PhenotypeNeighbour {
    std::size_t input_index{};
    std::uint64_t ordinal{};
    PhenotypeAssessment assessment;
};
struct PhenotypeNeighbourResult {
    std::vector<PhenotypeNeighbour> neighbours;
    std::vector<std::uint64_t> rejected_ordinals;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};
// Neighbour: ascending distance. Directional: descending progress, then distance.
// Coverage: ordinal order. All ties are ordinal-stable.
[[nodiscard]] PhenotypeNeighbourResult query_phenotype_neighbours(
    std::span<const PhenotypeSpecimen> population,
    const PhenotypeSearchIntent& intent, std::size_t count);

struct ExplorationCampaignRequest {
    std::uint32_t policy_version{kExplorationCampaignVersion};
    std::string source_identity;
    std::uint64_t frame_index{};
    std::optional<std::uint64_t> reference_frame;
    RootSeed seed{};
    std::uint64_t first_ordinal{};
    std::uint32_t candidate_budget{128U}, epoch_size{16U};
    GeneFamily family{GeneFamily::structure};
    int numeric_direction{};
    MutationLocks locks;
    MutationRadius initial_radius{MutationRadius::low};
    bool adaptive_radius{true};
    // Every Nth task restarts at the exact anchor; 0 disables refresh.
    std::uint32_t anchor_refresh_interval{8U};
    IlluminationGrid grid;
    PhenotypeSearchIntent intent;
};
struct CampaignAnchor {
    Genome genome;
    std::string pixel_identity;
    std::optional<std::string> reference_pixel_identity;
    PhenotypeDescriptor descriptor;
};
struct CampaignEvaluation {
    std::uint64_t ordinal{};
    std::string genome_identity, pixel_identity;
    std::optional<std::string> reference_pixel_identity;
    PhenotypeDescriptor descriptor;
    bool operator==(const CampaignEvaluation&) const = default;
};
enum class CampaignParentReason : std::uint8_t {
    anchor_refresh, anchor_fallback, coverage_frontier, phenotype_neighbour, phenotype_direction
};
[[nodiscard]] std::string_view campaign_parent_reason_name(CampaignParentReason reason) noexcept;
struct CampaignCandidate {
    std::uint64_t ordinal{};
    // nullopt = anchor; other parents belong to completed earlier epochs.
    std::optional<std::uint64_t> parent_ordinal;
    CampaignParentReason parent_reason{CampaignParentReason::anchor_fallback};
    std::uint32_t epoch{};
    ExplorationResult derivation;
};
struct CampaignEpochRecord {
    std::uint32_t epoch{};
    std::uint64_t first_ordinal{};
    std::uint32_t count{};
    MutationRadius radius{MutationRadius::low}, next_radius{MutationRadius::low};
    std::uint32_t occupied_before{}, occupied_after{}, admissible{}, rejected{}, new_unique_pixels{};
    bool intent_progress{};
    std::optional<std::uint64_t> nearest_distance_before, nearest_distance_after;
    std::optional<std::int32_t> directional_progress_before, directional_progress_after;
};
struct CampaignProgress {
    std::uint32_t planned{}, evaluated{}, completed_epochs{}, pending_in_epoch{};
    std::uint32_t occupied_cells{}, total_cells{};
    MutationRadius current_radius{MutationRadius::low};
    bool complete{};
};
struct ExplorationCampaignResult;
class ExplorationCampaign {
public:
    [[nodiscard]] const ExplorationCampaignRequest& request() const noexcept { return request_; }
    [[nodiscard]] const CampaignAnchor& anchor() const noexcept { return anchor_; }
    [[nodiscard]] const std::string& identity() const noexcept { return identity_; }
    [[nodiscard]] const std::vector<CampaignCandidate>& candidates() const noexcept { return candidates_; }
    [[nodiscard]] const std::vector<CampaignEvaluation>& evaluations() const noexcept { return evaluations_; }
    [[nodiscard]] const std::vector<CampaignEpochRecord>& epochs() const noexcept { return epochs_; }
    [[nodiscard]] const IlluminationArchive& archive() const noexcept { return archive_; }
    [[nodiscard]] CampaignProgress progress() const noexcept;
    [[nodiscard]] const CampaignCandidate* candidate(std::uint64_t ordinal) const noexcept;
    [[nodiscard]] const CampaignEvaluation* evaluation(std::uint64_t ordinal) const noexcept;
    // Missing tasks in this fixed epoch; caller chooses evaluation order/workers.
    [[nodiscard]] std::vector<std::uint64_t> pending_ordinals() const;
    // Entire submission validated atomically. Identical receipts are idempotent;
    // conflicting, unknown, or future receipts fail.
    [[nodiscard]] std::optional<std::string> submit(std::span<const CampaignEvaluation> results);
    [[nodiscard]] std::string serialize_checkpoint() const;
private:
    ExplorationCampaign() = default;
    ExplorationCampaignRequest request_;
    CampaignAnchor anchor_;
    OperatorRegistry registry_;
    std::string identity_;
    std::vector<CampaignCandidate> candidates_;
    std::vector<CampaignEvaluation> evaluations_;
    std::vector<CampaignEpochRecord> epochs_;
    IlluminationArchive archive_;
    MutationRadius radius_{MutationRadius::low};
    std::size_t genome_bytes_{};
    [[nodiscard]] std::optional<std::string> plan_epoch();
    [[nodiscard]] std::optional<std::string> apply_submission(std::span<const CampaignEvaluation> results);
    friend ExplorationCampaignResult start_exploration_campaign(
        ExplorationCampaignRequest, CampaignAnchor, const OperatorRegistry&);
};
struct ExplorationCampaignResult {
    std::optional<ExplorationCampaign> campaign;
    std::string error;
    [[nodiscard]] bool ok() const noexcept { return campaign.has_value() && error.empty(); }
};
[[nodiscard]] ExplorationCampaignResult start_exploration_campaign(
    ExplorationCampaignRequest request, CampaignAnchor anchor, const OperatorRegistry& registry);
// Replays every genome/epoch decision. Pixel/descriptor truth still requires
// fresh CPU rendering by the caller with the retained source and semantic frames.
[[nodiscard]] ExplorationCampaignResult resume_exploration_campaign(
    std::string_view checkpoint, const OperatorRegistry& registry);
} // namespace faultmine::core
