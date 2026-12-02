#include "faultmine/exploration_campaign.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/sha256.hpp"
#include "faultmine/temporal.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace faultmine::core;
int failures = 0;
void expect(const bool condition, const std::string_view message) { if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
void require(const bool condition, const std::string& message) { if (!condition) throw std::runtime_error(message); }
PhenotypeDescriptor descriptor(const std::uint32_t x, const std::uint32_t y) {
    PhenotypeDescriptor d; d.values[36] = x; d.values[37] = x; d.values[38] = y; d.values[39] = y; d.values[40] = y; return d;
}
PhenotypeSpecimen specimen(const std::uint64_t ordinal, const std::uint32_t x, const std::uint32_t y) {
    return {ordinal, sha256_hex("genome" + std::to_string(ordinal)), sha256_hex("pixels" + std::to_string(ordinal)), descriptor(x, y)};
}
std::string archive_signature(const IlluminationArchive& a) {
    std::string s;
    for (const auto& c : a.cells) { s += std::to_string(c.x) + ":" + std::to_string(c.y) + ":" + std::to_string(c.representative_ordinal) + ":" + std::to_string(c.representative_centre_distance) + "="; for (const auto n : c.member_ordinals) s += std::to_string(n) + ','; s += ';'; }
    for (const auto n : a.duplicate_pixel_ordinals) s += "d" + std::to_string(n);
    for (const auto n : a.unmapped_ordinals) s += "u" + std::to_string(n);
    return s;
}
void archive_contracts() {
    IlluminationGrid grid; grid.x_bins = 2; grid.y_bins = 2;
    std::vector<PhenotypeSpecimen> population{specimen(7, 0, 0), specimen(3, 16384, 16384), specimen(8, 65535, 65535), specimen(9, 49152, 49152)};
    auto duplicate = population[1]; duplicate.ordinal = 11; population.push_back(duplicate);
    auto a = illuminate_phenotypes(population, grid); require(a.ok(), a.error);
    expect(a.cells.size() == 2 && a.unique_pixel_count == 4 && a.duplicate_pixel_ordinals == std::vector<std::uint64_t>{11}, "archive covers cells and deduplicates exact pixels with stable ordinals");
    expect(a.cells[0].representative_ordinal == 3 && a.cells[1].representative_ordinal == 9 && a.cells[0].representative_centre_distance == 0, "geometric representatives select exact centres without an aesthetic score");
    expect(a.cells[0].member_ordinals == std::vector<std::uint64_t>({3, 7}), "archive retains every distinct member for inspection");
    const auto signature = archive_signature(a); std::reverse(population.begin(), population.end());
    expect(signature == archive_signature(illuminate_phenotypes(population, grid)), "illumination ignores evaluation/input order");
    grid.x_max = 32767; a = illuminate_phenotypes(population, grid);
    expect(a.ok() && a.unmapped_ordinals == std::vector<std::uint64_t>({8, 9}), "explicit axis bounds reject rather than clamp outside phenotypes");
    grid.x_axis = PhenotypeAxis::temporal_change; a = illuminate_phenotypes(population, grid);
    expect(a.ok() && a.cells.empty() && a.unmapped_ordinals.size() == 4, "missing temporal observations remain unmapped");
    grid.x_bins = 33; expect(!illuminate_phenotypes(population, grid).ok(), "illumination rejects excess grid resolution");
    grid = {}; grid.y_axis = grid.x_axis; expect(!illuminate_phenotypes(population, grid).ok(), "two-dimensional illumination needs distinct axes");
    grid = {}; population[1].ordinal = population[0].ordinal; expect(!illuminate_phenotypes(population, grid).ok(), "ambiguous population ordinals rejected");
    expect(parse_phenotype_axis("edge-energy") == PhenotypeAxis::edge_energy && !parse_phenotype_axis("opaque-score"), "axis names are explicit and bounded");
}
void intent_contracts() {
    PhenotypeSearchIntent intent; intent.mode = PhenotypeSearchMode::neighbour; intent.reference = descriptor(10000, 20000);
    std::vector<PhenotypeSpecimen> population{specimen(4, 15000, 20000), specimen(2, 10000, 22000), specimen(8, 40000, 50000)};
    auto result = query_phenotype_neighbours(population, intent, 3); require(result.ok(), result.error);
    expect(result.neighbours.size() == 3 && result.neighbours[0].ordinal == 2 && result.neighbours[1].ordinal == 4, "neighbours order by declared descriptor distances");
    const auto& distance = *result.neighbours[0].assessment.distance;
    expect(distance.weighted_total == 2000 && distance.components[4] == 2000 && distance.components[3] == 0, "distance exposes the eight explanatory components");
    intent.maximum_distance = 4999; result = query_phenotype_neighbours(population, intent, 3);
    expect(result.neighbours.size() == 1 && result.rejected_ordinals == std::vector<std::uint64_t>({4, 8}), "explicit maximum distance preserves neighbourhood constraints");
    intent.maximum_distance.reset(); intent.mode = PhenotypeSearchMode::directional; intent.direction_axis = PhenotypeAxis::edge_energy; intent.minimum_progress = 4000;
    intent.constraints = {{PhenotypeAxis::colour_separation, 15000, 25000}};
    result = query_phenotype_neighbours(population, intent, 3);
    expect(result.ok() && result.neighbours.size() == 1 && result.neighbours[0].ordinal == 4 && result.neighbours[0].assessment.directional_progress == 5000, "phenotype direction and preservation intervals are distinct from numeric gene direction");
    auto assessment = assess_phenotype(population[2].descriptor, intent);
    expect(!assessment.admissible && assessment.failed_constraints == std::vector<PhenotypeAxis>{PhenotypeAxis::colour_separation}, "constraint rejection is inspectable by named axis");
    intent.direction = -1; intent.minimum_progress = 0; expect(!assess_phenotype(population[0].descriptor, intent).admissible, "direction sign reverses target progress");
    intent.direction_axis = PhenotypeAxis::temporal_change; expect(!assess_phenotype(population[0].descriptor, intent).ok(), "directional temporal intent requires an explicit reference");
    intent = {}; intent.constraints = {{PhenotypeAxis::temporal_change, 0, 65535}};
    assessment = assess_phenotype(population[0].descriptor, intent); expect(assessment.ok() && !assessment.admissible, "missing temporal constraint data is not invented");
    intent.constraints.push_back(intent.constraints[0]); expect(!assess_phenotype(population[0].descriptor, intent).ok(), "duplicate interval axes rejected");
    intent = {}; intent.weights.values.fill(0); expect(!assess_phenotype(population[0].descriptor, intent).ok(), "all-zero distance weights rejected");
    expect(!query_phenotype_neighbours({}, {}, 4097).ok(), "neighbour result count is bounded");
}
ImageBuffer source() {
    auto result = make_rgba8_image(40, 32); require(result.ok(), "source allocation"); auto image = std::move(*result.image);
    for (std::uint32_t y = 0; y < image.height; ++y) for (std::uint32_t x = 0; x < image.width; ++x) {
        const auto i = (static_cast<std::size_t>(y) * image.width + x) * 4U;
        image.bytes[i] = static_cast<std::uint8_t>((x * 11U + y * 7U) & 255U); image.bytes[i + 1U] = static_cast<std::uint8_t>((x * 3U ^ y * 19U) & 255U);
        image.bytes[i + 2U] = static_cast<std::uint8_t>((x * y * 3U) & 255U); image.bytes[i + 3U] = 255;
    }
    return image;
}
CampaignEvaluation evaluate(const CampaignCandidate& candidate, const ExplorationCampaignRequest& request, const ImageBuffer& image, const FaultRegistry& registry) {
    const auto& genome = *candidate.derivation.genome; auto rendered = render_pipeline_at_frame(image, genome, registry, request.frame_index);
    require(rendered.ok(), "candidate CPU render failed"); std::optional<ImageBuffer> previous; std::optional<std::string> previous_identity;
    if (request.reference_frame) { auto prior = render_pipeline_at_frame(image, genome, registry, *request.reference_frame); require(prior.ok(), "reference CPU render failed"); previous_identity = source_identity_hex(*prior.image); previous = std::move(*prior.image); }
    const auto phenotype = describe_phenotype(*rendered.image, previous ? &*previous : nullptr); require(phenotype.ok(), phenotype.error);
    return {candidate.ordinal, genome_identity_hex(genome), source_identity_hex(*rendered.image), previous_identity, *phenotype.descriptor};
}
CampaignAnchor anchor(const Genome& genome, const ExplorationCampaignRequest& request, const ImageBuffer& image, const FaultRegistry& registry) {
    CampaignCandidate candidate; candidate.derivation.genome = genome; const auto e = evaluate(candidate, request, image, registry);
    return {genome, e.pixel_identity, e.reference_pixel_identity, e.descriptor};
}
ExplorationCampaign finished(ExplorationCampaign campaign, const ImageBuffer& image, const FaultRegistry& registry, const int mode) {
    while (!campaign.progress().complete) {
        auto pending = campaign.pending_ordinals(); require(!pending.empty(), "incomplete campaign must have pending tasks");
        std::vector<CampaignEvaluation> results(pending.size());
        if (mode == 2) {
            std::atomic<std::size_t> next{0}; std::vector<std::future<void>> workers;
            for (unsigned worker = 0; worker < 3; ++worker) workers.push_back(std::async(std::launch::async, [&] {
                for (;;) { const auto index = next.fetch_add(1); if (index >= pending.size()) break; results[index] = evaluate(*campaign.candidate(pending[index]), campaign.request(), image, registry); }
            }));
            for (auto& worker : workers) worker.get();
        } else for (std::size_t i = 0; i < pending.size(); ++i) results[i] = evaluate(*campaign.candidate(pending[i]), campaign.request(), image, registry);
        if (mode != 0) std::reverse(results.begin(), results.end());
        if (mode == 1) {
            for (const auto& result : results) require(!campaign.submit(std::span<const CampaignEvaluation>{&result, 1}), "single out-of-order receipt failed");
        } else require(!campaign.submit(results), "epoch receipt submission failed");
    }
    return campaign;
}
void campaign_contracts() {
    const auto registry = make_default_fault_registry(); const auto image = source();
    auto genome = *expand_fault_macro("broken-decoder", {0x123456789abcdef0ULL});
    ExplorationCampaignRequest request; request.source_identity = source_identity_hex(image); request.seed = {0xfade112233445566ULL}; request.first_ordinal = 17;
    request.candidate_budget = 32; request.epoch_size = 8; request.frame_index = 2; request.reference_frame = 1; request.family = GeneFamily::all;
    request.grid.x_max = 32767; request.grid.y_max = 32767;
    auto started = start_exploration_campaign(request, anchor(genome, request, image, registry), registry.schema_registry()); require(started.ok(), started.error);
    const auto original = started.campaign->serialize_checkpoint();
    auto initial_resume = resume_exploration_campaign(original, registry.schema_registry()); require(initial_resume.ok(), initial_resume.error);
    expect(initial_resume.campaign->serialize_checkpoint() == original, "empty campaign checkpoint has exact canonical roundtrip");
    auto serial = finished(*started.campaign, image, registry, 0);
    auto reversed = finished(*started.campaign, image, registry, 1);
    auto parallel = finished(*started.campaign, image, registry, 2);
    const auto canonical = serial.serialize_checkpoint();
    expect(canonical == reversed.serialize_checkpoint() && canonical == parallel.serialize_checkpoint(), "serial, reversed receipt arrival, and three-worker evaluation produce identical checkpoints");
    expect(archive_signature(serial.archive()) == archive_signature(parallel.archive()) && serial.epochs().size() == 4, "parallel equality includes archive and epoch history");
    for (const auto& task : serial.candidates()) {
        expect(!task.parent_ordinal || serial.candidate(*task.parent_ordinal)->epoch < task.epoch, "parents never depend on same-epoch completion order");
        const auto& parent = task.parent_ordinal ? *serial.candidate(*task.parent_ordinal)->derivation.genome : genome;
        const std::array<Genome, 1> parents{parent}; const auto replayed = replay_exploration(task.derivation.record, parents, registry.schema_registry());
        expect(replayed.ok() && replayed.genome == task.derivation.genome, "each campaign child independently replays its exact existing exploration record");
    }
    auto partial = *started.campaign;
    std::vector<CampaignEvaluation> first;
    for (const auto ordinal : {std::uint64_t{20}, std::uint64_t{17}, std::uint64_t{23}}) first.push_back(evaluate(*partial.candidate(ordinal), partial.request(), image, registry));
    require(!partial.submit(first), "partial epoch submit");
    expect(partial.progress().completed_epochs == 0 && partial.pending_ordinals().size() == 5, "partial epoch receipts do not advance archive or adaptation");
    auto resumed = resume_exploration_campaign(partial.serialize_checkpoint(), registry.schema_registry()); require(resumed.ok(), resumed.error);
    expect(resumed.campaign->pending_ordinals() == partial.pending_ordinals(), "resume retains sparse completed receipts and only requests missing tasks");
    auto after_resume = finished(std::move(*resumed.campaign), image, registry, 2);
    expect(after_resume.serialize_checkpoint() == canonical, "interrupted sparse epoch resume equals uninterrupted canonical campaign");
    auto complete_resume = resume_exploration_campaign(canonical, registry.schema_registry()); require(complete_resume.ok(), complete_resume.error);
    expect(complete_resume.campaign->progress().complete && complete_resume.campaign->pending_ordinals().empty() && complete_resume.campaign->serialize_checkpoint() == canonical, "complete checkpoint replays without creating new tasks");
    const auto old_receipt = serial.evaluations().front(); require(!serial.submit(std::span<const CampaignEvaluation>{&old_receipt, 1}), "idempotent receipt");
    expect(serial.serialize_checkpoint() == canonical, "identical existing evaluation is idempotent");
    auto bad_receipt = first.front(); bad_receipt.ordinal = kCampaignAnchorOrdinal;
    const std::array<CampaignEvaluation, 2> bad_batch{first[0], bad_receipt}; const auto before = started.campaign->serialize_checkpoint();
    expect(started.campaign->submit(bad_batch).has_value() && started.campaign->serialize_checkpoint() == before, "invalid mixed submission rolls back every receipt and transition");
    auto conflicting = old_receipt; conflicting.pixel_identity = sha256_hex("different");
    expect(serial.submit(std::span<const CampaignEvaluation>{&conflicting, 1}).has_value() && serial.serialize_checkpoint() == canonical, "conflicting old receipt cannot overwrite provenance");
    auto tampered = canonical; const auto digest = tampered.find("checkpoint_identity\":\"") + std::string{"checkpoint_identity\":\""}.size(); tampered[digest] = tampered[digest] == 'a' ? 'b' : 'a';
    expect(!resume_exploration_campaign(tampered, registry.schema_registry()).ok(), "checkpoint byte-integrity mismatch rejected");
    tampered = canonical; const auto field = tampered.find("\"first_ordinal\":17"); require(field != std::string::npos, "ordinal field present"); tampered.replace(field, std::string{"\"first_ordinal\":17"}.size(), "\"first_ordinal\":18");
    expect(!resume_exploration_campaign(tampered, registry.schema_registry()).ok(), "changed immutable search intent/address rejected");
    expect(!resume_exploration_campaign("{\"checkpoint_identity\":\"x\",\"checkpoint_identity\":\"y\"}", registry.schema_registry()).ok(), "duplicate checkpoint fields rejected");
    tampered = canonical; tampered.insert(1, "\"unknown\":0,"); expect(!resume_exploration_campaign(tampered, registry.schema_registry()).ok(), "unknown required checkpoint state rejected");
    const auto frozen_anchor = started.campaign->anchor();
    request.candidate_budget = 1025; expect(!start_exploration_campaign(request, frozen_anchor, registry.schema_registry()).ok(), "campaign budget bound rejected");
    request.candidate_budget = 32; request.epoch_size = 65; expect(!start_exploration_campaign(request, frozen_anchor, registry.schema_registry()).ok(), "epoch worker-independent batch bound rejected");
    request.epoch_size = 8; request.first_ordinal = kCampaignAnchorOrdinal - 5; expect(!start_exploration_campaign(request, frozen_anchor, registry.schema_registry()).ok(), "ordinal overflow/reserved anchor collision rejected");
    request.first_ordinal = 17; request.reference_frame.reset(); expect(!start_exploration_campaign(request, frozen_anchor, registry.schema_registry()).ok(), "reference identity cannot be silently removed");
}
void adaptation_and_locks() {
    const auto registry = make_default_fault_registry(); const auto image = source();
    const auto genome = *expand_fault_macro("morton-orchard", {0xfeedbeef01234567ULL});
    ExplorationCampaignRequest request; request.source_identity = source_identity_hex(image); request.seed = {42}; request.candidate_budget = 12; request.epoch_size = 4;
    for (const auto& op : genome.operators) request.locks.operators.push_back(op.instance_id);
    auto start = start_exploration_campaign(request, anchor(genome, request, image, registry), registry.schema_registry()); require(start.ok(), start.error);
    auto campaign = finished(*start.campaign, image, registry, 0);
    expect(campaign.epochs().size() == 3 && campaign.epochs()[0].radius == MutationRadius::low && campaign.epochs()[1].radius == MutationRadius::medium && campaign.epochs()[2].radius == MutationRadius::high, "stalled coverage expands radius categorically at fixed epoch boundaries");
    for (const auto& c : campaign.candidates()) expect(c.derivation.genome == genome && !c.derivation.changed, "all locks preserve exact genome even as adaptive radius expands");
    for (const auto& e : campaign.epochs()) expect(!e.intent_progress && e.new_unique_pixels == 0, "duplicate/no-op outputs never fabricate coverage progress");
    request.locks = {}; request.initial_radius = MutationRadius::medium; request.adaptive_radius = false; request.family = GeneFamily::mask;
    start = start_exploration_campaign(request, anchor(genome, request, image, registry), registry.schema_registry()); require(start.ok(), start.error);
    campaign = finished(*start.campaign, image, registry, 0);
    for (const auto& e : campaign.epochs()) expect(e.radius == MutationRadius::medium && e.next_radius == MutationRadius::medium, "explicit fixed-radius search disables adaptation");
    for (const auto& c : campaign.candidates()) for (std::size_t i = 0; i < genome.operators.size(); ++i) for (const auto& [name, value] : genome.operators[i].parameters) {
        if (parameter_gene_family(genome.operators[i].type_id, name) != GeneFamily::mask) expect(c.derivation.genome->operators[i].parameters.at(name) == value, "mask campaign leaves every other gene family intact across parent chains");
    }
}
void targeted_campaigns_and_parser_bounds() {
    const auto registry = make_default_fault_registry(); const auto image = source();
    const auto genome = *expand_fault_macro("morton-orchard", {0xabcdef0123456789ULL});
    ExplorationCampaignRequest request; request.source_identity = source_identity_hex(image); request.seed = {0x99887766};
    request.candidate_budget = 16; request.epoch_size = 4; request.family = GeneFamily::all;
    request.intent.mode = PhenotypeSearchMode::neighbour; request.intent.maximum_distance = 0;
    const auto root = anchor(genome, request, image, registry);
    auto start = start_exploration_campaign(request, root, registry.schema_registry()); require(start.ok(), start.error);
    auto campaign = finished(*start.campaign, image, registry, 0);
    for (const auto& e : campaign.evaluations()) {
        const auto assessment = assess_phenotype(e.descriptor, campaign.request().intent);
        expect(assessment.admissible == (assessment.distance->weighted_total == 0), "zero-radius phenotype neighbourhood admits only zero declared distance");
    }
    expect(campaign.candidates()[1].parent_reason == CampaignParentReason::phenotype_neighbour, "neighbour parent selection records its explicit intent");
    auto replay = resume_exploration_campaign(campaign.serialize_checkpoint(), registry.schema_registry());
    expect(replay.ok() && replay.campaign->serialize_checkpoint() == campaign.serialize_checkpoint(), "targeted neighbour campaign independently resumes exactly");
    request.intent = {}; request.intent.mode = PhenotypeSearchMode::directional; request.intent.minimum_progress = 65535;
    start = start_exploration_campaign(request, root, registry.schema_registry()); require(start.ok(), start.error);
    campaign = finished(*start.campaign, image, registry, 0);
    expect(campaign.archive().cells.empty(), "impossible directional progress never fabricates an admitted archive");
    for (const auto& e : campaign.epochs()) expect(e.admissible == 0 && e.rejected == e.count && !e.intent_progress, "constraint rejections remain explicit when the whole search misses its intent");
    for (const auto& c : campaign.candidates()) expect(!c.parent_ordinal && (c.parent_reason == CampaignParentReason::anchor_refresh || c.parent_reason == CampaignParentReason::anchor_fallback), "an empty constrained archive returns to the retained anchor without inventing parents");
    request.intent.minimum_progress = 0;
    start = start_exploration_campaign(request, root, registry.schema_registry()); require(start.ok(), start.error);
    campaign = finished(*start.campaign, image, registry, 2);
    expect(campaign.candidates()[1].parent_reason == CampaignParentReason::phenotype_direction, "directional parent decisions are recorded separately from numeric gene direction");
    for (const auto& e : campaign.evaluations()) { const auto a = assess_phenotype(e.descriptor, campaign.request().intent); if (a.admissible) expect(a.directional_progress && *a.directional_progress >= 0, "admitted directional candidates obey measured signed progress"); }
    std::string oversized_array = "[";
    for (unsigned n = 0; n < 1024; ++n) oversized_array += "0,";
    oversized_array += "0]";
    const auto array = resume_exploration_campaign(oversized_array, registry.schema_registry());
    expect(!array.ok() && array.error.find("preflight") != std::string::npos, "oversized JSON containers rejected before generic-tree allocation");
    std::string oversized_object = "{";
    for (unsigned n = 0; n < 512; ++n) oversized_object += "\"p" + std::to_string(n) + "\":0,";
    oversized_object += "\"end\":0}";
    const auto object = resume_exploration_campaign(oversized_object, registry.schema_registry());
    expect(!object.ok() && object.error.find("preflight") != std::string::npos, "large arbitrary-key objects cannot enter quadratic duplicate-key scans");
    expect(!resume_exploration_campaign(std::string(kMaximumCampaignCheckpointBytes + 1U, ' '), registry.schema_registry()).ok(), "checkpoint byte ceiling precedes parsing");
    OperatorRegistry text_registry; OperatorDescriptor type; type.type_id = "test.campaign-text";
    ParameterDescriptor text; text.name = "payload"; text.kind = ParameterKind::text; text.mutation.mutable_gene = false; type.parameters.push_back(text);
    require(text_registry.register_operator(type), "text fixture schema registers");
    Genome text_genome; OperatorInstance op; op.type_id = type.type_id; op.instance_id = {7, 9}; std::string punctuation;
    for (unsigned n = 0; n < 1100; ++n) punctuation += "[,{}:\\\"";
    op.parameters["payload"] = punctuation; text_genome.operators.push_back(op);
    request.intent = {}; request.candidate_budget = 2; request.epoch_size = 1;
    auto textual = start_exploration_campaign(request, {text_genome, root.pixel_identity, {}, root.descriptor}, text_registry);
    require(textual.ok(), textual.error);
    expect(resume_exploration_campaign(textual.campaign->serialize_checkpoint(), text_registry).ok(), "quoted/escaped punctuation does not count as JSON structure");
    expect(operator_gene_family("fault.chroma-reconstruction") == GeneFamily::representation && operator_gene_family("fault.wavelet-bands") == GeneFamily::structure, "new chroma reconstruction is representation while wavelet structure retains the existing default family");
}
} // namespace
int main() {
    try { archive_contracts(); intent_contracts(); campaign_contracts(); adaptation_and_locks(); targeted_campaigns_and_parser_bounds(); }
    catch (const std::exception& e) { std::cerr << "EXCEPTION: " << e.what() << '\n'; return 1; }
    if (failures) return 1;
    std::cout << "Renaissance illumination/campaign/parallel/resume contracts: PASS\n"; return 0;
}
