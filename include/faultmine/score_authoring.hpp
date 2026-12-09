#pragma once

#include "faultmine/score.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace faultmine::app {

inline constexpr std::size_t kMaximumScoreAdoptionPixelBytes = 512U * 1024U * 1024U;

// Thin, portable authoring state for a native UI. Every capture is explicit;
// the ordinary session/project genome and schema remain independent.
class ScoreAuthoringModel {
public:
    ScoreAuthoringModel();
    explicit ScoreAuthoringModel(core::FaultRegistry registry);

    // Starts/replaces a draft with one held key at0 and one normalized source.
    // Failure leaves an existing draft intact. Duration is explicit and never
    // grows silently when a key/cut/reset is captured outside it.
    [[nodiscard]] bool begin(
        const core::Genome& genome, const core::ImageBuffer& source,
        const core::MutationLocks& locks = {}, std::uint64_t frame_count = 96U,
        std::string* error = nullptr);
    // Explicit manual continuation of an existing score. Validates every source
    // byte identity and admits current + input + one candidate copy before
    // taking ownership. Original score/inputs and a previous draft are unchanged
    // on rejection. Typed trajectory provenance is not a claim about later edits.
    [[nodiscard]] bool adopt_score(
        const core::Score& score, std::span<const core::ImageBuffer> sources,
        std::string* error = nullptr);
    // Replaces only an already-authored exact key; no silent insertion or
    // transition change. The complete score's compatibility/locks still apply.
    [[nodiscard]] bool replace_keyframe(
        std::uint64_t frame, const core::Genome& genome, std::string* error = nullptr);
    [[nodiscard]] const core::Score* adopted_origin() const noexcept;
    [[nodiscard]] const std::string& adopted_origin_identity() const noexcept;
    [[nodiscard]] std::size_t adoption_peak_pixel_bytes() const noexcept;

    // incoming sets the previous final key's outgoing transition; this new
    // final key always holds. Only compatible, unlocked gene changes pass.
    [[nodiscard]] bool append_keyframe(
        std::uint64_t frame, const core::Genome& genome,
        core::ScoreTransition incoming, std::string* error = nullptr);
    // Append one held source selection. Same-size identical normalized sources
    // reuse their existing bank index; new pixels receive their own identity.
    [[nodiscard]] bool append_source_cut(
        std::uint64_t frame, const core::ImageBuffer& source,
        bool reset_history, std::string* error = nullptr);
    // Empty target list means all instances. Each cue kind is appended in its
    // own strictly increasing order; keys/cuts/resets may share a frame.
    [[nodiscard]] bool append_reset(
        std::uint64_t frame, std::span<const core::InstanceId> operators = {},
        std::string* error = nullptr);
    // Shrinking duration may not discard any authored key/cue. Set a larger
    // duration before capturing a later frame; maximum remains4096.
    [[nodiscard]] bool set_duration(std::uint64_t frame_count, std::string* error = nullptr);

    [[nodiscard]] bool has_draft() const noexcept;
    [[nodiscard]] const core::Score* score() const noexcept;
    [[nodiscard]] std::span<const core::ImageBuffer> sources() const noexcept;
    // Nonsemantic revision for UI/cache invalidation; saturating, never wraps.
    [[nodiscard]] std::uint64_t revision() const noexcept;
    // Independent immutable playback snapshot. Later authoring cannot change
    // its results; full-score/cursor budgets are checked by the core factory.
    [[nodiscard]] core::ScoreCursorCreateResult make_preview_cursor() const;

private:
    core::FaultRegistry registry_;
    std::optional<core::Score> score_;
    std::vector<core::ImageBuffer> sources_;
    std::optional<core::Score> adopted_origin_;
    std::string adopted_origin_identity_;
    std::size_t adoption_peak_pixel_bytes_{};
    std::uint64_t revision_{};

    [[nodiscard]] bool require_draft(std::string* error) const;
    [[nodiscard]] bool valid_capture_frame(std::uint64_t frame, std::string* error) const;
    [[nodiscard]] bool validate_candidate(const core::Score& candidate, std::string* error) const;
    void advance_revision() noexcept;
};

}  // namespace faultmine::app
