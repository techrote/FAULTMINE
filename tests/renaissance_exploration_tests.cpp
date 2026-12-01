#include "faultmine/exploration.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/sha256.hpp"
#include "faultmine/starter_operators.hpp"
#include "faultmine/colour_operators.hpp"
#include "faultmine/temporal.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace faultmine::core;
int failures = 0;
void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer image(const std::uint32_t width, const std::uint32_t height, const std::uint8_t level = 0U) {
    auto made = make_rgba8_image(width, height);
    if (!made.ok()) throw std::runtime_error(made.error->message);
    auto result = std::move(*made.image);
    for (std::size_t i = 0U; i < result.bytes.size(); i += 4U) {
        result.bytes[i] = level; result.bytes[i + 1U] = level; result.bytes[i + 2U] = level; result.bytes[i + 3U] = 255U;
    }
    return result;
}
Genome parent() {
    Genome result; result.root_seed = RootSeed{0x123456789abcdef0ULL};
    OperatorInstance row;
    row.instance_id = {1U, 2U}; row.type_id = kFaultRowOffset;
    row.parameters = {{"amount", std::int64_t{3}}, {"boundary", std::string{"wrap"}}};
    result.operators.push_back(row);
    OperatorInstance colour;
    colour.instance_id = {3U, 4U}; colour.type_id = "colour.quantize";
    colour.parameters = {{"levels", std::uint64_t{8U}}, {"channels", std::string{"rgb"}}};
    result.operators.push_back(colour);
    return result;
}
void test_features() {
    auto fixture = image(2U, 1U);
    fixture.bytes[4U] = 255U; fixture.bytes[5U] = 255U; fixture.bytes[6U] = 255U;
    const auto described = describe_phenotype(fixture);
    expect(described.ok(), "2x1 descriptor computes");
    if (!described.ok()) return;
    const auto& d = *described.descriptor;
    std::array<std::uint32_t, kPhenotypeDimensions> expected{};
    expected[0U] = 32768U; expected[7U] = 32768U;
    for (std::size_t channel = 0U; channel < 3U; ++channel) {
        expected[8U + channel * 4U] = 32768U; expected[11U + channel * 4U] = 32768U;
    }
    expected[22U] = 65535U; expected[36U] = 65535U; expected[41U] = 65535U;
    expected[45U] = 32766U;
    expect(d.values == expected, "48 exact descriptor components freeze analytic black/white vector");
    expect(phenotype_distance(d, d)->weighted_total == 0U, "identity descriptor has zero distance");
    auto black = image(2U, 1U);
    const auto temporal = describe_phenotype(fixture, &black);
    expect(temporal.ok() && temporal.descriptor->values[46U] == 32768U && temporal.descriptor->values[47U] == 32768U,
        "temporal difference/fraction use explicit reference");
    expect(describe_phenotype(fixture, &fixture).descriptor->values[46U] == 0U, "unchanged temporal image has zero change");
    auto wrong = image(3U, 1U);
    expect(!describe_phenotype(fixture, &wrong).ok(), "temporal dimension mismatch rejected");
    expect(!describe_phenotype(ImageBuffer{}).ok(), "invalid image rejected");
    auto bad = d; bad.version = 2U;
    expect(!phenotype_distance(bad, d).has_value(), "unknown descriptor version rejected");
    bad = d; bad.values[0U] = 65536U;
    expect(!project_phenotype(bad).has_value(), "invalid descriptor component rejected");
    PhenotypeWeights weights; weights.values[0U] = 1025U;
    expect(!phenotype_distance(d, d, weights).has_value(), "excess weights rejected");
    const auto projected = project_phenotype(d);
    expect(projected && (*projected)[0U] == 32768U && (*projected)[1U] == 0U, "transparent map axes have exact values");
    expect(!project_phenotype(d, PhenotypeAxis::temporal_change, PhenotypeAxis::brightness), "missing temporal data is not fabricated");
    expect(project_phenotype(*temporal.descriptor, PhenotypeAxis::temporal_change, PhenotypeAxis::brightness).has_value(), "explicit temporal axes available");
    expect(phenotype_feature_name(48U) == "invalid-feature" && phenotype_distance_group_name(8U) == "invalid-group", "feature naming bounds checked");
    auto alpha = fixture; alpha.bytes[3U] = 0U;
    expect(describe_phenotype(alpha).descriptor == described.descriptor, "descriptors intentionally ignore alpha and never alter pixels");
}
void test_novelty() {
    const auto dark = *describe_phenotype(image(8U, 8U, 0U)).descriptor;
    const auto light = *describe_phenotype(image(8U, 8U, 255U)).descriptor;
    const auto middle = *describe_phenotype(image(8U, 8U, 127U)).descriptor;
    std::vector<PhenotypeSpecimen> samples{
        {9U, sha256_hex("g9"), sha256_hex("dark"), dark},
        {2U, sha256_hex("g2"), sha256_hex("light"), light},
        {5U, sha256_hex("g5"), sha256_hex("middle"), middle},
        {20U, sha256_hex("g20"), sha256_hex("light"), light}};
    auto selected = select_phenotype_novelty(samples, 8U);
    expect(selected.ok() && selected.indices.size() == 3U, "exact pixel duplicates collapse only for exploration coverage");
    expect(selected.indices.front() == 1U && selected.entry_distances.front() == 0U, "initial selection uses explicit earliest ordinal");
    std::vector<std::uint64_t> selected_ordinals;
    for (const auto index : selected.indices) selected_ordinals.push_back(samples[index].ordinal);
    std::reverse(samples.begin(), samples.end());
    const auto reversed = select_phenotype_novelty(samples, 8U);
    std::vector<std::uint64_t> reversed_ordinals;
    for (const auto index : reversed.indices) reversed_ordinals.push_back(samples[index].ordinal);
    expect(selected_ordinals == reversed_ordinals && selected.entry_distances == reversed.entry_distances, "selection ignores input/completion order");
    const std::array<PhenotypeDescriptor, 1U> archive{light};
    const auto archived = select_phenotype_novelty(samples, 1U, {}, archive);
    expect(archived.ok() && samples[archived.indices[0U]].pixel_identity != sha256_hex("light"), "archive drives search away from previously seen region");
    samples[1U].ordinal = samples[0U].ordinal;
    expect(!select_phenotype_novelty(samples, 1U).ok(), "ambiguous duplicate ordinal rejected");
    expect(!select_phenotype_novelty({}, 4097U).ok(), "selection resource limit rejected");
    expect(select_phenotype_novelty({}, 0U).ok(), "empty bounded selection is valid");
}
void test_morph_and_crossover(const OperatorRegistry& registry) {
    auto a = parent(), b = a;
    expect(!validate_genome(a, registry), "test parents valid");
    b.operators[0U].parameters["amount"] = std::int64_t{12};
    b.operators[0U].parameters["boundary"] = std::string{"clamp"};
    b.operators[1U].parameters["levels"] = std::uint64_t{24U};
    b.operators[1U].enabled = false;
    const auto start = morph_genomes(a, b, registry, {0U, 7U, {}});
    const auto end = morph_genomes(a, b, registry, {7U, 7U, {}});
    expect(start.ok() && *start.genome == a && end.ok() && *end.genome == b, "morph endpoints recover compatible parents exactly");
    const auto middle = morph_genomes(a, b, registry, {1U, 2U, {}});
    expect(middle.ok() && std::get<std::int64_t>(middle.genome->operators[0U].parameters.at("amount")) == 7,
        "numeric interpolation floors step toward first endpoint");
    expect(middle.ok() && std::get<std::string>(middle.genome->operators[0U].parameters.at("boundary")) == "clamp" && !middle.genome->operators[1U].enabled,
        "discrete genes and enabled flags switch exactly at halfway");
    MutationLocks locks; locks.operators.push_back(a.operators[0U].instance_id);
    locks.parameters.push_back({a.operators[1U].instance_id, "levels"});
    const auto locked = morph_genomes(a, b, registry, {1U, 1U, locks});
    expect(locked.ok() && locked.genome->operators[0U] == a.operators[0U] &&
        locked.genome->operators[1U].parameters == a.operators[1U].parameters, "primary whole and parameter locks take precedence");
    auto different_seed = b; different_seed.root_seed.value ^= 4U;
    expect(morph_genomes(a, different_seed, registry, {1U, 1U, {}}).genome->root_seed == a.root_seed, "morph root seed remains primary seed");
    auto incompatible = b; incompatible.operators[0U].instance_id.low += 1U;
    expect(!morph_genomes(a, incompatible, registry, {1U, 2U, {}}).ok(), "morph rejects topology/instance ambiguity");
    expect(!morph_genomes(a, b, registry, {1U, 0U, {}}).ok() && !morph_genomes(a, b, registry, {3U, 2U, {}}).ok(), "invalid fractions fail explicitly");
    locks.parameters.push_back({{99U, 1U}, "absent"});
    expect(!morph_genomes(a, b, registry, {1U, 2U, locks}).ok(), "invalid primary lock rejected");
    const auto structure = crossover_gene_family(a, b, registry, {GeneFamily::structure, {}});
    expect(structure.ok() && structure.genome->operators[0U] == b.operators[0U] && structure.genome->operators[1U] == a.operators[1U],
        "family crossover inherits structure while preserving colour");
    const auto colour = crossover_gene_family(a, b, registry, {GeneFamily::colour, {}});
    expect(colour.ok() && colour.genome->operators[0U] == a.operators[0U] && colour.genome->operators[1U] == b.operators[1U],
        "family crossover inherits colour while preserving structure");
    const auto swapped = crossover_gene_family(b, a, registry, {GeneFamily::structure, {}});
    expect(swapped.ok() && swapped.record.ordered_parent_identities != structure.record.ordered_parent_identities && *swapped.genome != *structure.genome,
        "parent order controls family inheritance and exact provenance");
    const auto trajectory = morph_trajectory(a, b, registry, 17U);
    expect(trajectory.ok() && trajectory.points.size() == 17U && *trajectory.points.front().genome == a && *trajectory.points.back().genome == b,
        "finite morph trajectory preserves exact endpoints");
    expect(!morph_trajectory(a, b, registry, 1U).ok() && !morph_trajectory(a, b, registry, 257U).ok(), "trajectory bounds enforced");
}
void test_full_width_interpolation() {
    OperatorRegistry registry;
    OperatorDescriptor descriptor; descriptor.type_id = "test.full-width";
    ParameterDescriptor s; s.name = "s"; s.kind = ParameterKind::signed_integer; s.mutation.domain = MutationDomain::signed_range;
    s.mutation.signed_min = std::numeric_limits<std::int64_t>::min(); s.mutation.signed_max = std::numeric_limits<std::int64_t>::max();
    ParameterDescriptor u; u.name = "u"; u.kind = ParameterKind::unsigned_integer; u.mutation.domain = MutationDomain::unsigned_range;
    u.mutation.unsigned_max = std::numeric_limits<std::uint64_t>::max();
    descriptor.parameters = {s, u};
    expect(registry.register_operator(descriptor), "wide numeric descriptor registers");
    Genome a; OperatorInstance op; op.instance_id = {42U, 42U}; op.type_id = descriptor.type_id;
    op.parameters = {{"s", std::numeric_limits<std::int64_t>::min()}, {"u", std::uint64_t{0U}}}; a.operators.push_back(op);
    Genome b = a; b.operators[0U].parameters["s"] = std::numeric_limits<std::int64_t>::max();
    b.operators[0U].parameters["u"] = std::numeric_limits<std::uint64_t>::max();
    const auto halfway = morph_genomes(a, b, registry, {1U, 2U, {}});
    expect(halfway.ok() && std::get<std::int64_t>(halfway.genome->operators[0U].parameters.at("s")) == -1 &&
        std::get<std::uint64_t>(halfway.genome->operators[0U].parameters.at("u")) == std::numeric_limits<std::uint64_t>::max() / 2U,
        "full-width signed/unsigned interpolation avoids overflow");
    const auto endpoint = morph_genomes(a, b, registry, {0xffffffffU, 0xffffffffU, {}});
    expect(endpoint.ok() && *endpoint.genome == b, "largest fraction denominator remains exact");
}
void test_excavation(const OperatorRegistry& registry) {
    const auto a = parent();
    ExcavationRequest request; request.seed = RootSeed{0xfedcba9876543210ULL}; request.family = GeneFamily::structure;
    for (const auto radius : {MutationRadius::low, MutationRadius::medium, MutationRadius::high}) {
        request.radius = radius;
        for (std::uint64_t i = 0U; i < 64U; ++i) {
            request.ordinal = i;
            const auto result = excavate_genome(a, registry, request);
            expect(result.ok(), "family excavation succeeds");
            if (!result.ok()) continue;
            expect(result.genome->operators.size() == a.operators.size() && result.genome->root_seed == a.root_seed &&
                result.genome->operators[0U].instance_id == a.operators[0U].instance_id && result.genome->operators[1U] == a.operators[1U],
                "excavation preserves complete topology/root and unrelated colour");
            expect(serialize_canonical_genome(*result.genome) == serialize_canonical_genome(*excavate_genome(a, registry, request).genome),
                "same excavation address reproduces independently");
        }
    }
    request.radius = MutationRadius::low; request.direction = 1;
    for (std::uint64_t i = 0U; i < 16U; ++i) {
        request.ordinal = i; const auto up = excavate_genome(a, registry, request);
        expect(up.ok() && std::get<std::int64_t>(up.genome->operators[0U].parameters.at("amount")) == 4 &&
            up.genome->operators[0U].parameters.at("boundary") == a.operators[0U].parameters.at("boundary"), "positive numeric excavation is directional and freezes discrete genes");
    }
    request.direction = -1;
    expect(std::get<std::int64_t>(excavate_genome(a, registry, request).genome->operators[0U].parameters.at("amount")) == 2, "negative directional excavation");
    request.locks.operators = {a.operators[0U].instance_id};
    const auto locked = excavate_genome(a, registry, request);
    expect(locked.ok() && !locked.changed && !locked.no_change_reason.empty() && *locked.genome == a, "fully protected family is explicit no-op");
    request.locks = {}; request.direction = 0; request.ordinal = 100U;
    const auto path = excavation_trajectory(a, registry, request, 9U);
    expect(path.ok() && path.points.size() == 9U && path.points.front().record.radius == MutationRadius::low && path.points.back().record.radius == MutationRadius::high,
        "expanding trajectory traverses explicit radius bands");
    for (std::size_t i = 0U; i < path.points.size(); ++i) expect(path.points[i].record.ordinal == 100U + i, "trajectory keeps independent addresses");
    request.ordinal = std::numeric_limits<std::uint64_t>::max();
    expect(!excavation_trajectory(a, registry, request, 2U).ok(), "overflowing trajectory address rejected");
    expect(parameter_gene_family("fault.morton-tiles", "mask_scale") == GeneFamily::mask &&
        parameter_gene_family("fault.address-xor", "mask") == GeneFamily::structure, "spatial mask family excludes logical address masks");
    expect(operator_gene_family("fault.pixel-width") == GeneFamily::representation && operator_gene_family("temporal.codec-prediction") == GeneFamily::temporal,
        "new families classified explicitly");
}
void test_records(const OperatorRegistry& registry) {
    const auto a = parent(); auto b = a; b.operators[0U].parameters["amount"] = std::int64_t{20};
    std::array<Genome, 2U> parents{a, b};
    const auto result = morph_genomes(a, b, registry, {2U, 5U, {}});
    const auto text = serialize_exploration_record(result.record);
    const auto parsed = parse_exploration_record(text);
    expect(parsed.ok(), "strict exploration record parses");
    if (!parsed.ok()) { std::cerr << parsed.error << '\n'; return; }
    expect(serialize_exploration_record(*parsed.record) == text, "exploration provenance canonical roundtrip");
    expect(replay_exploration(*parsed.record, parents, registry).genome == result.genome, "record replays exact child from ordered parents");
    std::swap(parents[0U], parents[1U]);
    expect(!replay_exploration(*parsed.record, parents, registry).ok(), "swapped provenance parents rejected");
    std::swap(parents[0U], parents[1U]);
    auto tampered = *parsed.record; tampered.result_genome_identity = sha256_hex("tampered");
    expect(!replay_exploration(tampered, parents, registry).ok(), "tampered result identity rejected");
    auto unknown = text; unknown.insert(1U, "\"unknown\":0,");
    expect(!parse_exploration_record(unknown).ok(), "unknown record fields rejected");
    auto duplicate = text; duplicate.insert(1U, "\"operation\":\"morph\",");
    expect(!parse_exploration_record(duplicate).ok(), "duplicate record fields rejected");
    tampered = result.record; tampered.policy_version = 2U;
    expect(!parse_exploration_record(serialize_exploration_record(tampered)).ok(), "future provenance policy rejected");
    tampered = result.record; tampered.seed.value = 1U;
    expect(!parse_exploration_record(serialize_exploration_record(tampered)).ok(), "irrelevant operation state rejected");
    ExcavationRequest request; request.seed = RootSeed{90U}; request.ordinal = 8U; request.family = GeneFamily::structure;
    const auto excavation = excavate_genome(a, registry, request);
    const auto excavation_parsed = parse_exploration_record(serialize_exploration_record(excavation.record));
    expect(excavation_parsed.ok() && replay_exploration(*excavation_parsed.record, std::span<const Genome>{&a, 1U}, registry).genome == excavation.genome,
        "excavation provenance independently replays");
    const auto breeding = crossover_gene_family(a, b, registry, {GeneFamily::structure, {}});
    expect(replay_exploration(breeding.record, parents, registry).genome == breeding.genome, "family crossover provenance independently replays");
}
}  // namespace
int main() {
    try {
        const auto registry = make_default_fault_registry();
        test_features(); test_novelty(); test_morph_and_crossover(registry.schema_registry());
        test_full_width_interpolation(); test_excavation(registry.schema_registry()); test_records(registry.schema_registry());
    } catch (const std::exception& error) { ++failures; std::cerr << "exception: " << error.what() << '\n'; }
    if (failures == 0) std::cout << "renaissance exploration contracts: PASS\n";
    return failures == 0 ? 0 : 1;
}
