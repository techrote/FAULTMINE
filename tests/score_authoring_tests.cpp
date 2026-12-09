#include "faultmine/score_authoring.hpp"

#include "faultmine/fault_catalogue.hpp"
#include "faultmine/temporal.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace faultmine;
int failures{};
void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
core::ImageBuffer source(const std::uint8_t value, const std::uint32_t width = 1U, const std::uint32_t height = 1U) {
    auto created = core::make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error(created.error->message);
    for (std::size_t i = 0U; i < created.image->bytes.size(); i += 4U) {
        created.image->bytes[i] = value; created.image->bytes[i + 1U] = value;
        created.image->bytes[i + 2U] = value; created.image->bytes[i + 3U] = 255U;
    }
    return std::move(*created.image);
}
core::Genome genome(const std::uint64_t weight = 0U) {
    core::Genome result; result.root_seed = {0x617574686f72696eULL};
    core::OperatorInstance instance; instance.instance_id = {23U, 1U}; instance.type_id = core::kFaultFeedbackBlend;
    instance.parameters["amount_256"] = weight; result.operators.push_back(instance); return result;
}
struct Snapshot {
    std::string score;
    std::vector<std::string> source_ids;
    std::uint64_t revision{};
    std::string origin;
    std::size_t adoption_peak{};
    bool operator==(const Snapshot&) const = default;
};
Snapshot snapshot(const app::ScoreAuthoringModel& model) {
    Snapshot result; result.revision = model.revision();
    result.origin = model.adopted_origin_identity(); result.adoption_peak = model.adoption_peak_pixel_bytes();
    if (model.score() != nullptr) result.score = core::serialize_canonical_score(*model.score());
    for (const auto& image : model.sources()) result.source_ids.push_back(core::source_identity_hex(image));
    return result;
}

void test_begin_and_transactional_failures() {
    app::ScoreAuthoringModel model;
    const auto image = source(0U); const auto initial = genome(); std::string error;
    expect(!model.has_draft() && model.score() == nullptr && model.sources().empty() && model.revision() == 0U, "authoring starts without implicit draft");
    expect(!model.append_keyframe(1U, initial, core::ScoreTransition::morph, &error) && !error.empty(), "capture without draft returns actionable error");
    expect(!model.append_source_cut(1U, image, false, &error), "source capture requires draft");
    expect(!model.append_reset(0U, {}, &error), "reset capture requires draft");
    expect(!model.set_duration(24U, &error) && !model.make_preview_cursor().ok(), "duration and preview require draft");
    expect(model.begin(initial, image, {}, 5U, &error) && error.empty(), "begin validates and creates draft");
    expect(model.has_draft() && model.score()->frame_count == 5U && model.score()->keyframes.size() == 1U &&
        model.score()->keyframes[0U].transition == core::ScoreTransition::hold && model.score()->sources.size() == 1U, "begin captures exact initial source/genome and held key0");
    const auto stable = snapshot(model);
    auto malformed = image; malformed.bytes.pop_back();
    expect(!model.begin(initial, malformed, {}, 5U, &error) && snapshot(model) == stable, "invalid replacement source preserves existing draft");
    auto unknown = initial; unknown.operators[0U].type_id = "missing.operator";
    expect(!model.begin(unknown, image, {}, 5U, &error) && snapshot(model) == stable, "invalid replacement genome preserves draft");
    for (const auto duration : {std::uint64_t{0U}, std::uint64_t{4097U}, std::numeric_limits<std::uint64_t>::max()}) {
        expect(!model.begin(initial, image, {}, duration, &error) && snapshot(model) == stable, "invalid begin duration is transactional");
        expect(!model.set_duration(duration, &error) && snapshot(model) == stable, "invalid duration edit is transactional");
    }
    expect(!model.append_keyframe(0U, initial, core::ScoreTransition::hold, &error) && snapshot(model) == stable, "key0 is not replaced implicitly");
    expect(!model.append_keyframe(5U, initial, core::ScoreTransition::hold, &error) && error.find("extend") != std::string::npos && snapshot(model) == stable,
        "key beyond duration asks for explicit extension without mutation");
    expect(!model.append_keyframe(1U, initial, static_cast<core::ScoreTransition>(99U), &error) && snapshot(model) == stable, "invalid incoming policy rejected transactionally");
    expect(!model.append_source_cut(0U, image, false, &error) && snapshot(model) == stable, "source cue0 is not replaced implicitly");
    expect(!model.append_source_cut(1U, source(0U, 2U, 1U), false, &error) && snapshot(model) == stable, "dimension-changing source cut rejected before retaining pixels");
    const std::array<core::InstanceId, 1U> missing{{{99U, 99U}}};
    expect(!model.append_reset(1U, missing, &error) && snapshot(model) == stable, "missing reset target cannot mutate draft");
    const std::array<core::InstanceId, 2U> duplicate{initial.operators[0U].instance_id, initial.operators[0U].instance_id};
    expect(!model.append_reset(1U, duplicate, &error) && snapshot(model) == stable, "duplicate targeted reset rejected transactionally");
    error = "stale";
    expect(model.set_duration(5U, &error) && error.empty() && snapshot(model) == stable, "no-op duration clears error without invalidating revision");
}

void test_authored_workflow_and_preview_snapshot() {
    const auto registry = core::make_default_fault_registry(); app::ScoreAuthoringModel model{registry};
    auto first = genome(); auto original_source = source(0U); const auto last = genome(256U);
    std::string error;
    expect(model.begin(first, original_source, {}, 5U, &error), "workflow begins from current stack");
    first.root_seed.value ^= 1U; original_source.bytes[0U] = 99U;
    expect(model.score()->keyframes[0U].genome == genome() && model.sources()[0U].bytes[0U] == 0U, "draft snapshots caller's source and genome values");
    expect(model.append_keyframe(4U, last, core::ScoreTransition::morph, &error), "capture compatible destination with explicit incoming morph");
    expect(model.score()->keyframes[0U].transition == core::ScoreTransition::morph && model.score()->keyframes[1U].transition == core::ScoreTransition::hold,
        "capture sets previous outgoing transition and preserves final hold");
    auto old_preview = model.make_preview_cursor(); expect(old_preview.ok(), "preview snapshot created before later cuts");
    expect(model.append_source_cut(1U, source(80U), false, &error), "capture source cut with carried history");
    expect(model.append_source_cut(2U, source(160U), false, &error), "capture second normalized source");
    expect(model.append_source_cut(3U, source(80U), true, &error), "capture duplicate source with reset policy");
    expect(model.sources().size() == 3U && model.score()->source_cues.back().source_indices == std::vector<std::uint32_t>{1U}, "source bank deduplicates exact normalized content");
    const std::array<core::InstanceId, 1U> target{last.operators[0U].instance_id};
    expect(model.append_reset(4U, target, &error), "key and reset may share a semantic frame");
    const auto json = core::serialize_canonical_score(*model.score());
    const auto parsed = core::parse_score(json, registry.schema_registry());
    expect(parsed.ok() && core::serialize_canonical_score(*parsed.score) == json, "authored model produces strict roundtrippable ordinary score");
    expect(!core::validate_score_sources(*model.score(), model.sources()), "owned deduplicated bank matches every declared score identity");
    auto preview = model.make_preview_cursor(); expect(preview.ok(), "completed authored draft can prepare canonical playback");
    const std::array<std::uint8_t, 5U> expected{0U, 60U, 110U, 80U, 80U};
    if (preview.ok()) for (std::size_t i = 0U; i < expected.size(); ++i) {
        const auto rendered = preview.cursor->next();
        expect(rendered.ok() && rendered.image->bytes[0U] == expected[i], "native-authoring workflow produces independent scalar feedback answer");
    }
    if (old_preview.ok()) {
        const auto earlier = old_preview.cursor->seek(1U);
        expect(earlier.ok() && earlier.image->bytes[0U] == 0U, "existing read-only preview retains pre-edit score and source bank");
    }
    const auto stable = snapshot(model);
    expect(!model.set_duration(4U, &error) && snapshot(model) == stable, "duration cannot silently erase authored key or reset");
    expect(!model.append_keyframe(3U, last, core::ScoreTransition::hold, &error) && snapshot(model) == stable, "backward key capture rejected");
    expect(!model.append_source_cut(2U, source(200U), false, &error) && snapshot(model) == stable, "backward cut cannot append a stray source bank entry");
    expect(!model.append_reset(3U, {}, &error) && snapshot(model) == stable, "backward reset rejected");
    expect(model.set_duration(8U, &error), "duration may extend explicitly");
    expect(model.append_keyframe(6U, genome(128U), core::ScoreTransition::hold, &error), "held capture after explicit extension");
    expect(model.score()->keyframes[1U].transition == core::ScoreTransition::hold && model.score()->keyframes.back().transition == core::ScoreTransition::hold,
        "hold capture does not change earlier morph interval");
    expect(model.append_reset(6U, {}, &error) && model.score()->reset_cues.back().operators.empty(), "empty capture target declares full history reset");
}

void test_compatibility_and_locks() {
    app::ScoreAuthoringModel model; auto initial = genome(); const auto image = source(0U); std::string error;
    core::MutationLocks locks; locks.parameters.push_back({initial.operators[0U].instance_id, "amount_256"});
    expect(model.begin(initial, image, locks, 10U, &error), "parameter locks captured at authoring start");
    locks.parameters.clear();
    const auto stable = snapshot(model);
    expect(!model.append_keyframe(4U, genome(128U), core::ScoreTransition::morph, &error) && snapshot(model) == stable,
        "locked capture failure does not leave prior outgoing transition changed");
    auto toggled = initial; toggled.operators[0U].enabled = false;
    expect(model.append_keyframe(4U, toggled, core::ScoreTransition::morph, &error), "parameter lock does not implicitly lock enabled state");
    locks.operators.push_back(initial.operators[0U].instance_id);
    expect(model.begin(initial, image, locks, 10U, &error), "whole-operator locked draft begins");
    const auto whole = snapshot(model);
    expect(!model.append_keyframe(4U, toggled, core::ScoreTransition::morph, &error) && snapshot(model) == whole, "whole-operator lock includes bypass state");
    expect(model.begin(initial, image, {}, 10U, &error), "unlocked new draft replaces prior draft explicitly");
    const auto unlocked = snapshot(model);
    auto reseeded = initial; reseeded.root_seed.value ^= 1U;
    expect(!model.append_keyframe(4U, reseeded, core::ScoreTransition::hold, &error) && snapshot(model) == unlocked, "root-seed change cannot enter compatible authored keys");
    auto retopologized = initial; retopologized.operators.push_back(initial.operators[0U]); retopologized.operators.back().instance_id.low = 2U;
    expect(!model.append_keyframe(4U, retopologized, core::ScoreTransition::hold, &error) && snapshot(model) == unlocked, "topology change rejected without partial authoring update");
    auto typed = initial; typed.operators[0U].parameters["amount_256"] = std::int64_t{128};
    expect(!model.append_keyframe(4U, typed, core::ScoreTransition::hold, &error) && snapshot(model) == unlocked, "wrong parameter kind rejected transactionally");
}

void test_count_ceilings() {
    app::ScoreAuthoringModel model; const auto initial = genome(); const auto image = source(0U); std::string error;
    expect(model.begin(initial, image, {}, 4096U, &error), "bounded count fixture begins");
    for (std::uint64_t i = 1U; i < 64U; ++i) expect(model.append_keyframe(i, initial, core::ScoreTransition::hold, &error), "legal key count accepted");
    const auto key_limit = snapshot(model);
    expect(!model.append_keyframe(64U, initial, core::ScoreTransition::hold, &error) && snapshot(model) == key_limit, "65th key rejected without changing final transition");
    expect(model.begin(initial, image, {}, 4096U, &error), "source bank limit fixture begins");
    for (std::uint64_t i = 1U; i < 64U; ++i) expect(model.append_source_cut(i, source(static_cast<std::uint8_t>(i)), false, &error), "legal distinct source accepted");
    const auto bank_limit = snapshot(model);
    expect(!model.append_source_cut(64U, source(64U), false, &error) && snapshot(model) == bank_limit, "65th unique source rejected transactionally");
    expect(model.append_source_cut(64U, source(12U), false, &error) && model.sources().size() == 64U, "full source bank may still reference an existing source");
    expect(model.begin(initial, image, {}, 4096U, &error), "cue limit fixture begins");
    for (std::uint64_t i = 1U; i < 256U; ++i) expect(model.append_source_cut(i, image, false, &error), "legal repeated-source cut count accepted");
    const auto cut_limit = snapshot(model);
    expect(!model.append_source_cut(256U, source(80U), false, &error) && snapshot(model) == cut_limit, "257th source cue rejected before adding pixels");
    for (std::uint64_t i = 0U; i < 256U; ++i) expect(model.append_reset(i, {}, &error), "legal reset count accepted");
    const auto reset_limit = snapshot(model);
    expect(!model.append_reset(256U, {}, &error) && snapshot(model) == reset_limit, "257th reset cue rejected transactionally");
}

void test_reopened_manual_continuation() {
    const auto registry = core::make_default_fault_registry();
    app::ScoreAuthoringModel original{registry}, edited{registry};
    std::string error;
    expect(original.begin(genome(), source(0U), {}, 8U, &error), "manual parent begins");
    expect(original.append_keyframe(7U, genome(256U), core::ScoreTransition::morph, &error), "manual parent has existing morph");
    expect(original.append_source_cut(3U, source(160U), false, &error), "manual parent has identified second source");
    expect(original.append_reset(5U, {}, &error), "manual parent has explicit reset");
    const auto original_state = snapshot(original);
    auto original_cursor = original.make_preview_cursor();
    expect(edited.adopt_score(*original.score(), original.sources(), &error), "reopened score can become an explicit manual draft");
    expect(edited.adopted_origin() && core::serialize_canonical_score(*edited.adopted_origin()) == core::serialize_canonical_score(*original.score()) &&
        edited.adopted_origin_identity() == core::score_identity_hex(*original.score()), "adoption preserves exact immutable parent score identity and keys");
    expect(edited.adoption_peak_pixel_bytes() == 16U, "adoption reports both immutable input and owned two-pixel bank copy");
    const auto adopted = snapshot(edited);
    auto changed_sources = std::vector<core::ImageBuffer>{original.sources().begin(), original.sources().end()};
    changed_sources[0U].bytes[0U] ^= 1U;
    expect(!edited.adopt_score(*original.score(), changed_sources, &error) && snapshot(edited) == adopted, "changed source bytes cannot replace a valid draft");
    auto malformed = *original.score(); malformed.keyframes[1U].frame = 0U;
    expect(!edited.adopt_score(malformed, original.sources(), &error) && snapshot(edited) == adopted, "malformed reopened score preserves current draft and origin");
    expect(!edited.replace_keyframe(4U, genome(128U), &error) && snapshot(edited) == adopted, "replacement never inserts a hidden key");
    auto wrong_type = genome(); wrong_type.operators[0U].parameters["amount_256"] = std::int64_t{128};
    expect(!edited.replace_keyframe(7U, wrong_type, &error) && snapshot(edited) == adopted, "wrong typed replacement is transactional");
    expect(edited.replace_keyframe(7U, genome(128U), &error), "existing final key is explicitly replaceable");
    expect(edited.score()->keyframes[0U].transition == core::ScoreTransition::morph &&
        edited.score()->keyframes[1U].transition == core::ScoreTransition::hold &&
        edited.score()->source_cues == original.score()->source_cues && edited.score()->reset_cues == original.score()->reset_cues,
        "key replacement preserves transitions, source cuts and reset cues");
    expect(snapshot(original) == original_state && edited.adopted_origin_identity() == core::score_identity_hex(*original.score()), "manual edits never alter original document or parent identity");
    const auto after = snapshot(edited);
    expect(edited.replace_keyframe(7U, genome(128U), &error) && snapshot(edited) == after, "no-op replacement does not increment revision");
    auto edited_cursor = edited.make_preview_cursor();
    expect(original_cursor.ok() && edited_cursor.ok(), "parent and edited child remain independently replayable");
    if(original_cursor.ok() && edited_cursor.ok()) {
        const auto parent = original_cursor.cursor->seek(7U), child = edited_cursor.cursor->seek(7U);
        expect(parent.ok() && child.ok() && parent.receipt->score_identity != child.receipt->score_identity, "edited key changes score identity without rewriting the original snapshot");
    }
    const auto serialized = core::serialize_canonical_score(*edited.score());
    const auto reopened = core::parse_score(serialized, registry.schema_registry());
    app::ScoreAuthoringModel again{registry};
    expect(reopened.ok() && again.adopt_score(*reopened.score, edited.sources(), &error), "saved edited score can be adopted again");
    expect(again.adopted_origin_identity() == core::score_identity_hex(*edited.score()), "second continuation names its immediate parent honestly");
    expect(again.adopt_score(*again.score(), again.sources(), &error) && again.adoption_peak_pixel_bytes() == 16U, "self-adoption counts aliased input only once and remains transactionally valid");
    expect(again.begin(genome(), source(1U), {}, 3U, &error) && !again.adopted_origin() &&
        again.adopted_origin_identity().empty() && again.adoption_peak_pixel_bytes() == 0U, "explicit new draft clears manual origin");
    core::MutationLocks locks; locks.parameters.push_back({genome().operators[0U].instance_id, "amount_256"});
    expect(again.begin(genome(), source(0U), locks, 8U, &error) &&
        again.append_keyframe(7U, genome(), core::ScoreTransition::hold, &error), "replacement lock fixture");
    const auto locked = snapshot(again);
    expect(!again.replace_keyframe(7U, genome(128U), &error) && snapshot(again) == locked, "replacement preserves complete-score mutation locks");
}

void test_real_source_byte_ceiling() {
    // A bounded actual bank verifies admission before a fifth64MiB copy.
    // Existing SHA-256 identity workspace is additional transient memory;
    // this serial test renders no large images.
    app::ScoreAuthoringModel model; std::string error;
    auto image = core::make_rgba8_image(4096U, 4096U);
    if (!image.ok()) throw std::runtime_error(image.error->message);
    expect(model.begin(genome(), *image.image, {}, 6U, &error), "64MiB first source admitted within bank budget");
    for (std::uint64_t i = 1U; i < 4U; ++i) {
        image.image->bytes[0U] = static_cast<std::uint8_t>(i);
        expect(model.append_source_cut(i, *image.image, false, &error), "source bank admits exact256MiB boundary");
    }
    const auto score_before = core::serialize_canonical_score(*model.score()); const auto revision = model.revision();
    image.image->bytes[0U] = 4U;
    expect(!model.append_source_cut(4U, *image.image, false, &error) && error.find("256 MiB") != std::string::npos,
        "aggregate pixel-byte ceiling rejects next source before ownership copy");
    expect(model.sources().size() == 4U && model.revision() == revision && core::serialize_canonical_score(*model.score()) == score_before,
        "byte-budget failure preserves exact prior authored score and bank");
    image.image->bytes[0U] = 2U;
    expect(model.append_source_cut(4U, *image.image, true, &error) && model.sources().size() == 4U,
        "exact-byte-budget bank can reuse existing normalized pixels");
}

}  // namespace

int main() {
    test_begin_and_transactional_failures();
    test_authored_workflow_and_preview_snapshot();
    test_compatibility_and_locks();
    test_count_ceilings();
    test_real_source_byte_ceiling();
    test_reopened_manual_continuation();
    if (failures != 0) { std::cerr << failures << " score authoring failures\n"; return 1; }
    std::cout << "FAULTMINE transactional score authoring contracts passed\n";
    return 0;
}
