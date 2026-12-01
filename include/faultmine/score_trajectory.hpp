#pragma once

#include "faultmine/exploration.hpp"
#include "faultmine/score.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace faultmine::core {

inline constexpr std::uint32_t kScoreTrajectorySchemaVersion = 1U;
inline constexpr std::uint32_t kScoreTrajectoryPolicyVersion = 1U;
inline constexpr std::size_t kMaximumScoreTrajectoryJsonBytes = 8U * 1024U * 1024U;

struct ScoreTrajectoryLayout {
    std::uint64_t frame_count{96U};
    // Explicit 2..64 placements, strictly increasing from0 within duration.
    // A final key before frame_count-1 leaves an explicitly held tail.
    std::vector<std::uint64_t> keyframe_frames{0U, 95U};
    ScoreTransition incoming{ScoreTransition::morph};
};

struct ScoreTrajectoryScene {
    std::vector<ScoreSource> sources;
    std::vector<ScoreSourceCue> source_cues{ScoreSourceCue{}};
    std::vector<ScoreResetCue> reset_cues;
};

struct ScoreTrajectoryExcavation {
    ExcavationRequest request;
    // Existing exploration policy1: independent anchor descendants, radius
    // low/medium/high in equal integer thirds when expanding is true.
    bool expanding{true};
};

struct ScoreTrajectoryKey {
    std::uint64_t frame{};
    // Only excavation's exact unmodified anchor at0 has no derivation.
    // Morph retains the existing zero-fraction record as well as later ones.
    std::optional<ExplorationRecord> derivation;
};

// Separate provenance sidecar: the ordinary .fmscore stays self-contained and
// keeps its existing schema. The complete score identity binds source cues,
// reset semantics, duration, transitions, locks and all ordinary key genomes.
struct ScoreTrajectoryDerivation {
    std::uint32_t schema_version{kScoreTrajectorySchemaVersion};
    std::uint32_t policy_version{kScoreTrajectoryPolicyVersion};
    std::string score_identity;
    std::vector<Genome> ordered_parents;
    // Present for excavation; absent for a two-parent compatible morph.
    std::optional<ScoreTrajectoryExcavation> excavation;
    std::vector<ScoreTrajectoryKey> keys;
};

struct ScoreTrajectoryResult {
    std::optional<Score> score;
    std::optional<ScoreTrajectoryDerivation> derivation;
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept {
        return score.has_value() && derivation.has_value() && !error.has_value();
    }
};

// K explicit keys: exact anchor0 plus K-1 existing excavation_trajectory
// results. Ordinals begin at request.ordinal; radius expansion counts only
// the K-1 descendants. Every descendant is addressed from the anchor.
[[nodiscard]] ScoreTrajectoryResult make_excavation_score_trajectory(
    const Genome& anchor, const OperatorRegistry& registry,
    const ExcavationRequest& request, bool expanding,
    const ScoreTrajectoryLayout& layout, const ScoreTrajectoryScene& scene);
// K existing morph_trajectory records at fractions k/(K-1), placed at the
// supplied frames. Primary locks/root seed retain their existing semantics.
[[nodiscard]] ScoreTrajectoryResult make_morph_score_trajectory(
    const Genome& first, const Genome& second, const OperatorRegistry& registry,
    const MutationLocks& locks, const ScoreTrajectoryLayout& layout,
    const ScoreTrajectoryScene& scene);

// Checks ordinary score/schema bounds, exact anchor, parent genomes, complete
// binding, recipe regeneration and each existing exploration replay. Actual
// normalized ImageBuffers remain checked by validate_score_sources/rendering.
[[nodiscard]] std::optional<ScoreError> validate_score_trajectory(
    const Score& score, const ScoreTrajectoryDerivation& derivation,
    const OperatorRegistry& registry);
[[nodiscard]] std::string serialize_canonical_score_trajectory(
    const ScoreTrajectoryDerivation& derivation);
[[nodiscard]] std::string score_trajectory_identity_hex(
    const ScoreTrajectoryDerivation& derivation);

struct ScoreTrajectoryParseResult {
    std::optional<ScoreTrajectoryDerivation> derivation;
    std::optional<ScoreError> error;
    [[nodiscard]] bool ok() const noexcept { return derivation.has_value() && !error.has_value(); }
};
// Strict versioned sidecar parser. Embedded parent identities are verified;
// every derivation is replayed against the supplied complete ordinary score.
[[nodiscard]] ScoreTrajectoryParseResult parse_score_trajectory(
    std::string_view text, const Score& score, const OperatorRegistry& registry);

}  // namespace faultmine::core
