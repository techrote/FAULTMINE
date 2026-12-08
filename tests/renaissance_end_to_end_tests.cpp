#include "faultmine/batch.hpp"
#include "faultmine/editor.hpp"
#include "faultmine/exploration.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/project.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/renaissance_structural.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/source_lab.hpp"
#include "faultmine/temporal.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using namespace faultmine;
using namespace faultmine::core;
void require(const bool condition, const std::string_view message) {
    if (!condition) throw std::runtime_error(std::string{message});
}
ImageBuffer source_image() {
    GeneratedSourceSpec spec; spec.pattern = "relay-garden"; spec.width = 37U; spec.height = 23U; spec.seed = RootSeed{0xc0ffee219U};
    auto generated = generate_source(spec);
    require(generated.ok(), "bounded generated source");
    return std::move(*generated.image);
}
app::ProjectDocument project_for(const Genome& genome, const std::string& source_identity, const OperatorRegistry& registry) {
    app::ProjectDocument document;
    document.source = {"../source.bmp", source_identity, std::nullopt};
    document.genome = genome;
    document.session.proxy_enabled = false;
    app::LineageGraph lineage;
    std::string error;
    require(lineage.reset_root(source_identity, genome, app::DerivationKind::imported_genome, registry, &error), "imported research root retains validated ordinary project lineage");
    document.lineage = lineage.state();
    return document;
}
void verify_project(const Genome& genome, const ImageBuffer& source, const FaultRegistry& registry, const std::uint64_t frame) {
    const auto source_id = source_identity_hex(source);
    const auto document = project_for(genome, source_id, registry.schema_registry());
    const auto serialized = app::serialize_project_canonical(document);
    const auto parsed = app::parse_project(serialized, registry.schema_registry());
    require(parsed.ok(), "strict project accepts new operators");
    require(app::serialize_project_canonical(*parsed.project) == serialized, "research project exact roundtrip");
    require(parsed.project->genome == genome, "ordinary project does not rewrite research genome");
    require(parsed.project->lineage.specimens.size() == 1U &&
        parsed.project->lineage.specimens[0U].derivation.kind == app::DerivationKind::imported_genome &&
        parsed.project->lineage.specimens[0U].derivation.parent_genome_identities.empty() &&
        parsed.project->lineage.specimens[0U].derivation.policy_version == 0U,
        "research derivation is not fabricated as legacy mutation lineage");
    const auto original = render_pipeline_at_frame(source, genome, registry, frame);
    const auto reopened = render_pipeline_at_frame(source, parsed.project->genome, registry, frame);
    require(original.ok() && reopened.ok() && original.image == reopened.image, "project reopening repeats exact explicit-frame CPU pixels");
    require(temporal_frame_identity_hex(source_id, genome, frame, *original.image) ==
        temporal_frame_identity_hex(source_id, parsed.project->genome, frame, *reopened.image), "frame provenance survives project reopen");
    auto changed_source = source; changed_source.bytes[0U] ^= 1U;
    require(app::assess_source_reference(source_id, source_identity_hex(changed_source)) == app::SourceReferenceStatus::changed,
        "same source pathname cannot hide changed normalized pixels");
}
void all_editor_defaults(const ImageBuffer& source, const FaultRegistry& registry) {
    std::size_t new_count = 0U;
    std::size_t renaissance_count = 0U;
    std::size_t temporal_corruption_count = 0U;
    for (const auto& descriptor : registry.schema_registry().descriptors()) {
        if (descriptor.minimum_topology_mutation_policy <= 1U) continue;
        ++new_count;
        if (descriptor.minimum_topology_mutation_policy == 2U) ++renaissance_count;
        if (descriptor.minimum_topology_mutation_policy == 3U) ++temporal_corruption_count;
        app::EditorModel editor{Genome{}};
        const auto added = editor.add_operator(descriptor.type_id, 0U);
        require(added.ok(), "generic native editor can add each Renaissance type");
        const auto initial = editor.genome();
        require(initial.operators.size() == 1U && initial.operators[0U].type_id == descriptor.type_id, "editor inserts requested type");
        require(render_pipeline_at_frame(source, initial, registry, 4U).ok(), "every native editor default executes canonically");
        require(editor.toggle_operator_lock(0U).ok(), "new operator can be mutation locked");
        require(editor.duplicate_operator(0U).ok(), "new operator can be duplicated");
        require(editor.genome().operators[0U].instance_id != editor.genome().operators[1U].instance_id, "duplicate gets fresh stable instance identity");
        require(editor.undo(), "new operator duplication is undoable");
        require(editor.genome() == initial, "undo restores exact original genome independently of locks");
        verify_project(initial, source, registry, 4U);
    }
    require(renaissance_count == 16U, "all sixteen historical Renaissance types retain their policy exclusion and generic editor qualification");
    require(temporal_corruption_count == 5U, "all five temporal-corruption types are excluded from historical selection and exercised through generic editor defaults");
    require(new_count == 21U, "every explicitly registered research type completes the same editor, project and pixel replay checks");
}
void all_macros(const ImageBuffer& source, const FaultRegistry& registry) {
    require(fault_macro_names().size() == 7U, "seven ordinary-genome macros include v1 comparator");
    for (const auto name : fault_macro_names()) {
        const auto genome = expand_fault_macro(name, RootSeed{0x12ab34cd56ef7890ULL});
        require(genome.has_value() && !validate_genome(*genome, registry.schema_registry()), "macro expands to strict ordinary typed genome");
        require(expand_fault_macro(name, genome->root_seed) == genome, "macro expansion is deterministic");
        const auto serialized = serialize_canonical_genome(*genome);
        const auto parsed = parse_genome(serialized, registry.schema_registry());
        require(parsed.ok() && serialize_canonical_genome(*parsed.genome) == serialized, "macro canonical genome roundtrip");
        for (const std::uint64_t frame : {7U, 0U, 3U, 7U}) {
            const auto a = render_pipeline_at_frame(source, *genome, registry, frame);
            const auto b = render_pipeline_at_frame(source, *parsed.genome, registry, frame);
            require(a.ok() && b.ok() && a.image == b.image, "all macros repeat out-of-order canonical frame replay");
        }
        verify_project(*genome, source, registry, 7U);
    }
    require(!expand_fault_macro("missing-macro", RootSeed{}), "unknown macro has no silent fallback");
}
void new_genome_batch(const ImageBuffer& source, const FaultRegistry& registry) {
    const auto genome = *expand_fault_macro("raster-collapse", RootSeed{0xabc123U});
    BatchRequest request;
    request.mutation_seed = RootSeed{0xfedcba9876543210ULL}; request.radius = MutationRadius::medium;
    request.index_begin = 27U; request.index_end_exclusive = 43U; request.frame_index = 4U;
    request.select_count = 6U; request.worker_count = 1U;
    const auto source_id = source_identity_hex(source);
    const auto serial = run_batch(source, source_id, genome, registry, request);
    require(serial.ok() && serial.manifest.complete && serial.stats.failed == 0U, "legacy batch mines new temporal families without failures");
    const auto canonical = serialize_batch_manifest(serial.manifest);
    request.worker_count = 4U;
    const auto parallel = run_batch(source, source_id, genome, registry, request);
    require(parallel.ok() && serialize_batch_manifest(parallel.manifest) == canonical, "new-family batch output independent of worker count");
    const auto resumed = run_batch(source, source_id, genome, registry, request, serial.manifest.candidates);
    require(resumed.ok() && resumed.stats.reused == 16U && serialize_batch_manifest(resumed.manifest) == canonical,
        "new-family full resume reuses only verified exact pixels and preserves manifest");
    auto stale = serial.manifest.candidates;
    require(stale[0U].rendered_image.has_value(), "batch keeps a verified resumable image");
    stale[0U].rendered_image->bytes[0U] ^= 1U;
    const auto repaired = run_batch(source, source_id, genome, registry, request, stale);
    require(repaired.ok() && repaired.stats.reused == 15U && serialize_batch_manifest(repaired.manifest) == canonical,
        "new-family batch rejects stale cached pixels and regenerates exact output");
    const auto parsed = parse_batch_manifest(canonical, registry.schema_registry());
    require(parsed.ok() && serialize_batch_manifest(*parsed.manifest) == canonical, "legacy batch manifest strict roundtrip retains research operator versions");
    const auto& sample = serial.manifest.candidates.back();
    const auto render = render_pipeline_at_frame(source, sample.genome, registry, request.frame_index);
    require(render.ok() && source_identity_hex(*render.image) == sample.pixel_identity, "mined output agrees with direct canonical rendering");
}
void masks_morphs_and_provenance(const ImageBuffer& source, const FaultRegistry& registry) {
    Genome a; a.root_seed = RootSeed{211U};
    a.operators.push_back(*make_renaissance_structural_operator(kFaultMortonTiles, {81U, 1U}));
    a.operators.push_back(*make_renaissance_temporal_operator(kFaultRasterSync, {81U, 2U}));
    ExcavationRequest request; request.seed = RootSeed{9981U}; request.family = GeneFamily::mask; request.radius = MutationRadius::medium;
    for (std::uint64_t ordinal = 0U; ordinal < 16U; ++ordinal) {
        request.ordinal = ordinal;
        const auto descendant = excavate_genome(a, registry.schema_registry(), request);
        require(descendant.ok(), "mask-family excavation returns valid genome");
        require(descendant.genome->operators[1U] == a.operators[1U], "mask excavation preserves all temporal traits");
        for (const auto& [name, value] : a.operators[0U].parameters)
            if (!name.starts_with("mask_")) require(descendant.genome->operators[0U].parameters.at(name) == value, "mask excavation preserves addressing genes");
        require(render_pipeline_at_frame(source, *descendant.genome, registry, 3U).ok(), "excavated masks canonically execute");
        const auto parsed = parse_exploration_record(serialize_exploration_record(descendant.record));
        require(parsed.ok(), "new-family excavation provenance parses strictly");
        const std::array<Genome, 1U> parent{a};
        require(replay_exploration(*parsed.record, parent, registry.schema_registry()).genome == descendant.genome,
            "new-family excavation provenance independently replays");
    }
    auto b = a; b.operators[0U].parameters["mask_mode"] = std::string{"top"};
    b.operators[0U].parameters["mask_threshold"] = std::uint64_t{79U}; b.operators[0U].parameters["tile_log2"] = std::uint64_t{4U};
    b.operators[1U].enabled = false;
    const auto masked = crossover_gene_family(a, b, registry.schema_registry(), {GeneFamily::mask, {}});
    require(masked.ok() && masked.genome->operators[0U].parameters.at("mask_mode") == b.operators[0U].parameters.at("mask_mode") &&
        masked.genome->operators[0U].parameters.at("tile_log2") == a.operators[0U].parameters.at("tile_log2") && masked.genome->operators[1U] == a.operators[1U],
        "mask inheritance is independent of structure and time");
    const auto timed = crossover_gene_family(a, b, registry.schema_registry(), {GeneFamily::temporal, {}});
    require(timed.ok() && timed.genome->operators[0U] == a.operators[0U] && !timed.genome->operators[1U].enabled,
        "temporal family inheritance preserves structural operator");
    const auto trajectory = morph_trajectory(a, b, registry.schema_registry(), 9U);
    require(trajectory.ok() && *trajectory.points.front().genome == a && *trajectory.points.back().genome == b, "new-family morph path has exact endpoints");
    const std::array<Genome, 2U> parents{a, b};
    for (const auto& point : trajectory.points) {
        require(replay_exploration(point.record, parents, registry.schema_registry()).genome == point.genome, "each trajectory point independently replays");
        verify_project(*point.genome, source, registry, 3U);
    }
}
}  // namespace
int main() {
    try {
        const auto registry = make_default_fault_registry(); const auto source = source_image();
        all_editor_defaults(source, registry); all_macros(source, registry);
        new_genome_batch(source, registry); masks_morphs_and_provenance(source, registry);
        std::cout << "Renaissance end-to-end editor/project/batch/exploration contracts: PASS\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
