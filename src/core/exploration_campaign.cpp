#include "faultmine/exploration_campaign.hpp"
#include "faultmine/sha256.hpp"
#include "json.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <utility>

namespace faultmine::core {
namespace {
constexpr std::uint32_t scale = 65535U;
bool valid_axis(const PhenotypeAxis a) noexcept { return static_cast<unsigned>(a) <= static_cast<unsigned>(PhenotypeAxis::temporal_change); }
bool valid_descriptor(const PhenotypeDescriptor& d) noexcept { return phenotype_distance(d, d).has_value(); }
bool valid_identity(const std::string_view s) noexcept {
    return s.size() == 64U && std::all_of(s.begin(), s.end(), [](const char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
std::optional<std::uint32_t> axis_value(const PhenotypeDescriptor& d, const PhenotypeAxis a) noexcept {
    const auto p = project_phenotype(d, a, a); return p ? std::optional<std::uint32_t>{(*p)[0]} : std::nullopt;
}
std::string grid_error(const IlluminationGrid& g) {
    if (!valid_axis(g.x_axis) || !valid_axis(g.y_axis) || g.x_axis == g.y_axis) return "illumination needs two different supported phenotype axes";
    if (g.x_bins < 2U || g.x_bins > 32U || g.y_bins < 2U || g.y_bins > 32U) return "illumination axis bins must be 2..32";
    if (g.x_min >= g.x_max || g.y_min >= g.y_max || g.x_max > scale || g.y_max > scale) return "illumination axis bounds must be increasing within 0..65535";
    return {};
}
std::string intent_error(const PhenotypeSearchIntent& intent) {
    if (static_cast<unsigned>(intent.mode) > static_cast<unsigned>(PhenotypeSearchMode::directional)) return "unsupported phenotype search mode";
    if (intent.reference && !valid_descriptor(*intent.reference)) return "invalid reference phenotype descriptor";
    if ((intent.mode != PhenotypeSearchMode::coverage || intent.maximum_distance) && !intent.reference) return "targeted phenotype search requires an explicit reference";
    if (std::any_of(intent.weights.values.begin(), intent.weights.values.end(), [](const auto w) { return w > 1024U; }) ||
        std::all_of(intent.weights.values.begin(), intent.weights.values.end(), [](const auto w) { return w == 0U; })) return "phenotype weights need at least one nonzero value and each must be 0..1024";
    constexpr std::uint64_t maximum_distance = static_cast<std::uint64_t>(scale) * 1024U * kPhenotypeDistanceGroups;
    if (intent.maximum_distance && *intent.maximum_distance > maximum_distance) return "phenotype neighbourhood distance exceeds the possible bounded distance";
    if (!valid_axis(intent.direction_axis) || (intent.direction != -1 && intent.direction != 1) || intent.minimum_progress > scale) return "invalid phenotype direction/axis/progress";
    if (intent.mode != PhenotypeSearchMode::directional && (intent.direction != 1 || intent.direction_axis != PhenotypeAxis::edge_energy || intent.minimum_progress != 0U)) return "nondirectional intent contains irrelevant directional state";
    if (intent.mode == PhenotypeSearchMode::directional && !axis_value(*intent.reference, intent.direction_axis)) return "directional reference lacks the requested semantic axis";
    if (intent.constraints.size() > 7U) return "at most seven phenotype constraints are supported";
    std::set<PhenotypeAxis> axes;
    for (const auto& c : intent.constraints) {
        if (!valid_axis(c.axis) || c.minimum > c.maximum || c.maximum > scale || !axes.insert(c.axis).second) return "phenotype constraints need unique supported axes and intervals within 0..65535";
    }
    return {};
}
std::string population_error(const std::span<const PhenotypeSpecimen> population) {
    if (population.size() > kMaximumPhenotypePopulation) return "phenotype population exceeds 4096 specimens";
    std::set<std::uint64_t> ordinals;
    for (const auto& p : population) {
        if (!valid_descriptor(p.descriptor) || !valid_identity(p.genome_identity) || !valid_identity(p.pixel_identity)) return "invalid phenotype specimen descriptor or canonical identity";
        if (!ordinals.insert(p.ordinal).second) return "phenotype specimen ordinals must be unique";
    }
    return {};
}
std::vector<std::size_t> ordered_indices(const std::span<const PhenotypeSpecimen> population) {
    std::vector<std::size_t> order(population.size()); std::iota(order.begin(), order.end(), 0U);
    std::sort(order.begin(), order.end(), [population](const auto a, const auto b) { return population[a].ordinal < population[b].ordinal; });
    return order;
}
std::uint32_t bin_for(const std::uint32_t value, const std::uint32_t lo, const std::uint32_t hi, const std::uint32_t bins) noexcept {
    return ((value - lo) * bins) / (hi - lo + 1U);
}
std::uint32_t centre_distance(const std::uint32_t value, const std::uint32_t lo, const std::uint32_t hi, const std::uint32_t bins, const std::uint32_t bin) noexcept {
    const auto width = hi - lo + 1U;
    const auto centre = std::min(hi, lo + ((2U * bin + 1U) * width) / (2U * bins));
    const auto difference = value > centre ? value - centre : centre - value;
    return static_cast<std::uint32_t>((static_cast<std::uint64_t>(difference) * scale) / width);
}
std::string quote(const std::string_view s) { return "\"" + json::escape_string(s) + "\""; }
std::string boolean(const bool value) { return value ? "true" : "false"; }
template<class T> std::string optional_number(const std::optional<T>& n) { return n ? std::to_string(*n) : "null"; }
std::string optional_text(const std::optional<std::string>& s) { return s ? quote(*s) : "null"; }
MutationLocks normalize_locks(MutationLocks locks) {
    const auto less = [](const InstanceId a, const InstanceId b) { return a.high < b.high || (a.high == b.high && a.low < b.low); };
    std::sort(locks.operators.begin(), locks.operators.end(), less);
    locks.operators.erase(std::unique(locks.operators.begin(), locks.operators.end()), locks.operators.end());
    std::sort(locks.parameters.begin(), locks.parameters.end(), [&less](const auto& a, const auto& b) { return a.instance_id == b.instance_id ? a.parameter < b.parameter : less(a.instance_id, b.instance_id); });
    locks.parameters.erase(std::unique(locks.parameters.begin(), locks.parameters.end()), locks.parameters.end());
    return locks;
}
std::string descriptor_json(const PhenotypeDescriptor& d) {
    std::string s = "{\"version\":" + std::to_string(d.version) + ",\"has_temporal_reference\":" + boolean(d.has_temporal_reference) + ",\"values\":[";
    for (std::size_t i = 0U; i < d.values.size(); ++i) { if (i) s += ','; s += std::to_string(d.values[i]); }
    return s + "]}";
}
std::string locks_json(const MutationLocks& locks) {
    std::string s = "{\"operators\":[";
    for (std::size_t i = 0U; i < locks.operators.size(); ++i) { if (i) s += ','; s += quote(locks.operators[i].to_string()); }
    s += "],\"parameters\":[";
    for (std::size_t i = 0U; i < locks.parameters.size(); ++i) {
        if (i) s += ',';
        s += "{\"instance_id\":" + quote(locks.parameters[i].instance_id.to_string()) + ",\"parameter\":" + quote(locks.parameters[i].parameter) + '}';
    }
    return s + "]}";
}
std::string grid_json(const IlluminationGrid& g) {
    return "{\"x_axis\":" + quote(phenotype_axis_name(g.x_axis)) + ",\"y_axis\":" + quote(phenotype_axis_name(g.y_axis)) +
        ",\"x_bins\":" + std::to_string(g.x_bins) + ",\"y_bins\":" + std::to_string(g.y_bins) +
        ",\"x_min\":" + std::to_string(g.x_min) + ",\"x_max\":" + std::to_string(g.x_max) +
        ",\"y_min\":" + std::to_string(g.y_min) + ",\"y_max\":" + std::to_string(g.y_max) + '}';
}
std::string intent_json(const PhenotypeSearchIntent& i) {
    std::string s = "{\"mode\":" + quote(phenotype_search_mode_name(i.mode)) + ",\"reference\":" + (i.reference ? descriptor_json(*i.reference) : "null") + ",\"weights\":[";
    for (std::size_t n = 0U; n < i.weights.values.size(); ++n) { if (n) s += ','; s += std::to_string(i.weights.values[n]); }
    s += "],\"maximum_distance\":" + optional_number(i.maximum_distance) + ",\"direction_axis\":" + quote(phenotype_axis_name(i.direction_axis)) +
        ",\"direction\":" + std::to_string(i.direction) + ",\"minimum_progress\":" + std::to_string(i.minimum_progress) + ",\"constraints\":[";
    for (std::size_t n = 0U; n < i.constraints.size(); ++n) {
        if (n) s += ',';
        const auto& c = i.constraints[n];
        s += "{\"axis\":" + quote(phenotype_axis_name(c.axis)) + ",\"minimum\":" + std::to_string(c.minimum) + ",\"maximum\":" + std::to_string(c.maximum) + '}';
    }
    return s + "]}";
}
std::string request_json(const ExplorationCampaignRequest& r) {
    return "{\"policy_version\":" + std::to_string(r.policy_version) + ",\"source_identity\":" + quote(r.source_identity) +
        ",\"frame_index\":" + std::to_string(r.frame_index) + ",\"reference_frame\":" + optional_number(r.reference_frame) +
        ",\"seed\":" + quote(r.seed.to_string()) + ",\"first_ordinal\":" + std::to_string(r.first_ordinal) +
        ",\"candidate_budget\":" + std::to_string(r.candidate_budget) + ",\"epoch_size\":" + std::to_string(r.epoch_size) +
        ",\"family\":" + quote(gene_family_name(r.family)) + ",\"numeric_direction\":" + std::to_string(r.numeric_direction) +
        ",\"locks\":" + locks_json(r.locks) + ",\"initial_radius\":" + quote(mutation_radius_name(r.initial_radius)) +
        ",\"adaptive_radius\":" + boolean(r.adaptive_radius) + ",\"anchor_refresh_interval\":" + std::to_string(r.anchor_refresh_interval) +
        ",\"grid\":" + grid_json(r.grid) + ",\"intent\":" + intent_json(r.intent) + '}';
}
std::string anchor_json(const CampaignAnchor& a) {
    return "{\"genome\":" + serialize_canonical_genome(a.genome) + ",\"pixel_identity\":" + quote(a.pixel_identity) +
        ",\"reference_pixel_identity\":" + optional_text(a.reference_pixel_identity) + ",\"descriptor\":" + descriptor_json(a.descriptor) + '}';
}
std::string evaluation_json(const CampaignEvaluation& e) {
    return "{\"ordinal\":" + std::to_string(e.ordinal) + ",\"genome_identity\":" + quote(e.genome_identity) + ",\"pixel_identity\":" + quote(e.pixel_identity) +
        ",\"reference_pixel_identity\":" + optional_text(e.reference_pixel_identity) + ",\"descriptor\":" + descriptor_json(e.descriptor) + '}';
}
std::string immutable_json(const ExplorationCampaignRequest& r, const CampaignAnchor& a) { return "{\"request\":" + request_json(r) + ",\"anchor\":" + anchor_json(a) + '}'; }
std::optional<std::string> checkpoint_preflight(const std::string_view text) {
    // Bound generic-parser allocations and duplicate-key scans before building
    // its tree. Punctuation inside quoted strings is payload, not structure.
    struct Container { char kind{}; std::size_t commas{}; };
    std::array<Container, 64U> stack{};
    std::size_t depth = 0U, tokens = 0U;
    bool quoted = false, escaped = false;
    for (const char c : text) {
        if (quoted) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') quoted = false;
            continue;
        }
        if (c == '"') { quoted = true; continue; }
        if (c == '{' || c == '[') {
            if (depth == stack.size()) return "campaign JSON preflight: nesting exceeds 64 containers";
            stack[depth++] = {c, 0U}; ++tokens;
        } else if (c == '}' || c == ']') {
            if (depth == 0U) return "campaign JSON preflight: unmatched closing container";
            --depth;
        } else if (c == ',') {
            if (depth != 0U) {
                auto& container = stack[depth - 1U];
                const auto maximum = container.kind == '{' ? 512U : 1024U;
                if (++container.commas >= maximum) return "campaign JSON preflight: container exceeds its entry ceiling";
            }
            ++tokens;
        } else if (c == ':') ++tokens;
        if (tokens > 262144U) return "campaign JSON preflight: structural token budget exceeded";
    }
    return std::nullopt;
}
} // namespace

std::optional<PhenotypeAxis> parse_phenotype_axis(const std::string_view name) noexcept {
    for (unsigned n = 0U; n <= static_cast<unsigned>(PhenotypeAxis::temporal_change); ++n) {
        const auto axis = static_cast<PhenotypeAxis>(n); if (phenotype_axis_name(axis) == name) return axis;
    }
    return std::nullopt;
}
std::string_view phenotype_search_mode_name(const PhenotypeSearchMode mode) noexcept {
    switch (mode) { case PhenotypeSearchMode::coverage: return "coverage"; case PhenotypeSearchMode::neighbour: return "neighbour"; case PhenotypeSearchMode::directional: return "directional"; }
    return "invalid-mode";
}
std::optional<PhenotypeSearchMode> parse_phenotype_search_mode(const std::string_view name) noexcept {
    for (unsigned n = 0U; n <= static_cast<unsigned>(PhenotypeSearchMode::directional); ++n) { const auto m = static_cast<PhenotypeSearchMode>(n); if (phenotype_search_mode_name(m) == name) return m; }
    return std::nullopt;
}
IlluminationArchive illuminate_phenotypes(const std::span<const PhenotypeSpecimen> population, const IlluminationGrid& grid) {
    IlluminationArchive result; result.grid = grid; result.input_count = population.size();
    if (auto e = grid_error(grid); !e.empty()) { result.error = std::move(e); return result; }
    if (auto e = population_error(population); !e.empty()) { result.error = std::move(e); return result; }
    std::set<std::string> pixels; std::map<std::uint32_t, IlluminationCell> cells;
    for (const auto index : ordered_indices(population)) {
        const auto& p = population[index];
        if (!pixels.insert(p.pixel_identity).second) { result.duplicate_pixel_ordinals.push_back(p.ordinal); continue; }
        const auto xy = project_phenotype(p.descriptor, grid.x_axis, grid.y_axis);
        if (!xy || (*xy)[0] < grid.x_min || (*xy)[0] > grid.x_max || (*xy)[1] < grid.y_min || (*xy)[1] > grid.y_max) { result.unmapped_ordinals.push_back(p.ordinal); continue; }
        const auto x = bin_for((*xy)[0], grid.x_min, grid.x_max, grid.x_bins), y = bin_for((*xy)[1], grid.y_min, grid.y_max, grid.y_bins);
        const auto distance = centre_distance((*xy)[0], grid.x_min, grid.x_max, grid.x_bins, x) + centre_distance((*xy)[1], grid.y_min, grid.y_max, grid.y_bins, y);
        auto [it, inserted] = cells.try_emplace(y * grid.x_bins + x, IlluminationCell{x, y, p.ordinal, distance, {}});
        auto& cell = it->second; cell.member_ordinals.push_back(p.ordinal);
        if (!inserted && distance < cell.representative_centre_distance) { cell.representative_ordinal = p.ordinal; cell.representative_centre_distance = distance; }
    }
    result.unique_pixel_count = pixels.size();
    for (auto& [index, cell] : cells) { static_cast<void>(index); result.cells.push_back(std::move(cell)); }
    return result;
}
PhenotypeAssessment assess_phenotype(const PhenotypeDescriptor& d, const PhenotypeSearchIntent& intent) {
    PhenotypeAssessment result;
    if (!valid_descriptor(d)) { result.error = "invalid candidate phenotype descriptor"; return result; }
    if (auto e = intent_error(intent); !e.empty()) { result.error = std::move(e); return result; }
    if (intent.reference) result.distance = phenotype_distance(d, *intent.reference, intent.weights);
    if (intent.maximum_distance) result.outside_neighbourhood = result.distance->weighted_total > *intent.maximum_distance;
    for (const auto& c : intent.constraints) { const auto v = axis_value(d, c.axis); if (!v || *v < c.minimum || *v > c.maximum) result.failed_constraints.push_back(c.axis); }
    if (intent.mode == PhenotypeSearchMode::directional) {
        const auto value = axis_value(d, intent.direction_axis), reference = axis_value(*intent.reference, intent.direction_axis);
        if (!value) result.below_directional_progress = true;
        else {
            result.directional_progress = (static_cast<std::int32_t>(*value) - static_cast<std::int32_t>(*reference)) * intent.direction;
            result.below_directional_progress = *result.directional_progress < static_cast<std::int32_t>(intent.minimum_progress);
        }
    }
    result.admissible = result.failed_constraints.empty() && !result.outside_neighbourhood && !result.below_directional_progress;
    return result;
}
PhenotypeNeighbourResult query_phenotype_neighbours(const std::span<const PhenotypeSpecimen> population, const PhenotypeSearchIntent& intent, const std::size_t count) {
    PhenotypeNeighbourResult result;
    if (count > kMaximumPhenotypePopulation) { result.error = "phenotype neighbour count exceeds 4096"; return result; }
    if (auto e = population_error(population); !e.empty()) { result.error = std::move(e); return result; }
    if (auto e = intent_error(intent); !e.empty()) { result.error = std::move(e); return result; }
    for (const auto index : ordered_indices(population)) {
        const auto& p = population[index]; auto assessment = assess_phenotype(p.descriptor, intent);
        if (!assessment.admissible) result.rejected_ordinals.push_back(p.ordinal);
        else result.neighbours.push_back({index, p.ordinal, std::move(assessment)});
    }
    std::stable_sort(result.neighbours.begin(), result.neighbours.end(), [&intent](const auto& a, const auto& b) {
        if (intent.mode == PhenotypeSearchMode::directional && a.assessment.directional_progress != b.assessment.directional_progress) return a.assessment.directional_progress > b.assessment.directional_progress;
        if (intent.mode != PhenotypeSearchMode::coverage && a.assessment.distance->weighted_total != b.assessment.distance->weighted_total) return a.assessment.distance->weighted_total < b.assessment.distance->weighted_total;
        return a.ordinal < b.ordinal;
    });
    if (result.neighbours.size() > count) result.neighbours.resize(count);
    return result;
}

namespace {
std::vector<PhenotypeSpecimen> admissible_population(const ExplorationCampaignRequest& request, const CampaignAnchor& anchor, const std::span<const CampaignEvaluation> evaluations) {
    std::vector<PhenotypeSpecimen> population;
    if (assess_phenotype(anchor.descriptor, request.intent).admissible) population.push_back({kCampaignAnchorOrdinal, genome_identity_hex(anchor.genome), anchor.pixel_identity, anchor.descriptor});
    for (const auto& e : evaluations) if (assess_phenotype(e.descriptor, request.intent).admissible) population.push_back({e.ordinal, e.genome_identity, e.pixel_identity, e.descriptor});
    return population;
}
struct IntentExtrema { std::optional<std::uint64_t> nearest; std::optional<std::int32_t> directional; };
IntentExtrema intent_extrema(const ExplorationCampaignRequest& request, const CampaignAnchor& anchor, const std::span<const CampaignEvaluation> evaluations) {
    IntentExtrema result;
    for (const auto& e : evaluations) {
        if (e.pixel_identity == anchor.pixel_identity) continue;
        const auto a = assess_phenotype(e.descriptor, request.intent); if (!a.admissible) continue;
        if (a.distance && (!result.nearest || a.distance->weighted_total < *result.nearest)) result.nearest = a.distance->weighted_total;
        if (a.directional_progress && (!result.directional || *a.directional_progress > *result.directional)) result.directional = a.directional_progress;
    }
    return result;
}
std::optional<std::string> evaluation_error(const CampaignEvaluation& e, const ExplorationCampaignRequest& request) {
    if (!valid_identity(e.genome_identity) || !valid_identity(e.pixel_identity) || !valid_descriptor(e.descriptor)) return "campaign receipt has an invalid canonical identity or phenotype descriptor";
    if (e.descriptor.has_temporal_reference != request.reference_frame.has_value() || e.reference_pixel_identity.has_value() != request.reference_frame.has_value()) return "campaign receipt temporal reference does not match the explicit frame contract";
    if (e.reference_pixel_identity && !valid_identity(*e.reference_pixel_identity)) return "campaign reference pixel identity is invalid";
    return std::nullopt;
}
} // namespace

std::string_view campaign_parent_reason_name(const CampaignParentReason reason) noexcept {
    switch (reason) {
        case CampaignParentReason::anchor_refresh: return "anchor-refresh";
        case CampaignParentReason::anchor_fallback: return "anchor-fallback";
        case CampaignParentReason::coverage_frontier: return "coverage-frontier";
        case CampaignParentReason::phenotype_neighbour: return "phenotype-neighbour";
        case CampaignParentReason::phenotype_direction: return "phenotype-direction";
    }
    return "invalid-reason";
}
CampaignProgress ExplorationCampaign::progress() const noexcept {
    return {static_cast<std::uint32_t>(candidates_.size()), static_cast<std::uint32_t>(evaluations_.size()), static_cast<std::uint32_t>(epochs_.size()),
        static_cast<std::uint32_t>(candidates_.size() - evaluations_.size()), static_cast<std::uint32_t>(archive_.cells.size()), request_.grid.x_bins * request_.grid.y_bins,
        radius_, evaluations_.size() == request_.candidate_budget};
}
const CampaignCandidate* ExplorationCampaign::candidate(const std::uint64_t ordinal) const noexcept {
    if (ordinal < request_.first_ordinal || ordinal - request_.first_ordinal >= candidates_.size()) return nullptr;
    return &candidates_[static_cast<std::size_t>(ordinal - request_.first_ordinal)];
}
const CampaignEvaluation* ExplorationCampaign::evaluation(const std::uint64_t ordinal) const noexcept {
    const auto it = std::lower_bound(evaluations_.begin(), evaluations_.end(), ordinal, [](const auto& value, const auto n) { return value.ordinal < n; });
    return it != evaluations_.end() && it->ordinal == ordinal ? &*it : nullptr;
}
std::vector<std::uint64_t> ExplorationCampaign::pending_ordinals() const {
    std::vector<std::uint64_t> result;
    for (const auto& c : candidates_) if (evaluation(c.ordinal) == nullptr) result.push_back(c.ordinal);
    return result;
}
std::optional<std::string> ExplorationCampaign::plan_epoch() {
    if (candidates_.size() >= request_.candidate_budget) return std::nullopt;
    const auto population = admissible_population(request_, anchor_, evaluations_);
    std::vector<std::uint64_t> parents;
    CampaignParentReason reason = CampaignParentReason::coverage_frontier;
    if (request_.intent.mode == PhenotypeSearchMode::coverage) {
        struct Frontier { std::uint64_t ordinal{}; std::uint32_t empty{}, uses{}; };
        std::set<std::uint32_t> occupied;
        for (const auto& c : archive_.cells) occupied.insert(c.y * request_.grid.x_bins + c.x);
        std::vector<Frontier> frontier;
        for (const auto& c : archive_.cells) {
            std::uint32_t empty = 0U;
            if (c.x > 0U && !occupied.contains(c.y * request_.grid.x_bins + c.x - 1U)) ++empty;
            if (c.x + 1U < request_.grid.x_bins && !occupied.contains(c.y * request_.grid.x_bins + c.x + 1U)) ++empty;
            if (c.y > 0U && !occupied.contains((c.y - 1U) * request_.grid.x_bins + c.x)) ++empty;
            if (c.y + 1U < request_.grid.y_bins && !occupied.contains((c.y + 1U) * request_.grid.x_bins + c.x)) ++empty;
            const auto uses = static_cast<std::uint32_t>(std::count_if(candidates_.begin(), candidates_.end(), [&c](const auto& task) { return task.parent_ordinal.value_or(kCampaignAnchorOrdinal) == c.representative_ordinal; }));
            frontier.push_back({c.representative_ordinal, empty, uses});
        }
        std::sort(frontier.begin(), frontier.end(), [](const auto& a, const auto& b) {
            if (a.empty != b.empty) return a.empty > b.empty;
            if (a.uses != b.uses) return a.uses < b.uses;
            return a.ordinal < b.ordinal;
        });
        for (const auto& p : frontier) parents.push_back(p.ordinal);
    } else {
        reason = request_.intent.mode == PhenotypeSearchMode::neighbour ? CampaignParentReason::phenotype_neighbour : CampaignParentReason::phenotype_direction;
        const auto query = query_phenotype_neighbours(population, request_.intent, population.size());
        if (!query.ok()) return query.error;
        std::set<std::string> pixels;
        for (const auto& n : query.neighbours) {
            if (pixels.insert(population[n.input_index].pixel_identity).second) parents.push_back(n.ordinal);
            if (parents.size() == 8U) break;
        }
    }
    const auto epoch = static_cast<std::uint32_t>(epochs_.size());
    const auto begin = candidates_.size();
    const auto count = std::min<std::size_t>(request_.epoch_size, request_.candidate_budget - begin);
    std::vector<CampaignCandidate> planned; planned.reserve(count);
    std::size_t bytes = genome_bytes_;
    for (std::size_t slot = 0U; slot < count; ++slot) {
        CampaignCandidate c; c.ordinal = request_.first_ordinal + begin + slot; c.epoch = epoch;
        std::uint64_t parent_ordinal = kCampaignAnchorOrdinal;
        if (request_.anchor_refresh_interval != 0U && (begin + slot) % request_.anchor_refresh_interval == 0U) c.parent_reason = CampaignParentReason::anchor_refresh;
        else if (parents.empty()) c.parent_reason = CampaignParentReason::anchor_fallback;
        else { parent_ordinal = parents[(begin + slot) % parents.size()]; c.parent_reason = reason; }
        const Genome* parent = &anchor_.genome;
        if (parent_ordinal != kCampaignAnchorOrdinal) {
            const auto* previous = candidate(parent_ordinal);
            if (previous == nullptr || !previous->derivation.genome || previous->epoch >= epoch) return "campaign parent must belong to a completed earlier epoch";
            c.parent_ordinal = parent_ordinal; parent = &*previous->derivation.genome;
        }
        c.derivation = excavate_genome(*parent, registry_, {request_.seed, c.ordinal, radius_, request_.family, request_.numeric_direction, request_.locks});
        if (!c.derivation.ok()) return "campaign candidate " + std::to_string(c.ordinal) + ": " + c.derivation.error;
        const auto size = serialize_canonical_genome(*c.derivation.genome).size();
        if (size > kMaximumCampaignGenomeBytes - bytes) return "campaign retained genomes exceed the 16 MiB canonical-text budget; reduce candidate count";
        bytes += size; planned.push_back(std::move(c));
    }
    for (auto& c : planned) candidates_.push_back(std::move(c));
    genome_bytes_ = bytes;
    return std::nullopt;
}
std::optional<std::string> ExplorationCampaign::apply_submission(const std::span<const CampaignEvaluation> results) {
    if (results.size() > kMaximumCampaignEpochSize) return "campaign submission exceeds the 64-receipt bound";
    for (const auto& e : results) {
        if (const auto error = evaluation_error(e, request_)) return error;
        const auto* task = candidate(e.ordinal);
        if (task == nullptr || task->derivation.record.result_genome_identity != e.genome_identity) return "campaign receipt does not match a planned ordinal/genome identity";
        const auto it = std::lower_bound(evaluations_.begin(), evaluations_.end(), e.ordinal, [](const auto& value, const auto n) { return value.ordinal < n; });
        if (it != evaluations_.end() && it->ordinal == e.ordinal) {
            if (*it != e) return "campaign receipt conflicts with an existing evaluation";
        } else evaluations_.insert(it, e);
    }
    if (evaluations_.size() != candidates_.size() || epochs_.size() * request_.epoch_size >= candidates_.size()) return std::nullopt;
    const auto begin = epochs_.size() * request_.epoch_size;
    const std::span<const CampaignEvaluation> previous(evaluations_.data(), begin);
    const auto population = admissible_population(request_, anchor_, evaluations_);
    auto next_archive = illuminate_phenotypes(population, request_.grid);
    if (!next_archive.ok()) return next_archive.error;
    CampaignEpochRecord record; record.epoch = static_cast<std::uint32_t>(epochs_.size());
    record.first_ordinal = request_.first_ordinal + begin; record.count = static_cast<std::uint32_t>(evaluations_.size() - begin);
    record.radius = radius_; record.occupied_before = static_cast<std::uint32_t>(archive_.cells.size()); record.occupied_after = static_cast<std::uint32_t>(next_archive.cells.size());
    for (std::size_t i = begin; i < evaluations_.size(); ++i) {
        if (assess_phenotype(evaluations_[i].descriptor, request_.intent).admissible) ++record.admissible; else ++record.rejected;
    }
    std::set<std::string> old_pixels;
    for (const auto& p : admissible_population(request_, anchor_, previous)) old_pixels.insert(p.pixel_identity);
    for (const auto& p : population) if (old_pixels.insert(p.pixel_identity).second) ++record.new_unique_pixels;
    const auto before = intent_extrema(request_, anchor_, previous), after = intent_extrema(request_, anchor_, evaluations_);
    record.nearest_distance_before = before.nearest; record.nearest_distance_after = after.nearest;
    record.directional_progress_before = before.directional; record.directional_progress_after = after.directional;
    if (request_.intent.mode == PhenotypeSearchMode::coverage) record.intent_progress = record.occupied_after > record.occupied_before;
    else if (request_.intent.mode == PhenotypeSearchMode::neighbour) record.intent_progress = after.nearest && (!before.nearest || *after.nearest < *before.nearest);
    else record.intent_progress = after.directional && (!before.directional || *after.directional > *before.directional);
    if (request_.adaptive_radius) {
        auto value = static_cast<unsigned>(radius_);
        if (record.intent_progress && value > 0U) --value;
        else if (!record.intent_progress && value < static_cast<unsigned>(MutationRadius::high)) ++value;
        radius_ = static_cast<MutationRadius>(value);
    }
    record.next_radius = radius_; epochs_.push_back(record); archive_ = std::move(next_archive);
    return plan_epoch();
}
std::optional<std::string> ExplorationCampaign::submit(const std::span<const CampaignEvaluation> results) {
    // A bounded copy makes the receipt/epoch/next-plan transition transactional.
    // No submitted result is adopted if any validation or planning step fails.
    auto staged = *this;
    if (const auto error = staged.apply_submission(results)) return error;
    *this = std::move(staged); return std::nullopt;
}
ExplorationCampaignResult start_exploration_campaign(ExplorationCampaignRequest request, CampaignAnchor anchor, const OperatorRegistry& registry) {
    if (request.policy_version != kExplorationCampaignVersion || !valid_identity(request.source_identity)) return {{}, "campaign policy/source identity is invalid"};
    if (request.candidate_budget == 0U || request.candidate_budget > kMaximumCampaignCandidates || request.epoch_size == 0U || request.epoch_size > kMaximumCampaignEpochSize) return {{}, "campaign needs 1..1024 candidates and 1..64 tasks per epoch"};
    if (request.first_ordinal > kCampaignAnchorOrdinal - request.candidate_budget) return {{}, "campaign mutation address range overflows the reserved anchor address"};
    if (request.frame_index > 4095U || (request.reference_frame && *request.reference_frame > 4095U)) return {{}, "campaign semantic frame/reference must be 0..4095"};
    if (request.anchor_refresh_interval > kMaximumCampaignCandidates || request.numeric_direction < -1 || request.numeric_direction > 1 ||
        static_cast<unsigned>(request.initial_radius) > static_cast<unsigned>(MutationRadius::high) || static_cast<unsigned>(request.family) > static_cast<unsigned>(GeneFamily::mask)) return {{}, "invalid campaign refresh/family/radius/numeric direction"};
    if (request.locks.operators.size() > kMaximumGenomeOperators || request.locks.parameters.size() > 256U) return {{}, "campaign locks exceed 64 operators or 256 parameter targets"};
    if (std::any_of(anchor.genome.operators.begin(), anchor.genome.operators.end(), [](const auto& op) { return op.parameters.size() > 256U; })) return {{}, "campaign anchor exceeds 256 parameters per operator"};
    if (const auto e = validate_genome(anchor.genome, registry)) return {{}, "campaign anchor genome: " + e->message};
    if (const auto e = evaluation_error({0U, genome_identity_hex(anchor.genome), anchor.pixel_identity, anchor.reference_pixel_identity, anchor.descriptor}, request)) return {{}, "campaign anchor: " + *e};
    if (auto e = grid_error(request.grid); !e.empty()) return {{}, std::move(e)};
    if (!request.intent.reference) request.intent.reference = anchor.descriptor;
    if (auto e = intent_error(request.intent); !e.empty()) return {{}, std::move(e)};
    if (request.intent.reference->has_temporal_reference != anchor.descriptor.has_temporal_reference) return {{}, "campaign target and anchor must have the same explicit temporal-reference availability"};
    if (!request.reference_frame && (request.grid.x_axis == PhenotypeAxis::temporal_change || request.grid.y_axis == PhenotypeAxis::temporal_change ||
        std::any_of(request.intent.constraints.begin(), request.intent.constraints.end(), [](const auto& c) { return c.axis == PhenotypeAxis::temporal_change; }))) return {{}, "temporal archive/constraint axes need an explicit reference frame"};
    request.locks = normalize_locks(std::move(request.locks));
    std::sort(request.intent.constraints.begin(), request.intent.constraints.end(), [](const auto& a, const auto& b) { return a.axis < b.axis; });
    ExplorationCampaign campaign; campaign.request_ = std::move(request); campaign.anchor_ = std::move(anchor); campaign.registry_ = registry;
    campaign.radius_ = campaign.request_.initial_radius; campaign.genome_bytes_ = serialize_canonical_genome(campaign.anchor_.genome).size();
    if (campaign.genome_bytes_ > 1024U * 1024U) return {{}, "campaign anchor canonical genome exceeds 1 MiB"};
    campaign.identity_ = sha256_hex("FAULTMINE-EXPLORATION-CAMPAIGN-v1\n" + immutable_json(campaign.request_, campaign.anchor_));
    campaign.archive_ = illuminate_phenotypes(admissible_population(campaign.request_, campaign.anchor_, {}), campaign.request_.grid);
    if (const auto e = campaign.plan_epoch()) return {{}, *e};
    return {std::move(campaign), {}};
}
std::string ExplorationCampaign::serialize_checkpoint() const {
    std::string payload = "{\"checkpoint_version\":1,\"campaign_identity\":" + quote(identity_) + ",\"request\":" + request_json(request_) + ",\"anchor\":" + anchor_json(anchor_) + ",\"evaluations\":[";
    for (std::size_t i = 0U; i < evaluations_.size(); ++i) { if (i) payload += ','; payload += evaluation_json(evaluations_[i]); }
    payload += "]}";
    return "{\"checkpoint_identity\":" + quote(sha256_hex("FAULTMINE-EXPLORATION-CHECKPOINT-v1\n" + payload)) + ",\"payload\":" + payload + "}\n";
}

namespace {
struct CampaignParseFailure { std::string message; };
[[noreturn]] void bad(const std::string& message) { throw CampaignParseFailure{message}; }
const json::Value& required(const json::Value& object, const std::string_view name) {
    const auto it = std::find_if(object.object.begin(), object.object.end(), [name](const auto& p) { return p.first == name; });
    if (object.type != json::ValueType::object || it == object.object.end()) bad("missing campaign field: " + std::string{name});
    return it->second;
}
void exact(const json::Value& object, const std::initializer_list<std::string_view> names) {
    if (object.type != json::ValueType::object || object.object.size() != names.size()) bad("campaign object contains missing or unknown fields");
    for (const auto name : names) static_cast<void>(required(object, name));
}
std::string string_value(const json::Value& value) {
    if (value.type != json::ValueType::string) bad("campaign field must be text");
    return value.text;
}
std::uint64_t unsigned_value(const json::Value& value) {
    if (value.type != json::ValueType::number || value.text.empty() || value.text.front() == '-') bad("campaign field must be an unsigned integer");
    std::uint64_t n{}; const auto r = std::from_chars(value.text.data(), value.text.data() + value.text.size(), n);
    if (r.ec != std::errc{} || r.ptr != value.text.data() + value.text.size()) bad("campaign unsigned integer overflow or invalid syntax");
    return n;
}
std::uint32_t unsigned32(const json::Value& value) {
    const auto n = unsigned_value(value); if (n > std::numeric_limits<std::uint32_t>::max()) bad("campaign uint32 overflow"); return static_cast<std::uint32_t>(n);
}
int integer_value(const json::Value& value) {
    if (value.type != json::ValueType::number) bad("campaign field must be an integer");
    int n{}; const auto r = std::from_chars(value.text.data(), value.text.data() + value.text.size(), n);
    if (r.ec != std::errc{} || r.ptr != value.text.data() + value.text.size()) bad("campaign integer overflow or invalid syntax");
    return n;
}
bool boolean_value(const json::Value& value) { if (value.type != json::ValueType::boolean) bad("campaign field must be boolean"); return value.boolean; }
std::optional<std::uint64_t> nullable_number(const json::Value& value) { return value.type == json::ValueType::null_value ? std::nullopt : std::optional<std::uint64_t>{unsigned_value(value)}; }
std::optional<std::string> nullable_text(const json::Value& value) { return value.type == json::ValueType::null_value ? std::nullopt : std::optional<std::string>{string_value(value)}; }
const std::vector<json::Value>& array_value(const json::Value& value, const std::size_t maximum) {
    if (value.type != json::ValueType::array || value.array.size() > maximum) bad("campaign array has wrong type or exceeds its resource bound");
    return value.array;
}
PhenotypeAxis axis_parse(const json::Value& value) { const auto a = parse_phenotype_axis(string_value(value)); if (!a) bad("unknown phenotype axis"); return *a; }
MutationRadius radius_parse(const json::Value& value) {
    const auto s = string_value(value);
    if (s == "low") return MutationRadius::low;
    if (s == "medium") return MutationRadius::medium;
    if (s == "high") return MutationRadius::high;
    bad("unknown campaign mutation radius");
}
std::string value_json(const json::Value& value) {
    switch (value.type) {
        case json::ValueType::null_value: return "null";
        case json::ValueType::boolean: return boolean(value.boolean);
        case json::ValueType::number: return value.text;
        case json::ValueType::string: return quote(value.text);
        case json::ValueType::array: {
            std::string s = "["; for (std::size_t i = 0U; i < value.array.size(); ++i) { if (i) s += ','; s += value_json(value.array[i]); } return s + ']';
        }
        case json::ValueType::object: {
            std::string s = "{"; for (std::size_t i = 0U; i < value.object.size(); ++i) { if (i) s += ','; s += quote(value.object[i].first) + ':' + value_json(value.object[i].second); } return s + '}';
        }
    }
    bad("unsupported JSON value");
}
PhenotypeDescriptor descriptor_parse(const json::Value& value) {
    exact(value, {"version", "has_temporal_reference", "values"});
    PhenotypeDescriptor d; d.version = unsigned32(required(value, "version")); d.has_temporal_reference = boolean_value(required(value, "has_temporal_reference"));
    const auto& values = array_value(required(value, "values"), kPhenotypeDimensions);
    if (values.size() != kPhenotypeDimensions) bad("phenotype descriptor must have exactly 48 components");
    for (std::size_t i = 0U; i < values.size(); ++i) d.values[i] = unsigned32(values[i]);
    if (!valid_descriptor(d)) bad("invalid campaign phenotype descriptor values/version");
    return d;
}
MutationLocks locks_parse(const json::Value& value) {
    exact(value, {"operators", "parameters"}); MutationLocks result;
    for (const auto& item : array_value(required(value, "operators"), kMaximumGenomeOperators)) {
        const auto id = InstanceId::parse(string_value(item)); if (!id) bad("invalid campaign operator lock identity"); result.operators.push_back(*id);
    }
    for (const auto& item : array_value(required(value, "parameters"), 256U)) {
        exact(item, {"instance_id", "parameter"}); const auto id = InstanceId::parse(string_value(required(item, "instance_id")));
        const auto name = string_value(required(item, "parameter")); if (!id || name.empty() || name.size() > 256U) bad("invalid campaign parameter lock"); result.parameters.push_back({*id, name});
    }
    auto normalized = normalize_locks(result);
    if (normalized.operators.size() != result.operators.size() || normalized.parameters.size() != result.parameters.size()) bad("duplicate campaign lock target");
    return normalized;
}
IlluminationGrid grid_parse(const json::Value& value) {
    exact(value, {"x_axis", "y_axis", "x_bins", "y_bins", "x_min", "x_max", "y_min", "y_max"});
    IlluminationGrid g; g.x_axis = axis_parse(required(value, "x_axis")); g.y_axis = axis_parse(required(value, "y_axis"));
    g.x_bins = unsigned32(required(value, "x_bins")); g.y_bins = unsigned32(required(value, "y_bins"));
    g.x_min = unsigned32(required(value, "x_min")); g.x_max = unsigned32(required(value, "x_max"));
    g.y_min = unsigned32(required(value, "y_min")); g.y_max = unsigned32(required(value, "y_max")); return g;
}
PhenotypeSearchIntent intent_parse(const json::Value& value) {
    exact(value, {"mode", "reference", "weights", "maximum_distance", "direction_axis", "direction", "minimum_progress", "constraints"});
    PhenotypeSearchIntent i; const auto mode = parse_phenotype_search_mode(string_value(required(value, "mode"))); if (!mode) bad("unknown campaign search mode"); i.mode = *mode;
    i.reference = descriptor_parse(required(value, "reference"));
    const auto& weights = array_value(required(value, "weights"), kPhenotypeDistanceGroups); if (weights.size() != kPhenotypeDistanceGroups) bad("campaign needs exactly eight distance weights");
    for (std::size_t n = 0U; n < weights.size(); ++n) i.weights.values[n] = unsigned32(weights[n]);
    i.maximum_distance = nullable_number(required(value, "maximum_distance")); i.direction_axis = axis_parse(required(value, "direction_axis"));
    i.direction = integer_value(required(value, "direction")); i.minimum_progress = unsigned32(required(value, "minimum_progress"));
    for (const auto& c : array_value(required(value, "constraints"), 7U)) { exact(c, {"axis", "minimum", "maximum"}); i.constraints.push_back({axis_parse(required(c, "axis")), unsigned32(required(c, "minimum")), unsigned32(required(c, "maximum"))}); }
    return i;
}
ExplorationCampaignRequest request_parse(const json::Value& value) {
    exact(value, {"policy_version", "source_identity", "frame_index", "reference_frame", "seed", "first_ordinal", "candidate_budget", "epoch_size", "family", "numeric_direction", "locks", "initial_radius", "adaptive_radius", "anchor_refresh_interval", "grid", "intent"});
    ExplorationCampaignRequest r; r.policy_version = unsigned32(required(value, "policy_version")); r.source_identity = string_value(required(value, "source_identity"));
    r.frame_index = unsigned_value(required(value, "frame_index")); r.reference_frame = nullable_number(required(value, "reference_frame"));
    const auto seed = RootSeed::parse(string_value(required(value, "seed"))); if (!seed) bad("invalid campaign seed"); r.seed = *seed;
    r.first_ordinal = unsigned_value(required(value, "first_ordinal")); r.candidate_budget = unsigned32(required(value, "candidate_budget")); r.epoch_size = unsigned32(required(value, "epoch_size"));
    const auto family = parse_gene_family(string_value(required(value, "family"))); if (!family) bad("invalid campaign family"); r.family = *family;
    r.numeric_direction = integer_value(required(value, "numeric_direction")); r.locks = locks_parse(required(value, "locks")); r.initial_radius = radius_parse(required(value, "initial_radius"));
    r.adaptive_radius = boolean_value(required(value, "adaptive_radius")); r.anchor_refresh_interval = unsigned32(required(value, "anchor_refresh_interval"));
    r.grid = grid_parse(required(value, "grid")); r.intent = intent_parse(required(value, "intent")); return r;
}
CampaignAnchor anchor_parse(const json::Value& value, const OperatorRegistry& registry) {
    exact(value, {"genome", "pixel_identity", "reference_pixel_identity", "descriptor"});
    CampaignAnchor a; const auto genome = parse_genome(value_json(required(value, "genome")), registry);
    if (!genome.ok()) bad("campaign anchor genome: " + genome.error->message);
    a.genome = *genome.genome; a.pixel_identity = string_value(required(value, "pixel_identity"));
    a.reference_pixel_identity = nullable_text(required(value, "reference_pixel_identity")); a.descriptor = descriptor_parse(required(value, "descriptor")); return a;
}
CampaignEvaluation evaluation_parse(const json::Value& value) {
    exact(value, {"ordinal", "genome_identity", "pixel_identity", "reference_pixel_identity", "descriptor"});
    CampaignEvaluation e; e.ordinal = unsigned_value(required(value, "ordinal")); e.genome_identity = string_value(required(value, "genome_identity"));
    e.pixel_identity = string_value(required(value, "pixel_identity")); e.reference_pixel_identity = nullable_text(required(value, "reference_pixel_identity")); e.descriptor = descriptor_parse(required(value, "descriptor")); return e;
}
} // namespace
ExplorationCampaignResult resume_exploration_campaign(const std::string_view checkpoint, const OperatorRegistry& registry) {
    if (checkpoint.size() > kMaximumCampaignCheckpointBytes) return {{}, "campaign checkpoint exceeds 8 MiB"};
    if (const auto error = checkpoint_preflight(checkpoint)) return {{}, *error};
    const auto parsed = json::parse(checkpoint);
    if (!parsed.value) return {{}, "invalid campaign checkpoint JSON: " + parsed.error->message};
    try {
        const auto& document = *parsed.value; exact(document, {"checkpoint_identity", "payload"});
        const auto checksum = string_value(required(document, "checkpoint_identity")); if (!valid_identity(checksum)) bad("invalid checkpoint identity");
        const auto& payload = required(document, "payload"); exact(payload, {"checkpoint_version", "campaign_identity", "request", "anchor", "evaluations"});
        if (unsigned32(required(payload, "checkpoint_version")) != kExplorationCampaignVersion) bad("unsupported campaign checkpoint version");
        const auto identity = string_value(required(payload, "campaign_identity"));
        auto started = start_exploration_campaign(request_parse(required(payload, "request")), anchor_parse(required(payload, "anchor"), registry), registry);
        if (!started.ok()) return started;
        auto& campaign = *started.campaign;
        if (campaign.identity() != identity) bad("campaign immutable request/anchor identity mismatch");
        std::vector<CampaignEvaluation> evaluations;
        for (const auto& item : array_value(required(payload, "evaluations"), kMaximumCampaignCandidates)) {
            auto e = evaluation_parse(item);
            if (!evaluations.empty() && evaluations.back().ordinal >= e.ordinal) bad("campaign checkpoint receipts must have unique increasing ordinals");
            evaluations.push_back(std::move(e));
        }
        std::size_t next = 0U;
        while (next < evaluations.size()) {
            const auto limit = campaign.candidates().back().ordinal; const auto begin = next;
            while (next < evaluations.size() && evaluations[next].ordinal <= limit) ++next;
            if (next == begin) bad("checkpoint has later-epoch receipts before the current epoch is complete");
            if (const auto error = campaign.submit(std::span<const CampaignEvaluation>{evaluations.data() + begin, next - begin})) bad(*error);
        }
        constexpr std::string_view prefix = "{\"checkpoint_identity\":\"";
        const auto canonical = campaign.serialize_checkpoint();
        if (canonical.substr(prefix.size(), 64U) != checksum) bad("campaign checkpoint receipt digest mismatch");
        return started;
    } catch (const CampaignParseFailure& failure) { return {{}, failure.message}; }
}
} // namespace faultmine::core
