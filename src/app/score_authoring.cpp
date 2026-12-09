#include "faultmine/score_authoring.hpp"

#include "faultmine/fault_catalogue.hpp"

#include <algorithm>
#include <limits>
#include <type_traits>
#include <utility>

namespace faultmine::app {
namespace {

bool fail(std::string message, std::string* error) {
    if (error != nullptr) *error = std::move(message);
    return false;
}

void success(std::string* error) noexcept {
    if (error != nullptr) error->clear();
}

// A new source may be appended immediately before committing its score. No
// throwing operation follows that append, so the two products commit together.
static_assert(std::is_nothrow_move_assignable_v<std::optional<core::Score>>);
static_assert(std::is_nothrow_move_assignable_v<std::vector<core::ImageBuffer>>);
static_assert(std::is_nothrow_move_constructible_v<core::ImageBuffer>);

}  // namespace

ScoreAuthoringModel::ScoreAuthoringModel() : ScoreAuthoringModel(core::make_default_fault_registry()) {}
ScoreAuthoringModel::ScoreAuthoringModel(core::FaultRegistry registry) : registry_(std::move(registry)) {}

bool ScoreAuthoringModel::require_draft(std::string* error) const {
    return score_.has_value() || fail("Begin a score draft from the current normalized source and stack before capturing cues.", error);
}

bool ScoreAuthoringModel::valid_capture_frame(const std::uint64_t frame, std::string* error) const {
    if (!require_draft(error)) return false;
    if (frame >= score_->frame_count) {
        return fail("Frame " + std::to_string(frame) + " is outside the score's " + std::to_string(score_->frame_count) +
            "-frame duration; extend the duration before capturing it.", error);
    }
    return true;
}

bool ScoreAuthoringModel::validate_candidate(const core::Score& candidate, std::string* error) const {
    if (const auto invalid = core::validate_score(candidate, registry_.schema_registry())) {
        return fail(invalid->path + ": " + invalid->message, error);
    }
    return true;
}

void ScoreAuthoringModel::advance_revision() noexcept {
    if (revision_ != std::numeric_limits<std::uint64_t>::max()) ++revision_;
}

bool ScoreAuthoringModel::begin(const core::Genome& genome, const core::ImageBuffer& source,
    const core::MutationLocks& locks, const std::uint64_t frame_count, std::string* error) {
    if (const auto invalid = core::validate_canonical_image(source)) return fail("Source: " + invalid->message, error);
    if (source.bytes.size() > core::kMaximumScoreSourceBytes) return fail("A score source bank may contain at most 256 MiB of normalized pixels.", error);
    core::Score candidate;
    candidate.frame_count = frame_count;
    candidate.sources.push_back({core::source_identity_hex(source), source.width, source.height});
    candidate.keyframes.push_back({0U, genome, core::ScoreTransition::hold});
    candidate.locks = locks;
    if (!validate_candidate(candidate, error)) return false;
    std::vector<core::ImageBuffer> candidate_sources{source};
    score_ = std::move(candidate);
    sources_ = std::move(candidate_sources);
    adopted_origin_.reset(); adopted_origin_identity_.clear(); adoption_peak_pixel_bytes_ = 0U;
    advance_revision(); success(error);
    return true;
}

bool ScoreAuthoringModel::adopt_score(const core::Score& original,
    const std::span<const core::ImageBuffer> sources, std::string* error) {
    if (!validate_candidate(original, error)) return false;
    if (const auto invalid = core::validate_score_sources(original, sources)) {
        return fail(invalid->path + ": " + invalid->message, error);
    }
    std::size_t input_bytes{}, retained_bytes{};
    for (const auto& image : sources) input_bytes += image.bytes.size();
    for (const auto& image : sources_) retained_bytes += image.bytes.size();
    const bool owns_input = sources.size() == sources_.size() && sources.data() == sources_.data();
    const auto caller_bytes = owns_input ? 0U : input_bytes;
    if (retained_bytes > kMaximumScoreAdoptionPixelBytes ||
        caller_bytes > kMaximumScoreAdoptionPixelBytes - retained_bytes ||
        input_bytes > kMaximumScoreAdoptionPixelBytes - retained_bytes - caller_bytes) {
        return fail("Adopting this score would exceed 512 MiB of existing, input and candidate source pixels; release the previous draft or use a smaller source bank.", error);
    }
    const auto peak = retained_bytes + caller_bytes + input_bytes;
    auto candidate = original;
    std::optional<core::Score> origin = original;
    auto identity = core::score_identity_hex(original);
    std::vector<core::ImageBuffer> candidate_sources{sources.begin(), sources.end()};
    score_ = std::move(candidate); sources_ = std::move(candidate_sources);
    adopted_origin_ = std::move(origin); adopted_origin_identity_ = std::move(identity);
    adoption_peak_pixel_bytes_ = peak;
    advance_revision(); success(error);
    return true;
}

bool ScoreAuthoringModel::replace_keyframe(const std::uint64_t frame,
    const core::Genome& genome, std::string* error) {
    if (!valid_capture_frame(frame, error)) return false;
    const auto found = std::find_if(score_->keyframes.begin(), score_->keyframes.end(),
        [frame](const auto& key) { return key.frame == frame; });
    if (found == score_->keyframes.end()) {
        return fail("Replace requires an existing exact key at frame " + std::to_string(frame) +
            "; seek one of the listed key frames before replacing it.", error);
    }
    if (found->genome == genome) { success(error); return true; }
    auto candidate = *score_;
    candidate.keyframes[static_cast<std::size_t>(found - score_->keyframes.begin())].genome = genome;
    if (!validate_candidate(candidate, error)) return false;
    score_ = std::move(candidate);
    advance_revision(); success(error);
    return true;
}

const core::Score* ScoreAuthoringModel::adopted_origin() const noexcept {
    return adopted_origin_ ? &*adopted_origin_ : nullptr;
}
const std::string& ScoreAuthoringModel::adopted_origin_identity() const noexcept { return adopted_origin_identity_; }
std::size_t ScoreAuthoringModel::adoption_peak_pixel_bytes() const noexcept { return adoption_peak_pixel_bytes_; }

bool ScoreAuthoringModel::append_keyframe(const std::uint64_t frame, const core::Genome& genome,
    const core::ScoreTransition incoming, std::string* error) {
    if (!valid_capture_frame(frame, error)) return false;
    if (frame <= score_->keyframes.back().frame) {
        return fail("Captured keyframes must increase strictly after frame " + std::to_string(score_->keyframes.back().frame) +
            "; existing keys are not replaced implicitly.", error);
    }
    if (score_->keyframes.size() >= core::kMaximumScoreKeyframes) return fail("A score may contain at most 64 genome keyframes.", error);
    if (incoming != core::ScoreTransition::hold && incoming != core::ScoreTransition::morph) return fail("Choose an explicit incoming morph or hold transition.", error);
    auto candidate = *score_;
    candidate.keyframes.back().transition = incoming;
    candidate.keyframes.push_back({frame, genome, core::ScoreTransition::hold});
    if (!validate_candidate(candidate, error)) return false;
    score_ = std::move(candidate);
    advance_revision(); success(error);
    return true;
}

bool ScoreAuthoringModel::append_source_cut(const std::uint64_t frame, const core::ImageBuffer& source,
    const bool reset_history, std::string* error) {
    if (!valid_capture_frame(frame, error)) return false;
    if (frame <= score_->source_cues.back().frame) {
        return fail("Captured source cuts must increase strictly after frame " + std::to_string(score_->source_cues.back().frame) + '.', error);
    }
    if (score_->source_cues.size() >= core::kMaximumScoreCues) return fail("A score may contain at most 256 source cues.", error);
    if (const auto invalid = core::validate_canonical_image(source)) return fail("Source: " + invalid->message, error);
    if (source.width != sources_.front().width || source.height != sources_.front().height) {
        return fail("A captured source must match the score canvas (" + std::to_string(sources_.front().width) + "x" +
            std::to_string(sources_.front().height) + "); normalize or transform it explicitly first.", error);
    }
    const auto identity = core::source_identity_hex(source);
    const auto existing = std::find_if(score_->sources.begin(), score_->sources.end(),
        [&identity](const auto& reference) { return reference.identity == identity; });
    const bool is_new = existing == score_->sources.end();
    const auto index = is_new ? sources_.size() : static_cast<std::size_t>(existing - score_->sources.begin());
    if (!is_new && sources_[index] != source) return fail("Identical source identities refer to different normalized pixels; source cut rejected.", error);
    if (is_new) {
        if (sources_.size() >= core::kMaximumScoreSources) return fail("A score may contain at most 64 unique normalized sources.", error);
        std::size_t total{};
        for (const auto& retained : sources_) total += retained.bytes.size();
        if (source.bytes.size() > core::kMaximumScoreSourceBytes - total) return fail("The new source would exceed the score's 256 MiB normalized source-bank ceiling.", error);
    }
    auto candidate = *score_;
    if (is_new) candidate.sources.push_back({identity, source.width, source.height});
    candidate.source_cues.push_back({frame, {static_cast<std::uint32_t>(index)}, 1U, core::ScoreSourceMode::hold, reset_history});
    if (!validate_candidate(candidate, error)) return false;
    if (is_new) {
        core::ImageBuffer owned = source;
        sources_.push_back(std::move(owned));
    }
    score_ = std::move(candidate);
    advance_revision(); success(error);
    return true;
}

bool ScoreAuthoringModel::append_reset(const std::uint64_t frame,
    const std::span<const core::InstanceId> operators, std::string* error) {
    if (!valid_capture_frame(frame, error)) return false;
    if (!score_->reset_cues.empty() && frame <= score_->reset_cues.back().frame) {
        return fail("Captured history resets must increase strictly after frame " + std::to_string(score_->reset_cues.back().frame) + '.', error);
    }
    if (score_->reset_cues.size() >= core::kMaximumScoreCues) return fail("A score may contain at most 256 reset cues.", error);
    if (operators.size() > core::kMaximumGenomeOperators) return fail("A reset may target at most 64 operator instances.", error);
    auto candidate = *score_;
    candidate.reset_cues.push_back({frame, {operators.begin(), operators.end()}});
    if (!validate_candidate(candidate, error)) return false;
    score_ = std::move(candidate);
    advance_revision(); success(error);
    return true;
}

bool ScoreAuthoringModel::set_duration(const std::uint64_t frame_count, std::string* error) {
    if (!require_draft(error)) return false;
    auto candidate = *score_;
    candidate.frame_count = frame_count;
    if (!validate_candidate(candidate, error)) return false;
    if (frame_count != score_->frame_count) {
        score_ = std::move(candidate);
        advance_revision();
    }
    success(error);
    return true;
}

bool ScoreAuthoringModel::has_draft() const noexcept { return score_.has_value(); }
const core::Score* ScoreAuthoringModel::score() const noexcept { return score_ ? &*score_ : nullptr; }
std::span<const core::ImageBuffer> ScoreAuthoringModel::sources() const noexcept { return sources_; }
std::uint64_t ScoreAuthoringModel::revision() const noexcept { return revision_; }
core::ScoreCursorCreateResult ScoreAuthoringModel::make_preview_cursor() const {
    if (!score_) {
        return {nullptr, core::ScoreError{core::ScoreErrorCode::invalid_score, "$", "Begin a score draft before previewing it.", std::nullopt, std::nullopt}};
    }
    return core::create_score_cursor(*score_, sources_, registry_);
}

}  // namespace faultmine::app
