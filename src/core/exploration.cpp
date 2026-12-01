#include "faultmine/exploration.hpp"
#include "json.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <numeric>
#include <set>
#include <utility>

namespace faultmine::core {
namespace {
constexpr std::uint32_t kScale = 65535U;
constexpr std::array<std::size_t, 9U> kGroups{0U, 8U, 20U, 36U, 38U, 41U, 43U, 46U, 48U};
constexpr std::array<std::string_view, kPhenotypeDimensions> kFeatureNames{
    "luma-0", "luma-1", "luma-2", "luma-3", "luma-4", "luma-5", "luma-6", "luma-7",
    "red-0", "red-1", "red-2", "red-3", "green-0", "green-1", "green-2", "green-3",
    "blue-0", "blue-1", "blue-2", "blue-3",
    "cell-0-0", "cell-1-0", "cell-2-0", "cell-3-0", "cell-0-1", "cell-1-1", "cell-2-1", "cell-3-1",
    "cell-0-2", "cell-1-2", "cell-2-2", "cell-3-2", "cell-0-3", "cell-1-3", "cell-2-3", "cell-3-3",
    "horizontal-edge", "vertical-edge", "red-green-separation", "green-blue-separation",
    "blue-red-separation", "horizontal-asymmetry", "vertical-asymmetry", "eight-pixel-seams",
    "second-difference", "luma-dispersion", "temporal-mean-change", "temporal-changed-fraction"};
constexpr std::array<std::string_view, kPhenotypeDistanceGroups> kGroupNames{
    "luminance", "colour", "layout", "edges", "channel-separation", "symmetry", "texture", "temporal"};
std::uint32_t abs_difference(const std::uint32_t a, const std::uint32_t b) noexcept { return a > b ? a - b : b - a; }
std::uint32_t fraction(const std::uint64_t sum, const std::uint64_t denominator) noexcept {
    return denominator == 0U ? 0U : static_cast<std::uint32_t>((sum * kScale + denominator / 2U) / denominator);
}
std::uint32_t luma(const ImageBuffer& image, const std::size_t offset) noexcept {
    return (54U * image.bytes[offset] + 183U * image.bytes[offset + 1U] + 19U * image.bytes[offset + 2U] + 128U) >> 8U;
}
bool valid_descriptor(const PhenotypeDescriptor& descriptor) noexcept {
    return descriptor.version == kPhenotypeDescriptorVersion &&
        std::all_of(descriptor.values.begin(), descriptor.values.end(), [](const std::uint32_t v) { return v <= kScale; }) &&
        (descriptor.has_temporal_reference || (descriptor.values[46U] == 0U && descriptor.values[47U] == 0U));
}
bool valid_weights(const PhenotypeWeights& weights) noexcept {
    return std::all_of(weights.values.begin(), weights.values.end(), [](const std::uint32_t v) { return v <= 1024U; });
}
bool valid_identity(const std::string_view value) noexcept {
    return value.size() == 64U && std::all_of(value.begin(), value.end(), [](const char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}
bool valid_family(const GeneFamily family) noexcept {
    return static_cast<unsigned int>(family) <= static_cast<unsigned int>(GeneFamily::mask);
}
bool valid_radius(const MutationRadius radius) noexcept {
    return static_cast<unsigned int>(radius) <= static_cast<unsigned int>(MutationRadius::high);
}
bool operator_locked(const MutationLocks& locks, const InstanceId id) noexcept {
    return std::find(locks.operators.begin(), locks.operators.end(), id) != locks.operators.end();
}
bool parameter_locked(const MutationLocks& locks, const InstanceId id, const std::string_view name) noexcept {
    return operator_locked(locks, id) || std::any_of(locks.parameters.begin(), locks.parameters.end(),
        [id, name](const MutationParameterLock& lock) { return lock.instance_id == id && lock.parameter == name; });
}
const OperatorInstance* find_instance(const Genome& genome, const InstanceId id) noexcept {
    const auto found = std::find_if(genome.operators.begin(), genome.operators.end(),
        [id](const OperatorInstance& instance) { return instance.instance_id == id; });
    return found == genome.operators.end() ? nullptr : &*found;
}
std::string validate_locks(const Genome& genome, const MutationLocks& locks) {
    if (locks.operators.size() > kMaximumGenomeOperators || locks.parameters.size() > 4096U) return "exploration lock count exceeds the bounded contract";
    for (const auto id : locks.operators) if (find_instance(genome, id) == nullptr) return "operator lock targets an absent primary instance";
    for (const auto& lock : locks.parameters) {
        const auto* instance = find_instance(genome, lock.instance_id);
        if (instance == nullptr || instance->parameters.find(lock.parameter) == instance->parameters.end()) return "parameter lock targets an absent primary gene";
    }
    return {};
}
MutationLocks normalized_locks(MutationLocks locks) {
    const auto less_id = [](const InstanceId a, const InstanceId b) { return a.high < b.high || (a.high == b.high && a.low < b.low); };
    std::sort(locks.operators.begin(), locks.operators.end(), less_id);
    locks.operators.erase(std::unique(locks.operators.begin(), locks.operators.end()), locks.operators.end());
    std::sort(locks.parameters.begin(), locks.parameters.end(), [&less_id](const auto& a, const auto& b) {
        return a.instance_id == b.instance_id ? a.parameter < b.parameter : less_id(a.instance_id, b.instance_id);
    });
    locks.parameters.erase(std::unique(locks.parameters.begin(), locks.parameters.end()), locks.parameters.end());
    return locks;
}
std::uint64_t signed_key(const std::int64_t value) noexcept {
    constexpr std::uint64_t half = std::uint64_t{1U} << 63U;
    return value < 0 ? static_cast<std::uint64_t>(value - std::numeric_limits<std::int64_t>::min()) : half + static_cast<std::uint64_t>(value);
}
std::int64_t key_signed(const std::uint64_t value) noexcept {
    constexpr std::uint64_t half = std::uint64_t{1U} << 63U;
    return value < half ? std::numeric_limits<std::int64_t>::min() + static_cast<std::int64_t>(value) : static_cast<std::int64_t>(value - half);
}
std::uint64_t interpolate_unsigned(const std::uint64_t a, const std::uint64_t b, const std::uint32_t n, const std::uint32_t d) noexcept {
    const std::uint64_t distance = a > b ? a - b : b - a;
    const std::uint64_t step = (distance / d) * n + ((distance % d) * n) / d;
    return b >= a ? a + step : a - step;
}
std::uint64_t directed_unsigned(const std::uint64_t before, const std::uint64_t candidate,
    const std::uint64_t minimum, const std::uint64_t maximum, const int direction) noexcept {
    const std::uint64_t distance = before > candidate ? before - candidate : candidate - before;
    return direction > 0 ? before + std::min(distance, maximum - before) : before - std::min(distance, before - minimum);
}
bool is_ranged_numeric(const ParameterDescriptor& descriptor) noexcept {
    return descriptor.mutation.domain == MutationDomain::signed_range || descriptor.mutation.domain == MutationDomain::unsigned_range;
}
std::string compatibility_error(const Genome& first, const Genome& second, const OperatorRegistry& registry) {
    for (const auto* genome : {&first, &second}) if (const auto error = validate_genome(*genome, registry)) return error->path + ": " + error->message;
    if (first.operators.size() != second.operators.size()) return "compatible-genome operation requires equal operator counts";
    for (std::size_t i = 0U; i < first.operators.size(); ++i) {
        const auto& a = first.operators[i]; const auto& b = second.operators[i];
        if (a.instance_id != b.instance_id || a.type_id != b.type_id || a.type_version != b.type_version || a.parameters.size() != b.parameters.size())
            return "compatible-genome operation requires matching ordered instance/type/version/parameter keys";
        for (const auto& [name, value] : a.parameters) {
            const auto other = b.parameters.find(name);
            if (other == b.parameters.end() || parameter_kind(other->second) != parameter_kind(value)) return "compatible-genome operation requires matching typed parameter keys";
        }
    }
    return {};
}
void finish_result(ExplorationResult& result, Genome child, const Genome& parent) {
    result.changed = child != parent;
    if (!result.changed) result.no_change_reason = "no unlocked eligible gene changed under this explicit exploration request";
    result.record.result_genome_identity = genome_identity_hex(child);
    result.genome = std::move(child);
}
bool family_matches(const GeneFamily wanted, const GeneFamily actual) noexcept { return wanted == GeneFamily::all || wanted == actual; }
const json::Value* field(const json::Value& object, const std::string_view key) noexcept {
    const auto found = std::find_if(object.object.begin(), object.object.end(), [key](const auto& entry) { return entry.first == key; });
    return found == object.object.end() ? nullptr : &found->second;
}
bool exact_keys(const json::Value& object, const std::span<const std::string_view> keys) noexcept {
    return object.type == json::ValueType::object && object.object.size() == keys.size() &&
        std::all_of(keys.begin(), keys.end(), [&object](const auto key) { return field(object, key) != nullptr; });
}
bool read_u64(const json::Value* value, std::uint64_t& output) noexcept {
    if (value == nullptr || value->type != json::ValueType::number || value->text.empty() || value->text.front() == '-') return false;
    const auto result = std::from_chars(value->text.data(), value->text.data() + value->text.size(), output);
    return result.ec == std::errc{} && result.ptr == value->text.data() + value->text.size();
}
bool read_i32(const json::Value* value, int& output) noexcept {
    if (value == nullptr || value->type != json::ValueType::number) return false;
    const auto result = std::from_chars(value->text.data(), value->text.data() + value->text.size(), output);
    return result.ec == std::errc{} && result.ptr == value->text.data() + value->text.size();
}
std::optional<std::string> read_text(const json::Value* value) {
    return value != nullptr && value->type == json::ValueType::string ? std::optional<std::string>{value->text} : std::nullopt;
}
std::string validate_record_shape(const ExplorationRecord& record) {
    if (record.policy_version != kExplorationPolicyVersion || !valid_identity(record.result_genome_identity) || !valid_family(record.family) ||
        !valid_radius(record.radius) || record.direction < -1 || record.direction > 1 || record.denominator == 0U || record.numerator > record.denominator)
        return "unsupported or invalid exploration record field";
    if (record.operation != "excavation" && record.operation != "morph" && record.operation != "family-crossover") return "unsupported exploration operation";
    const std::size_t parent_count = record.operation == "excavation" ? 1U : 2U;
    if (record.ordered_parent_identities.size() != parent_count || !std::all_of(record.ordered_parent_identities.begin(), record.ordered_parent_identities.end(), valid_identity))
        return "exploration record has invalid ordered parent identities";
    if (record.operation == "excavation") {
        if (record.numerator != 0U || record.denominator != 1U) return "excavation record contains irrelevant morph state";
    } else if (record.seed.value != 0U || record.ordinal != 0U || record.radius != MutationRadius::low || record.direction != 0) return "non-excavation record contains irrelevant mutation state";
    if (record.operation == "morph" && record.family != GeneFamily::all) return "morph record contains irrelevant family state";
    if (record.operation == "family-crossover" && (record.numerator != 0U || record.denominator != 1U)) return "family crossover record contains irrelevant morph state";
    if (record.locks.operators.size() > kMaximumGenomeOperators || record.locks.parameters.size() > 4096U) return "exploration record exceeds lock count ceiling";
    return {};
}
}  // namespace

PhenotypeResult describe_phenotype(const ImageBuffer& image, const ImageBuffer* previous) {
    if (const auto error = validate_canonical_image(image)) return {{}, error->message};
    if (previous != nullptr) {
        if (const auto error = validate_canonical_image(*previous)) return {{}, "temporal reference: " + error->message};
        if (previous->width != image.width || previous->height != image.height) return {{}, "temporal reference dimensions differ"};
    }
    PhenotypeDescriptor result; result.has_temporal_reference = previous != nullptr;
    const std::uint64_t count = static_cast<std::uint64_t>(image.width) * image.height;
    std::array<std::uint64_t, 20U> histograms{};
    std::array<std::uint64_t, 16U> cells{}, cell_counts{};
    std::array<std::uint64_t, 12U> sums{}, samples{};
    for (std::uint32_t y = 0U; y < image.height; ++y) {
        for (std::uint32_t x = 0U; x < image.width; ++x) {
            const std::size_t offset = (static_cast<std::size_t>(y) * image.width + x) * 4U;
            const std::uint32_t value = luma(image, offset);
            ++histograms[value / 32U];
            for (std::size_t channel = 0U; channel < 3U; ++channel) ++histograms[8U + channel * 4U + image.bytes[offset + channel] / 64U];
            const std::size_t cx = static_cast<std::size_t>((static_cast<std::uint64_t>(x) * 4U) / image.width);
            const std::size_t cy = static_cast<std::size_t>((static_cast<std::uint64_t>(y) * 4U) / image.height);
            cells[cy * 4U + cx] += value; ++cell_counts[cy * 4U + cx];
            if (x > 0U) { sums[0U] += abs_difference(value, luma(image, offset - 4U)); ++samples[0U]; }
            if (y > 0U) { sums[1U] += abs_difference(value, luma(image, offset - static_cast<std::size_t>(image.row_stride))); ++samples[1U]; }
            sums[2U] += abs_difference(image.bytes[offset], image.bytes[offset + 1U]);
            sums[3U] += abs_difference(image.bytes[offset + 1U], image.bytes[offset + 2U]);
            sums[4U] += abs_difference(image.bytes[offset + 2U], image.bytes[offset]);
            const std::size_t mirror_x = (static_cast<std::size_t>(y) * image.width + (image.width - 1U - x)) * 4U;
            const std::size_t mirror_y = (static_cast<std::size_t>(image.height - 1U - y) * image.width + x) * 4U;
            sums[5U] += abs_difference(value, luma(image, mirror_x)); sums[6U] += abs_difference(value, luma(image, mirror_y));
            if (x > 0U && x % 8U == 0U) { sums[7U] += abs_difference(value, luma(image, offset - 4U)); ++samples[7U]; }
            if (y > 0U && y % 8U == 0U) { sums[7U] += abs_difference(value, luma(image, offset - static_cast<std::size_t>(image.row_stride))); ++samples[7U]; }
            if (x > 0U && x + 1U < image.width) { sums[8U] += abs_difference(2U * value, luma(image, offset - 4U) + luma(image, offset + 4U)); ++samples[8U]; }
            if (y > 0U && y + 1U < image.height) {
                sums[8U] += abs_difference(2U * value, luma(image, offset - static_cast<std::size_t>(image.row_stride)) + luma(image, offset + static_cast<std::size_t>(image.row_stride))); ++samples[8U];
            }
            if (previous != nullptr) {
                bool changed = false;
                for (std::size_t channel = 0U; channel < 3U; ++channel) {
                    sums[10U] += abs_difference(image.bytes[offset + channel], previous->bytes[offset + channel]);
                    changed = changed || image.bytes[offset + channel] != previous->bytes[offset + channel];
                }
                if (changed) ++sums[11U];
            }
        }
    }
    for (std::size_t i = 0U; i < 20U; ++i) result.values[i] = fraction(histograms[i], count);
    for (std::size_t i = 0U; i < 16U; ++i) result.values[20U + i] = fraction(cells[i], cell_counts[i] * 255U);
    for (std::size_t i = 2U; i <= 6U; ++i) samples[i] = count;
    for (std::size_t i = 0U; i <= 8U; ++i) result.values[36U + i] = fraction(sums[i], samples[i] * (i == 8U ? 510U : 255U));
    std::uint64_t concentration = 0U;
    for (std::size_t i = 0U; i < 8U; ++i) concentration += static_cast<std::uint64_t>(result.values[i]) * result.values[i];
    result.values[45U] = kScale - static_cast<std::uint32_t>(std::min<std::uint64_t>(kScale, (concentration + kScale / 2U) / kScale));
    result.values[46U] = fraction(sums[10U], count * 3U * 255U); result.values[47U] = fraction(sums[11U], count);
    return {result, {}};
}
std::string_view phenotype_feature_name(const std::size_t index) noexcept { return index < kFeatureNames.size() ? kFeatureNames[index] : "invalid-feature"; }
std::string_view phenotype_distance_group_name(const std::size_t index) noexcept { return index < kGroupNames.size() ? kGroupNames[index] : "invalid-group"; }
std::optional<PhenotypeDistance> phenotype_distance(const PhenotypeDescriptor& left, const PhenotypeDescriptor& right, const PhenotypeWeights& weights) noexcept {
    if (!valid_descriptor(left) || !valid_descriptor(right) || !valid_weights(weights)) return std::nullopt;
    PhenotypeDistance result;
    for (std::size_t group = 0U; group < kPhenotypeDistanceGroups; ++group) {
        if (group == 7U && (!left.has_temporal_reference || !right.has_temporal_reference)) continue;
        std::uint64_t total = 0U;
        for (std::size_t i = kGroups[group]; i < kGroups[group + 1U]; ++i) total += abs_difference(left.values[i], right.values[i]);
        const std::size_t dimensions = kGroups[group + 1U] - kGroups[group];
        result.components[group] = static_cast<std::uint32_t>((total + dimensions / 2U) / dimensions);
        result.weighted_total += static_cast<std::uint64_t>(result.components[group]) * weights.values[group];
    }
    return result;
}
std::string_view phenotype_axis_name(const PhenotypeAxis axis) noexcept {
    switch (axis) {
        case PhenotypeAxis::brightness: return "brightness";
        case PhenotypeAxis::edge_energy: return "edge-energy";
        case PhenotypeAxis::colour_separation: return "colour-separation";
        case PhenotypeAxis::spatial_variation: return "spatial-variation";
        case PhenotypeAxis::asymmetry: return "asymmetry";
        case PhenotypeAxis::block_seams: return "block-seams";
        case PhenotypeAxis::temporal_change: return "temporal-change";
    }
    return "invalid-axis";
}
std::optional<std::array<std::uint32_t, 2U>> project_phenotype(const PhenotypeDescriptor& descriptor, const PhenotypeAxis x, const PhenotypeAxis y) noexcept {
    if (!valid_descriptor(descriptor)) return std::nullopt;
    const auto axis_value = [&descriptor](const PhenotypeAxis axis) -> std::optional<std::uint32_t> {
        const auto& v = descriptor.values;
        switch (axis) {
            case PhenotypeAxis::brightness: {
                std::uint64_t sum = 0U;
                for (std::size_t i = 0U; i < 8U; ++i) sum += static_cast<std::uint64_t>(v[i]) * (2U * i + 1U);
                return static_cast<std::uint32_t>(std::min<std::uint64_t>(kScale, (sum + 8U) / 16U));
            }
            case PhenotypeAxis::edge_energy: return (v[36U] + v[37U] + 1U) / 2U;
            case PhenotypeAxis::colour_separation: return (v[38U] + v[39U] + v[40U] + 1U) / 3U;
            case PhenotypeAxis::spatial_variation: {
                const auto bounds = std::minmax_element(v.begin() + 20, v.begin() + 36); return *bounds.second - *bounds.first;
            }
            case PhenotypeAxis::asymmetry: return (v[41U] + v[42U] + 1U) / 2U;
            case PhenotypeAxis::block_seams: return v[43U];
            case PhenotypeAxis::temporal_change:
                if (!descriptor.has_temporal_reference) return std::nullopt;
                return (v[46U] + v[47U] + 1U) / 2U;
        }
        return std::nullopt;
    };
    const auto xv = axis_value(x), yv = axis_value(y);
    if (!xv.has_value() || !yv.has_value()) return std::nullopt;
    return std::array<std::uint32_t, 2U>{*xv, *yv};
}

NoveltySelection select_phenotype_novelty(const std::span<const PhenotypeSpecimen> population, const std::size_t count,
    const PhenotypeWeights& weights, const std::span<const PhenotypeDescriptor> archive) {
    NoveltySelection result;
    if (population.size() > kMaximumPhenotypePopulation || archive.size() > kMaximumPhenotypePopulation || count > kMaximumPhenotypePopulation || !valid_weights(weights)) {
        result.error = "phenotype population/archive/selection or weights exceed resource bounds"; return result;
    }
    if (population.size() * (archive.size() + std::min(count, population.size())) > 8U * 1024U * 1024U) {
        result.error = "novelty request exceeds 8 Mi descriptor-distance evaluations; reduce selection/archive/population"; return result;
    }
    for (const auto& item : population) {
        if (!valid_descriptor(item.descriptor) || !valid_identity(item.genome_identity) || !valid_identity(item.pixel_identity)) {
            result.error = "invalid phenotype descriptor or specimen identity"; return result;
        }
    }
    for (const auto& descriptor : archive) if (!valid_descriptor(descriptor)) { result.error = "invalid archive descriptor"; return result; }
    std::vector<std::size_t> order(population.size());
    std::iota(order.begin(), order.end(), 0U);
    std::sort(order.begin(), order.end(), [&population](const std::size_t a, const std::size_t b) {
        const auto& left = population[a]; const auto& right = population[b];
        if (left.ordinal != right.ordinal) return left.ordinal < right.ordinal;
        if (left.genome_identity != right.genome_identity) return left.genome_identity < right.genome_identity;
        return left.pixel_identity < right.pixel_identity;
    });
    for (std::size_t i = 1U; i < order.size(); ++i) {
        if (population[order[i - 1U]].ordinal == population[order[i]].ordinal) { result.error = "phenotype population contains duplicate specimen ordinals"; return result; }
    }
    std::set<std::string> seen_pixels;
    std::vector<std::size_t> representatives;
    for (const auto index : order) if (seen_pixels.insert(population[index].pixel_identity).second) representatives.push_back(index);
    std::vector<std::uint64_t> nearest(representatives.size(), std::numeric_limits<std::uint64_t>::max());
    std::vector<bool> selected(representatives.size(), false);
    for (std::size_t i = 0U; i < representatives.size(); ++i) {
        for (const auto& reference : archive) nearest[i] = std::min(nearest[i], phenotype_distance(population[representatives[i]].descriptor, reference, weights)->weighted_total);
    }
    const std::size_t wanted = std::min(count, representatives.size());
    for (std::size_t iteration = 0U; iteration < wanted; ++iteration) {
        std::size_t best = representatives.size();
        for (std::size_t i = 0U; i < representatives.size(); ++i) if (!selected[i] && (best == representatives.size() || nearest[i] > nearest[best])) best = i;
        selected[best] = true;
        result.indices.push_back(representatives[best]);
        result.entry_distances.push_back(nearest[best] == std::numeric_limits<std::uint64_t>::max() ? 0U : nearest[best]);
        for (std::size_t i = 0U; i < representatives.size(); ++i) {
            if (!selected[i]) nearest[i] = std::min(nearest[i], phenotype_distance(population[representatives[i]].descriptor,
                population[representatives[best]].descriptor, weights)->weighted_total);
        }
    }
    return result;
}
std::string_view gene_family_name(const GeneFamily family) noexcept {
    switch (family) {
        case GeneFamily::all: return "all";
        case GeneFamily::structure: return "structure";
        case GeneFamily::representation: return "representation";
        case GeneFamily::colour: return "colour";
        case GeneFamily::temporal: return "temporal";
        case GeneFamily::mask: return "mask";
    }
    return "invalid-family";
}
std::optional<GeneFamily> parse_gene_family(const std::string_view name) noexcept {
    for (const auto family : {GeneFamily::all, GeneFamily::structure, GeneFamily::representation, GeneFamily::colour, GeneFamily::temporal, GeneFamily::mask}) {
        if (gene_family_name(family) == name) return family;
    }
    return std::nullopt;
}
GeneFamily operator_gene_family(const std::string_view type_id) noexcept {
    if (type_id.starts_with("colour.")) return GeneFamily::colour;
    if (type_id.starts_with("temporal.") || type_id.starts_with("temporal2.")) return GeneFamily::temporal;
    constexpr std::array<std::string_view, 19U> representation{
        "fault.channel-permute", "fault.byte-xor", "fault.bit-rotate", "fault.channel-route",
        "fault.channel-offset", "fault.word-lanes", "fault.packed-reinterpret", "fault.planar-layout",
        "fault.signed-byte", "fault.bit-shift", "fault.nibble-swap", "fault.bitplane-swap",
        "fault.stuck-bits", "fault.bit-burst", "fault.packed-stream", "fault.bitplane-weave",
        "fault.pixel-width", "fault.fixed-point-lanes", "fault.chroma-reconstruction"};
    if (std::find(representation.begin(), representation.end(), type_id) != representation.end() || type_id.find("representation") != std::string_view::npos ||
        type_id.find("packed") != std::string_view::npos || type_id.find("bitplane") != std::string_view::npos) return GeneFamily::representation;
    return GeneFamily::structure;
}
GeneFamily parameter_gene_family(const std::string_view type_id, const std::string_view parameter_name) noexcept {
    // Only explicit spatial mask metadata belongs here; address masks stay with
    // their owner family so address-XOR remains a structural excavation surface.
    if (parameter_name.starts_with("mask_") || parameter_name.starts_with("region_") || parameter_name == "threshold") return GeneFamily::mask;
    return operator_gene_family(type_id);
}
ExplorationResult excavate_genome(const Genome& parent, const OperatorRegistry& registry, const ExcavationRequest& request) {
    ExplorationResult result;
    result.record.operation = "excavation";
    result.record.ordered_parent_identities = {genome_identity_hex(parent)};
    result.record.seed = request.seed; result.record.ordinal = request.ordinal; result.record.radius = request.radius;
    result.record.family = request.family; result.record.direction = request.direction; result.record.locks = normalized_locks(request.locks);
    if (!valid_family(request.family) || !valid_radius(request.radius) || request.direction < -1 || request.direction > 1) { result.error = "invalid excavation family/radius/direction"; return result; }
    if (const auto error = validate_genome(parent, registry)) { result.error = error->path + ": " + error->message; return result; }
    if (const auto error = validate_locks(parent, request.locks); !error.empty()) { result.error = error; return result; }
    MutationRequest mutation{request.seed, request.ordinal, request.radius, request.locks};
    for (const auto& instance : parent.operators) {
        const auto* descriptor = registry.find(instance.type_id);
        for (const auto& parameter : descriptor->parameters) {
            if (!family_matches(request.family, parameter_gene_family(instance.type_id, parameter.name)) || (request.direction != 0 && !is_ranged_numeric(parameter)))
                mutation.locks.parameters.push_back({instance.instance_id, parameter.name});
        }
    }
    mutation.locks = normalized_locks(std::move(mutation.locks));
    const MutationResult candidate = generate_descendant(parent, registry, mutation);
    if (!candidate.ok()) { result.error = candidate.error->message; return result; }
    Genome child = parent;
    for (auto& instance : child.operators) {
        const auto* changed = find_instance(*candidate.genome, instance.instance_id);
        if (changed == nullptr || changed->type_id != instance.type_id || changed->type_version != instance.type_version) continue;
        const auto* descriptor = registry.find(instance.type_id);
        for (const auto& parameter : descriptor->parameters) {
            if (parameter_locked(mutation.locks, instance.instance_id, parameter.name)) continue;
            auto destination = instance.parameters.find(parameter.name); const auto source = changed->parameters.find(parameter.name);
            if (destination == instance.parameters.end() || source == changed->parameters.end()) continue;
            if (request.direction == 0) { destination->second = source->second; continue; }
            const auto& metadata = parameter.mutation;
            if (metadata.domain == MutationDomain::signed_range) {
                const auto before = std::get<std::int64_t>(destination->second), after = std::get<std::int64_t>(source->second);
                if (before < metadata.signed_min || before > metadata.signed_max || after < metadata.signed_min || after > metadata.signed_max) {
                    result.error = "directional excavation numeric value is outside its declared range"; return result;
                }
                destination->second = key_signed(directed_unsigned(signed_key(before), signed_key(after), signed_key(metadata.signed_min), signed_key(metadata.signed_max), request.direction));
            } else if (metadata.domain == MutationDomain::unsigned_range) {
                const auto before = std::get<std::uint64_t>(destination->second), after = std::get<std::uint64_t>(source->second);
                if (before < metadata.unsigned_min || before > metadata.unsigned_max || after < metadata.unsigned_min || after > metadata.unsigned_max) {
                    result.error = "directional excavation numeric value is outside its declared range"; return result;
                }
                destination->second = directed_unsigned(before, after, metadata.unsigned_min, metadata.unsigned_max, request.direction);
            }
        }
    }
    if (const auto error = validate_genome(child, registry)) { result.error = error->path + ": " + error->message; return result; }
    finish_result(result, std::move(child), parent); return result;
}
ExplorationResult morph_genomes(const Genome& first, const Genome& second, const OperatorRegistry& registry, const MorphRequest& request) {
    ExplorationResult result;
    result.record.operation = "morph";
    result.record.ordered_parent_identities = {genome_identity_hex(first), genome_identity_hex(second)};
    result.record.numerator = request.numerator; result.record.denominator = request.denominator; result.record.locks = normalized_locks(request.locks);
    if (request.denominator == 0U || request.numerator > request.denominator) { result.error = "morph fraction requires 0 <= numerator <= denominator and nonzero denominator"; return result; }
    if (const auto error = compatibility_error(first, second, registry); !error.empty()) { result.error = error; return result; }
    if (const auto error = validate_locks(first, request.locks); !error.empty()) { result.error = error; return result; }
    Genome child = first;
    const bool use_second = static_cast<std::uint64_t>(request.numerator) * 2U >= request.denominator;
    for (std::size_t i = 0U; i < child.operators.size(); ++i) {
        auto& instance = child.operators[i];
        if (operator_locked(request.locks, instance.instance_id)) continue;
        if (use_second) instance.enabled = second.operators[i].enabled;
        const auto* descriptor = registry.find(instance.type_id);
        for (const auto& parameter : descriptor->parameters) {
            if (parameter_locked(request.locks, instance.instance_id, parameter.name)) continue;
            auto destination = instance.parameters.find(parameter.name);
            if (destination == instance.parameters.end()) continue;
            const auto& target = second.operators[i].parameters.at(parameter.name);
            if (parameter.mutation.domain == MutationDomain::signed_range) {
                destination->second = key_signed(interpolate_unsigned(signed_key(std::get<std::int64_t>(destination->second)), signed_key(std::get<std::int64_t>(target)), request.numerator, request.denominator));
            } else if (parameter.mutation.domain == MutationDomain::unsigned_range) {
                destination->second = interpolate_unsigned(std::get<std::uint64_t>(destination->second), std::get<std::uint64_t>(target), request.numerator, request.denominator);
            } else if (use_second) destination->second = target;
        }
    }
    if (const auto error = validate_genome(child, registry)) { result.error = error->path + ": " + error->message; return result; }
    finish_result(result, std::move(child), first); return result;
}
ExplorationResult crossover_gene_family(const Genome& first, const Genome& second, const OperatorRegistry& registry, const FamilyCrossoverRequest& request) {
    ExplorationResult result;
    result.record.operation = "family-crossover";
    result.record.ordered_parent_identities = {genome_identity_hex(first), genome_identity_hex(second)};
    result.record.family = request.family; result.record.locks = normalized_locks(request.locks);
    if (!valid_family(request.family)) { result.error = "invalid crossover gene family"; return result; }
    if (const auto error = compatibility_error(first, second, registry); !error.empty()) { result.error = error; return result; }
    if (const auto error = validate_locks(first, request.locks); !error.empty()) { result.error = error; return result; }
    Genome child = first;
    for (std::size_t i = 0U; i < child.operators.size(); ++i) {
        auto& instance = child.operators[i];
        if (operator_locked(request.locks, instance.instance_id)) continue;
        if (family_matches(request.family, operator_gene_family(instance.type_id))) instance.enabled = second.operators[i].enabled;
        for (auto& [name, value] : instance.parameters) {
            if (!parameter_locked(request.locks, instance.instance_id, name) && family_matches(request.family, parameter_gene_family(instance.type_id, name))) value = second.operators[i].parameters.at(name);
        }
    }
    if (const auto error = validate_genome(child, registry)) { result.error = error->path + ": " + error->message; return result; }
    finish_result(result, std::move(child), first); return result;
}
TrajectoryResult morph_trajectory(const Genome& first, const Genome& second, const OperatorRegistry& registry, const std::size_t count, const MutationLocks& locks) {
    TrajectoryResult result;
    if (count < 2U || count > kMaximumTrajectoryPoints) { result.error = "morph trajectory needs 2..256 points"; return result; }
    result.points.reserve(count);
    for (std::size_t i = 0U; i < count; ++i) {
        auto point = morph_genomes(first, second, registry, MorphRequest{static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(count - 1U), locks});
        if (!point.ok()) { result.error = point.error; result.points.clear(); return result; }
        result.points.push_back(std::move(point));
    }
    return result;
}
TrajectoryResult excavation_trajectory(const Genome& parent, const OperatorRegistry& registry, ExcavationRequest request, const std::size_t count, const bool expanding) {
    TrajectoryResult result;
    if (count == 0U || count > kMaximumTrajectoryPoints || request.ordinal > std::numeric_limits<std::uint64_t>::max() - (count - 1U)) {
        result.error = "excavation trajectory count/address is outside the 1..256 bounded range"; return result;
    }
    const std::uint64_t begin = request.ordinal;
    result.points.reserve(count);
    for (std::size_t i = 0U; i < count; ++i) {
        request.ordinal = begin + i;
        if (expanding) request.radius = static_cast<MutationRadius>(std::min<std::size_t>(2U, (i * 3U) / count));
        auto point = excavate_genome(parent, registry, request);
        if (!point.ok()) { result.error = point.error; result.points.clear(); return result; }
        result.points.push_back(std::move(point));
    }
    return result;
}

std::string serialize_exploration_record(const ExplorationRecord& record) {
    const auto quote = [](const std::string_view value) { return std::string{"\""} + json::escape_string(value) + "\""; };
    const MutationLocks locks = normalized_locks(record.locks);
    std::string output = "{\"exploration_policy_version\":" + std::to_string(record.policy_version) +
        ",\"operation\":" + quote(record.operation) + ",\"ordered_parent_identities\":[";
    for (std::size_t i = 0U; i < record.ordered_parent_identities.size(); ++i) {
        if (i != 0U) output += ',';
        output += quote(record.ordered_parent_identities[i]);
    }
    output += "],\"result_genome_identity\":" + quote(record.result_genome_identity) +
        ",\"seed\":" + quote(record.seed.to_string()) + ",\"ordinal\":" + std::to_string(record.ordinal) +
        ",\"radius\":" + quote(mutation_radius_name(record.radius)) + ",\"family\":" + quote(gene_family_name(record.family)) +
        ",\"direction\":" + std::to_string(record.direction) + ",\"numerator\":" + std::to_string(record.numerator) +
        ",\"denominator\":" + std::to_string(record.denominator) + ",\"locks\":{\"operators\":[";
    for (std::size_t i = 0U; i < locks.operators.size(); ++i) {
        if (i != 0U) output += ',';
        output += quote(locks.operators[i].to_string());
    }
    output += "],\"parameters\":[";
    for (std::size_t i = 0U; i < locks.parameters.size(); ++i) {
        if (i != 0U) output += ',';
        output += "{\"instance_id\":" + quote(locks.parameters[i].instance_id.to_string()) + ",\"parameter\":" + quote(locks.parameters[i].parameter) + '}';
    }
    output += "]}}\n";
    return output;
}
ExplorationRecordParseResult parse_exploration_record(const std::string_view text) {
    if (text.size() > 1024U * 1024U) return {{}, "exploration record exceeds 1 MiB parser bound"};
    const auto parsed = json::parse(text);
    if (!parsed.value.has_value()) return {{}, "invalid exploration JSON: " + parsed.error->message};
    constexpr std::array<std::string_view, 12U> keys{
        "exploration_policy_version", "operation", "ordered_parent_identities", "result_genome_identity",
        "seed", "ordinal", "radius", "family", "direction", "numerator", "denominator", "locks"};
    const auto& object = *parsed.value;
    if (!exact_keys(object, keys)) return {{}, "exploration record has missing or unknown fields"};
    ExplorationRecord record;
    std::uint64_t version{}, numerator{}, denominator{};
    if (!read_u64(field(object, "exploration_policy_version"), version) || version != kExplorationPolicyVersion ||
        !read_u64(field(object, "ordinal"), record.ordinal) || !read_u64(field(object, "numerator"), numerator) ||
        !read_u64(field(object, "denominator"), denominator) || numerator > std::numeric_limits<std::uint32_t>::max() ||
        denominator > std::numeric_limits<std::uint32_t>::max() || !read_i32(field(object, "direction"), record.direction)) return {{}, "invalid exploration numeric field/version"};
    record.numerator = static_cast<std::uint32_t>(numerator); record.denominator = static_cast<std::uint32_t>(denominator);
    const auto operation = read_text(field(object, "operation")), result = read_text(field(object, "result_genome_identity"));
    const auto seed = read_text(field(object, "seed")), radius = read_text(field(object, "radius")), family = read_text(field(object, "family"));
    if (!operation || !result || !seed || !radius || !family) return {{}, "invalid exploration text field"};
    const auto root = RootSeed::parse(*seed); const auto parsed_family = parse_gene_family(*family);
    if (!root || !parsed_family) return {{}, "invalid exploration seed/family"};
    record.operation = *operation; record.result_genome_identity = *result; record.seed = *root; record.family = *parsed_family;
    if (*radius == "low") record.radius = MutationRadius::low;
    else if (*radius == "medium") record.radius = MutationRadius::medium;
    else if (*radius == "high") record.radius = MutationRadius::high;
    else return {{}, "invalid exploration radius"};
    const auto* parents = field(object, "ordered_parent_identities");
    if (parents->type != json::ValueType::array || parents->array.size() > 2U) return {{}, "invalid exploration parents"};
    for (const auto& parent : parents->array) {
        const auto identity = read_text(&parent);
        if (!identity) return {{}, "parent identity must be text"};
        record.ordered_parent_identities.push_back(*identity);
    }
    const auto* locks = field(object, "locks");
    constexpr std::array<std::string_view, 2U> lock_keys{"operators", "parameters"};
    if (!exact_keys(*locks, lock_keys)) return {{}, "invalid exploration lock object"};
    const auto* operators = field(*locks, "operators"); const auto* parameters = field(*locks, "parameters");
    if (operators->type != json::ValueType::array || operators->array.size() > kMaximumGenomeOperators || parameters->type != json::ValueType::array || parameters->array.size() > 4096U)
        return {{}, "invalid exploration lock arrays"};
    for (const auto& value : operators->array) {
        const auto value_text = read_text(&value); const auto id = value_text ? InstanceId::parse(*value_text) : std::nullopt;
        if (!id) return {{}, "invalid operator lock identity"};
        record.locks.operators.push_back(*id);
    }
    constexpr std::array<std::string_view, 2U> parameter_keys{"instance_id", "parameter"};
    for (const auto& value : parameters->array) {
        if (!exact_keys(value, parameter_keys)) return {{}, "invalid parameter lock fields"};
        const auto id_text = read_text(field(value, "instance_id")); const auto name = read_text(field(value, "parameter"));
        const auto id = id_text ? InstanceId::parse(*id_text) : std::nullopt;
        if (!id || !name || name->empty() || name->size() > 256U) return {{}, "invalid parameter lock target"};
        record.locks.parameters.push_back({*id, *name});
    }
    if (const auto error = validate_record_shape(record); !error.empty()) return {{}, error};
    const auto normalized = normalized_locks(record.locks);
    if (normalized.operators.size() != record.locks.operators.size() || normalized.parameters.size() != record.locks.parameters.size()) return {{}, "duplicate exploration lock target"};
    record.locks = normalized;
    return {std::move(record), {}};
}
ExplorationResult replay_exploration(const ExplorationRecord& record, const std::span<const Genome> ordered_parents, const OperatorRegistry& registry) {
    ExplorationResult result; result.record = record;
    if (const auto error = validate_record_shape(record); !error.empty()) { result.error = error; return result; }
    if (ordered_parents.size() != record.ordered_parent_identities.size()) { result.error = "exploration replay parent count differs"; return result; }
    for (std::size_t i = 0U; i < ordered_parents.size(); ++i) {
        if (genome_identity_hex(ordered_parents[i]) != record.ordered_parent_identities[i]) { result.error = "exploration replay ordered parent identity mismatch"; return result; }
    }
    if (record.operation == "excavation") {
        result = excavate_genome(ordered_parents[0U], registry, ExcavationRequest{record.seed, record.ordinal, record.radius, record.family, record.direction, record.locks});
    } else if (record.operation == "morph") {
        result = morph_genomes(ordered_parents[0U], ordered_parents[1U], registry, MorphRequest{record.numerator, record.denominator, record.locks});
    } else {
        result = crossover_gene_family(ordered_parents[0U], ordered_parents[1U], registry, FamilyCrossoverRequest{record.family, record.locks});
    }
    if (result.ok() && result.record.result_genome_identity != record.result_genome_identity) {
        result.genome.reset(); result.error = "exploration replay result genome identity mismatch";
    }
    return result;
}
}  // namespace faultmine::core
