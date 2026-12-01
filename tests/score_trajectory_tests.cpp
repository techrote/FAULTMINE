#include "faultmine/score_trajectory.hpp"

#include "faultmine/fault_catalogue.hpp"
#include "faultmine/starter_operators.hpp"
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
int failures{};
void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
ImageBuffer image(const std::uint8_t value = 10U) {
    auto made = make_rgba8_image(1U, 1U);
    if (!made.ok()) throw std::runtime_error(made.error->message);
    made.image->bytes = {value, value, value, 255U}; return std::move(*made.image);
}
ScoreTrajectoryScene scene(const std::vector<ImageBuffer>& sources = {image()}) {
    ScoreTrajectoryScene result;
    for (const auto& source : sources) result.sources.push_back({source_identity_hex(source), source.width, source.height});
    return result;
}
Genome anchor() {
    Genome result; result.root_seed = {0x123456789abcdef0ULL};
    OperatorInstance row; row.instance_id = {1U, 2U}; row.type_id = kFaultRowOffset;
    row.parameters = {{"amount", std::int64_t{3}}, {"boundary", std::string{"wrap"}}};
    result.operators.push_back(row);
    OperatorInstance colour; colour.instance_id = {3U, 4U}; colour.type_id = "colour.quantize";
    colour.parameters = {{"levels", std::uint64_t{8U}}, {"channels", std::string{"rgb"}}};
    result.operators.push_back(colour); return result;
}
Genome feedback(const std::uint64_t amount) {
    Genome result; result.root_seed = {0x123456789abcdefULL};
    OperatorInstance instance; instance.instance_id = {0x73636f72652d7631ULL, 1U}; instance.type_id = kFaultFeedbackBlend;
    instance.parameters["amount_256"] = amount; result.operators.push_back(instance); return result;
}
std::string replaced(std::string text, const std::string_view from, const std::string_view to) {
    const auto at = text.find(from);
    if (at == std::string::npos) throw std::runtime_error("test substitution was not found");
    text.replace(at, from.size(), to); return text;
}

void test_excavation(const OperatorRegistry& registry) {
    const auto parent = anchor();
    ExcavationRequest request; request.seed = {0xfedcba9876543210ULL}; request.ordinal = 100U;
    request.family = GeneFamily::structure; request.radius = MutationRadius::medium;
    request.locks.parameters.push_back({parent.operators[0U].instance_id, "boundary"});
    const ScoreTrajectoryLayout layout{80U, {0U, 3U, 8U, 12U, 19U, 24U, 36U, 48U, 60U, 72U}, ScoreTransition::morph};
    const auto result = make_excavation_score_trajectory(parent, registry, request, true, layout, scene());
    expect(result.ok(), "expanding excavation score is valid");
    if (!result.ok()) { std::cerr << result.error->message << '\n'; return; }
    expect(result.score->keyframes.front().genome == parent && !result.derivation->keys.front().derivation,
        "excavation key0 is the exact unmodified anchor with no invented derivation");
    expect(result.derivation->ordered_parents == std::vector<Genome>{parent}, "exact anchor genome is retained once as parent");
    const auto ordinary = excavation_trajectory(parent, registry, request, 9U, true);
    const std::array<MutationRadius, 9U> radii{MutationRadius::low, MutationRadius::low, MutationRadius::low,
        MutationRadius::medium, MutationRadius::medium, MutationRadius::medium,
        MutationRadius::high, MutationRadius::high, MutationRadius::high};
    for (std::size_t i = 1U; i < result.score->keyframes.size(); ++i) {
        const auto& key = result.score->keyframes[i]; const auto& record = *result.derivation->keys[i].derivation;
        expect(key.genome == *ordinary.points[i - 1U].genome &&
            serialize_exploration_record(record) == serialize_exploration_record(ordinary.points[i - 1U].record),
            "each adapter descendant is an exact existing trajectory point");
        expect(record.ordinal == 99U + i && record.radius == radii[i - 1U] && record.family == GeneFamily::structure &&
            record.ordered_parent_identities == std::vector<std::string>{genome_identity_hex(parent)},
            "radius expansion excludes anchor and every independent address retains anchor parent");
        expect(key.frame == layout.keyframe_frames[i] && key.genome.root_seed == parent.root_seed &&
            key.genome.operators[1U] == parent.operators[1U] &&
            key.genome.operators[0U].parameters.at("boundary") == parent.operators[0U].parameters.at("boundary"),
            "explicit placements, unrelated colour, lock and scaffold are preserved");
    }
    expect(result.score->keyframes.back().transition == ScoreTransition::hold &&
        evaluate_score_frame(*result.score, registry, 79U).plan->genome == result.score->keyframes.back().genome,
        "final key leaves an explicitly held tail through duration");
    expect(!validate_score_trajectory(*result.score, *result.derivation, registry), "whole recipe and each derivation replay validate");
    const auto text = serialize_canonical_score_trajectory(*result.derivation);
    const auto parsed = parse_score_trajectory(text, *result.score, registry);
    expect(parsed.ok() && serialize_canonical_score_trajectory(*parsed.derivation) == text,
        "excavation sidecar strictly roundtrips canonical bytes");
    expect(parsed.ok() && score_trajectory_identity_hex(*parsed.derivation) == score_trajectory_identity_hex(*result.derivation),
        "canonical sidecar identity is stable across parsing");

    request.direction = 1; request.ordinal = 200U;
    const auto directional = make_excavation_score_trajectory(parent, registry, request, false,
        {8U, {0U, 2U, 6U}, ScoreTransition::hold}, scene());
    expect(directional.ok(), "fixed-radius directional score succeeds");
    if (directional.ok()) for (std::size_t i = 1U; i < directional.score->keyframes.size(); ++i) {
        const auto& record = *directional.derivation->keys[i].derivation;
        expect(record.radius == MutationRadius::medium && record.direction == 1 && record.ordinal == 199U + i,
            "fixed-radius directional recipe is recorded without hidden adaptation");
        expect(std::get<std::int64_t>(directional.score->keyframes[i].genome.operators[0U].parameters.at("amount")) >= 3,
            "directional structural keys move in the requested numeric direction");
    }
    if (directional.ok()) expect(evaluate_score_frame(*directional.score, registry, 1U).plan->genome == parent,
        "incoming hold retains previous complete genotype until the explicit key");
    request.locks.operators.push_back(parent.operators[0U].instance_id);
    const auto protected_result = make_excavation_score_trajectory(parent, registry, request, false,
        {4U, {0U, 1U, 3U}, ScoreTransition::morph}, scene());
    expect(protected_result.ok() && std::all_of(protected_result.score->keyframes.begin(), protected_result.score->keyframes.end(),
        [&parent](const auto& key) { return key.genome == parent; }), "fully protected family keeps explicit no-change keys and records");
}

void test_morph(const OperatorRegistry& registry) {
    const auto first = anchor(); auto second = first;
    second.operators[0U].parameters["amount"] = std::int64_t{12};
    second.operators[0U].parameters["boundary"] = std::string{"clamp"};
    second.operators[1U].parameters["levels"] = std::uint64_t{24U};
    second.operators[1U].enabled = false; second.root_seed.value ^= 1U;
    const ScoreTrajectoryLayout layout{13U, {0U, 2U, 7U, 10U}, ScoreTransition::morph};
    const auto result = make_morph_score_trajectory(first, second, registry, {}, layout, scene());
    expect(result.ok(), "compatible morph parents produce authored score");
    if (!result.ok()) return;
    expect(!result.derivation->excavation && result.derivation->ordered_parents == std::vector<Genome>{first, second},
        "morph retains both exact ordered parents including the secondary seed");
    const auto ordinary = morph_trajectory(first, second, registry, 4U);
    for (std::size_t i = 0U; i < 4U; ++i) {
        expect(result.score->keyframes[i].genome == *ordinary.points[i].genome && result.derivation->keys[i].derivation.has_value(),
            "all existing morph trajectory points and records are retained including anchor0");
        expect(result.derivation->keys[i].derivation->numerator == i && result.derivation->keys[i].derivation->denominator == 3U,
            "morph key fraction is explicit and independent of its semantic-frame placement");
    }
    expect(result.score->keyframes.front().genome == first && result.score->keyframes.back().genome.root_seed == first.root_seed,
        "exact anchor and primary entropy contract are preserved");
    const auto frame4 = evaluate_score_frame(*result.score, registry, 4U);
    expect(frame4.ok() && std::get<std::int64_t>(frame4.plan->genome.operators[0U].parameters.at("amount")) == 7,
        "irregular placement uses score's exact local rational interpolation between trajectory keys");
    const auto frame5 = evaluate_score_frame(*result.score, registry, 5U);
    expect(frame5.ok() && std::get<std::string>(frame5.plan->genome.operators[0U].parameters.at("boundary")) == "clamp" &&
        !frame5.plan->genome.operators[1U].enabled, "discrete traits switch at their local interval halfway");
    MutationLocks locks; locks.parameters.push_back({first.operators[0U].instance_id, "amount"});
    locks.operators.push_back(first.operators[1U].instance_id);
    const auto locked = make_morph_score_trajectory(first, second, registry, locks, layout, scene());
    expect(locked.ok() && locked.score->keyframes.back().genome.operators[1U] == first.operators[1U] &&
        locked.score->keyframes.back().genome.operators[0U].parameters.at("amount") == first.operators[0U].parameters.at("amount"),
        "primary locks override secondary traits without rewriting retained parent provenance");
    if (locked.ok()) expect(parse_score_trajectory(serialize_canonical_score_trajectory(*locked.derivation), *locked.score, registry).ok(),
        "locked morph sidecar validates complete ordered-parent replay");
    auto incompatible = second; incompatible.operators[0U].instance_id.low ^= 4U;
    expect(!make_morph_score_trajectory(first, incompatible, registry, {}, layout, scene()).ok(),
        "incompatible topology cannot be silently fitted into a trajectory score");
}

void test_temporal_replay(const FaultRegistry& registry) {
    const auto first = feedback(0U), last = feedback(256U);
    const std::vector<ImageBuffer> sources{image(0U), image(40U), image(80U), image(120U), image(160U)};
    auto source_scene = scene(sources); source_scene.source_cues[0U].source_indices = {0U, 1U, 2U, 3U, 4U};
    const auto result = make_morph_score_trajectory(first, last, registry.schema_registry(), {},
        {5U, {0U, 4U}, ScoreTransition::morph}, source_scene);
    expect(result.ok(), "temporal trajectory accepts explicit normalized source bank and cue");
    if (!result.ok()) return;
    expect(!validate_score_sources(*result.score, sources), "generated score binds complete supplied source bank");
    auto cursor = create_score_cursor(*result.score, sources, registry);
    expect(cursor.ok(), "trajectory score can prepare ordinary bounded cursor");
    const std::array<std::uint8_t, 5U> expected{0U, 30U, 55U, 71U, 71U};
    std::vector<std::string> receipts;
    const auto streamed = render_score_sequence(*result.score, sources, registry, 0U, 5U,
        [&](const ScoreFrameReceipt& receipt, const ImageBuffer& pixels) {
            expect(pixels.bytes[0U] == expected[static_cast<std::size_t>(receipt.frame_index)],
                "trajectory score carries history through evolving weights with independent scalar answer");
            const auto direct = render_score_at_frame(*result.score, sources, registry, receipt.frame_index);
            expect(direct.ok() && direct.image->bytes == pixels.bytes && serialize_score_frame_receipt(*direct.receipt) == serialize_score_frame_receipt(receipt),
                "trajectory score stream matches reference random-access replay including score-bound receipt");
            if (cursor.ok()) {
                const auto next = cursor.cursor->next();
                expect(next.ok() && next.image->bytes == pixels.bytes && serialize_score_frame_receipt(*next.receipt) == serialize_score_frame_receipt(receipt),
                    "trajectory score cursor matches reference with carried finite histories");
            }
            receipts.push_back(serialize_score_frame_receipt(receipt)); return true;
        });
    expect(streamed.ok() && streamed.delivered_frames == 5U && receipts.size() == 5U, "all finite trajectory frames deliver");
    const auto isolated = render_pipeline_at_frame(sources.back(), result.score->keyframes.back().genome, registry, 4U);
    expect(isolated.ok() && isolated.image->bytes[0U] == 160U && expected.back() == 71U,
        "carried score history is visibly distinct from independently replaying a campaign genome at the same frame");
    if (cursor.ok()) for (const auto frame : {4U, 1U, 3U, 0U, 4U}) {
        const auto seek = cursor.cursor->seek(frame);
        expect(seek.ok() && seek.image->bytes[0U] == expected[frame] && serialize_score_frame_receipt(*seek.receipt) == receipts[frame],
            "arbitrary cursor seek order preserves trajectory score pixels and receipt");
    }
    source_scene.reset_cues.push_back({3U, {first.operators[0U].instance_id}});
    const auto reset = make_morph_score_trajectory(first, last, registry.schema_registry(), {},
        {5U, {0U, 4U}, ScoreTransition::morph}, source_scene);
    expect(reset.ok() && reset.score->reset_cues == source_scene.reset_cues && reset.derivation->score_identity != result.derivation->score_identity,
        "caller reset schedule remains exact and changes complete sidecar binding");
    if (reset.ok()) {
        const auto end = render_score_at_frame(*reset.score, sources, registry, 4U);
        expect(end.ok() && end.image->bytes[0U] == 120U, "targeted reset remains effective in generated trajectory score");
    }
    auto wrong_sources = sources; wrong_sources.back().bytes[0U] ^= 1U;
    expect(!render_score_at_frame(*result.score, wrong_sources, registry, 0U).ok(),
        "ordinary renderer validates whole normalized bank even for trajectory frame0");
}

void test_limits(const OperatorRegistry& registry) {
    const auto parent = anchor(); ExcavationRequest request;
    for (const auto& frames : {std::vector<std::uint64_t>{}, std::vector<std::uint64_t>{0U},
        std::vector<std::uint64_t>{1U, 2U}, std::vector<std::uint64_t>{0U, 0U},
        std::vector<std::uint64_t>{0U, 3U, 2U}, std::vector<std::uint64_t>{0U, 8U},
        std::vector<std::uint64_t>{0U, std::numeric_limits<std::uint64_t>::max()}}) {
        const auto result = make_excavation_score_trajectory(parent, registry, request, false, {8U, frames, ScoreTransition::morph}, scene());
        expect(!result.ok() && !result.score && !result.derivation, "invalid explicit placements fail without partial score/sidecar");
    }
    for (const auto duration : {std::uint64_t{0U}, std::uint64_t{1U}, std::uint64_t{4097U}, std::numeric_limits<std::uint64_t>::max()}) {
        expect(!make_morph_score_trajectory(parent, parent, registry, {}, {duration, {0U, 1U}, ScoreTransition::hold}, scene()).ok(),
            "trajectory duration is explicitly bounded");
    }
    expect(!make_excavation_score_trajectory(parent, registry, request, false,
        {8U, {0U, 1U}, static_cast<ScoreTransition>(99U)}, scene()).ok(), "invalid incoming policy rejected");
    ScoreTrajectoryLayout maximal{4096U, {}, ScoreTransition::hold};
    for (std::uint64_t i = 0U; i < 64U; ++i) maximal.keyframe_frames.push_back((4095U * i) / 63U);
    const auto full = make_morph_score_trajectory(Genome{}, Genome{}, registry, {}, maximal, scene());
    expect(full.ok() && full.score->keyframes.size() == 64U && full.score->keyframes.back().frame == 4095U,
        "maximum 64 keys and final semantic frame4095 are accepted");
    maximal.keyframe_frames.insert(maximal.keyframe_frames.begin() + 1, 1U);
    expect(!make_morph_score_trajectory(Genome{}, Genome{}, registry, {}, maximal, scene()).ok(), "65 keys are rejected before generation");
    request.ordinal = std::numeric_limits<std::uint64_t>::max();
    expect(make_excavation_score_trajectory(parent, registry, request, false, {2U, {0U, 1U}, ScoreTransition::hold}, scene()).ok(),
        "maximum uint64 ordinal is legal for exactly one descendant");
    expect(!make_excavation_score_trajectory(parent, registry, request, false, {3U, {0U, 1U, 2U}, ScoreTransition::hold}, scene()).ok(),
        "ordinal expansion overflow is rejected");
    request.ordinal = 0U; request.radius = static_cast<MutationRadius>(99U);
    expect(!make_excavation_score_trajectory(parent, registry, request, true, {2U, {0U, 1U}, ScoreTransition::hold}, scene()).ok(),
        "even expanding recipe rejects invalid nominal radius instead of silently overwriting it");
    request.radius = MutationRadius::low; request.family = static_cast<GeneFamily>(99U);
    expect(!make_excavation_score_trajectory(parent, registry, request, true, {2U, {0U, 1U}, ScoreTransition::hold}, scene()).ok(), "invalid family rejected");
    request.family = GeneFamily::all; request.direction = 2;
    expect(!make_excavation_score_trajectory(parent, registry, request, false, {2U, {0U, 1U}, ScoreTransition::hold}, scene()).ok(), "invalid numeric direction rejected");
    request.direction = 0; request.locks.operators = {parent.operators[0U].instance_id, parent.operators[0U].instance_id};
    expect(!make_excavation_score_trajectory(parent, registry, request, false, {2U, {0U, 1U}, ScoreTransition::hold}, scene()).ok(),
        "duplicate input locks cannot be silently normalized away");
    auto invalid_scene = scene(); invalid_scene.sources[0U].identity = "bad";
    expect(!make_morph_score_trajectory(parent, parent, registry, {}, {2U, {0U, 1U}, ScoreTransition::hold}, invalid_scene).ok(),
        "scene identities validated before trajectory generation");
    invalid_scene = scene(); invalid_scene.source_cues[0U].source_indices = {1U};
    expect(!make_morph_score_trajectory(parent, parent, registry, {}, {2U, {0U, 1U}, ScoreTransition::hold}, invalid_scene).ok(),
        "source cues cannot reference undeclared source bank entries");
}

void test_tampering(const OperatorRegistry& registry) {
    const auto parent = anchor(); ExcavationRequest request; request.family = GeneFamily::structure; request.ordinal = 42U;
    const auto result = make_excavation_score_trajectory(parent, registry, request, true, {9U, {0U, 2U, 5U, 8U}, ScoreTransition::morph}, scene());
    expect(result.ok(), "tamper fixture builds"); if (!result.ok()) return;
    const auto canonical = serialize_canonical_score_trajectory(*result.derivation);
    const auto rejects = [&](const std::string& candidate) { return !parse_score_trajectory(candidate, *result.score, registry).ok(); };
    auto duplicate = canonical; duplicate.insert(1U, "\"schema_version\":1,");
    expect(rejects(duplicate), "duplicate sidecar field rejected");
    auto unknown = canonical; unknown.insert(1U, "\"unexpected\":0,");
    expect(rejects(unknown), "unknown required sidecar field rejected");
    expect(rejects(replaced(canonical, "\"schema_version\":1", "\"schema_version\":2")) &&
        rejects(replaced(canonical, "\"policy_version\":1", "\"policy_version\":2")), "future sidecar schemas/policies rejected");
    expect(rejects(replaced(canonical, "\"first_ordinal\":42", "\"first_ordinal\":1e2")) &&
        rejects(replaced(canonical, "\"first_ordinal\":42", "\"first_ordinal\":18446744073709551616")), "decimal exponent and integer overflow rejected");
    expect(rejects(replaced(canonical, "\"expanding\":true", "\"expanding\":1")) &&
        rejects(replaced(canonical, "\"operation\":\"excavation\"", "\"operation\":\"morph\"")), "wrong recipe boolean or operation shape rejected");
    expect(rejects(replaced(canonical, "\"frame\":2", "\"frame\":3")), "placement tampering rejected");
    expect(rejects(replaced(canonical, "\"first_ordinal\":42", "\"first_ordinal\":43")), "recipe address tampering rejected by regeneration");
    expect(rejects(replaced(canonical, "\"ordinal\":42", "\"ordinal\":43")), "individual record address tampering rejected");
    expect(rejects(replaced(canonical, "\"genome_identity\":\"", "\"genome_identity\":\"0")), "embedded parent identity tampering rejected");
    expect(rejects(std::string(kMaximumScoreTrajectoryJsonBytes + 1U, ' ')), "sidecar byte limit rejected before JSON parsing");
    expect(rejects(canonical.substr(0U, canonical.size() / 2U)), "truncated sidecar cannot replay");

    auto bad = *result.derivation; bad.keys[1U].derivation.reset();
    expect(validate_score_trajectory(*result.score, bad, registry).has_value(), "non-anchor missing record rejected");
    bad = *result.derivation; bad.keys[0U].derivation = bad.keys[1U].derivation;
    expect(validate_score_trajectory(*result.score, bad, registry).has_value(), "excavation anchor cannot acquire invented provenance");
    bad = *result.derivation; bad.keys[1U].derivation->locks.operators.push_back(parent.operators[0U].instance_id);
    expect(validate_score_trajectory(*result.score, bad, registry).has_value(), "record locks must exactly equal score policy");
    auto changed_score = *result.score; changed_score.frame_count = 10U;
    expect(validate_score_trajectory(changed_score, *result.derivation, registry).has_value(), "sidecar binds held tail duration too");
    changed_score = *result.score; changed_score.keyframes[1U].genome.operators[0U].parameters["amount"] = std::int64_t{888};
    bad = *result.derivation; bad.score_identity = score_identity_hex(changed_score);
    expect(validate_score_trajectory(changed_score, bad, registry).has_value(), "recomputed binding cannot conceal incorrect regenerated key");
    changed_score = *result.score; changed_score.keyframes[1U].transition = ScoreTransition::hold;
    bad = *result.derivation; bad.score_identity = score_identity_hex(changed_score);
    expect(validate_score_trajectory(changed_score, bad, registry).has_value(), "mixed interval policy cannot impersonate one-policy trajectory layout");
    auto second = parent; second.operators[0U].parameters["amount"] = std::int64_t{17};
    const auto morph = make_morph_score_trajectory(parent, second, registry, {}, {3U, {0U, 2U}, ScoreTransition::hold}, scene());
    expect(morph.ok(), "ordered-parent tamper fixture builds");
    if (morph.ok()) {
        bad = *morph.derivation; std::swap(bad.ordered_parents[0U], bad.ordered_parents[1U]);
        expect(validate_score_trajectory(*morph.score, bad, registry).has_value(), "parent order remains semantic and cannot be swapped");
        bad = *morph.derivation; bad.keys[0U].derivation.reset();
        expect(validate_score_trajectory(*morph.score, bad, registry).has_value(), "morph retains its real zero-fraction record");
    }
}

void test_preallocation_budget() {
    OperatorRegistry registry; OperatorDescriptor descriptor;
    descriptor.type_id = "fixture.opaque-payload";
    descriptor.parameters.push_back({"payload", ParameterKind::text, true, {}});
    expect(registry.register_operator(std::move(descriptor)), "large valid payload fixture descriptor registers");
    Genome parent; OperatorInstance instance; instance.instance_id = {7U, 1U}; instance.type_id = "fixture.opaque-payload";
    instance.parameters["payload"] = std::string(3U * 1024U * 1024U, 'x'); parent.operators.push_back(std::move(instance));
    const auto result = make_morph_score_trajectory(parent, parent, registry, {}, {4U, {0U, 1U, 3U}, ScoreTransition::hold}, scene());
    expect(!result.ok() && result.error->code == ScoreErrorCode::resource_limit && result.error->path == "$.layout",
        "aggregate key byte budget rejects expansion before copying or deriving all keys");
}

void test_identity_vector(const OperatorRegistry& registry) {
    Genome first, second; second.root_seed = {1U};
    const auto result = make_morph_score_trajectory(first, second, registry, {},
        {3U, {0U, 2U}, ScoreTransition::morph}, scene());
    expect(result.ok(), "independent identity vector builds"); if (!result.ok()) return;
    expect(score_identity_hex(*result.score) == "e2ab31b7f2772b493d7e12c81dbd0d5634a03af3d227c040fd2696dbbce006c8",
        "trajectory score matches independently constructed Python/hashlib identity");
    expect(score_trajectory_identity_hex(*result.derivation) == "3d04a59ec91640231be582d0a07b0ef173fec262a63e6f31bbd39d9f36c29485",
        "sidecar canonical field order/domain/LF matches independent Python/hashlib identity");
    const auto text = serialize_canonical_score_trajectory(*result.derivation);
    expect(text.size() == 1585U && text.back() == '\n' && serialize_canonical_score(*result.score).size() == 844U,
        "minimal two-parent vector has exact canonical bytes including final LF");
    const auto parsed = parse_score_trajectory(text, *result.score, registry);
    expect(parsed.ok() && serialize_canonical_score_trajectory(*parsed.derivation) == text,
        "independent vector parses without loss of secondary seed provenance");
}

}  // namespace

int main() {
    try {
        const auto registry = make_default_fault_registry();
        test_excavation(registry.schema_registry()); test_morph(registry.schema_registry());
        test_temporal_replay(registry); test_limits(registry.schema_registry()); test_tampering(registry.schema_registry());
        test_preallocation_budget();
        test_identity_vector(registry.schema_registry());
        if (failures != 0) return 1;
        std::cout << "FAULTMINE trajectory score derivation contracts passed\n"; return 0;
    } catch (const std::exception& exception) {
        std::cerr << "ERROR: " << exception.what() << '\n'; return 2;
    }
}
