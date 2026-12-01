#include "faultmine/score_trajectory.hpp"

#include "faultmine/sha256.hpp"
#include "json.hpp"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

namespace faultmine::core {
namespace {

static_assert(kExplorationPolicyVersion == 1U && kScorePolicyVersion == 1U,
    "Trajectory score policy1 requires preserved exploration and score policies");

ScoreError error(std::string path, std::string message,
    const ScoreErrorCode code = ScoreErrorCode::invalid_score) {
    return {code, std::move(path), std::move(message), std::nullopt, std::nullopt};
}
bool take_bytes(std::size_t& total, const std::size_t count) noexcept {
    if (count > kMaximumScoreTrajectoryJsonBytes - total) return false;
    total += count; return true;
}
std::string quote(const std::string_view text) {
    return '"' + json::escape_string(text) + '"';
}
std::string object_text(std::string text) {
    if (!text.empty() && text.back() == '\n') text.pop_back();
    return text;
}
bool less_id(const InstanceId a, const InstanceId b) noexcept {
    return a.high < b.high || (a.high == b.high && a.low < b.low);
}
MutationLocks sorted_locks(MutationLocks locks) {
    std::sort(locks.operators.begin(), locks.operators.end(), less_id);
    std::sort(locks.parameters.begin(), locks.parameters.end(), [](const auto& a, const auto& b) {
        return a.instance_id == b.instance_id ? a.parameter < b.parameter : less_id(a.instance_id, b.instance_id);
    });
    return locks;
}
bool same_locks(const MutationLocks& a, const MutationLocks& b) {
    if (a.operators.size() != b.operators.size() || a.parameters.size() != b.parameters.size()) return false;
    const auto x = sorted_locks(a), y = sorted_locks(b);
    return x.operators == y.operators && x.parameters == y.parameters;
}
std::string locks_json(const MutationLocks& locks) {
    const auto sorted = sorted_locks(locks);
    std::string out = "{\"operators\":[";
    for (std::size_t i = 0U; i < sorted.operators.size(); ++i) {
        if (i != 0U) out += ',';
        out += quote(sorted.operators[i].to_string());
    }
    out += "],\"parameters\":[";
    for (std::size_t i = 0U; i < sorted.parameters.size(); ++i) {
        if (i != 0U) out += ',';
        out += "{\"instance_id\":" + quote(sorted.parameters[i].instance_id.to_string()) +
            ",\"parameter\":" + quote(sorted.parameters[i].parameter) + '}';
    }
    return out + "]}";
}
std::string excavation_json(const ScoreTrajectoryExcavation& excavation) {
    const auto& r = excavation.request;
    return "{\"seed\":" + quote(r.seed.to_string()) + ",\"first_ordinal\":" + std::to_string(r.ordinal) +
        ",\"radius\":" + quote(mutation_radius_name(r.radius)) + ",\"family\":" + quote(gene_family_name(r.family)) +
        ",\"direction\":" + std::to_string(r.direction) + ",\"expanding\":" + (excavation.expanding ? "true" : "false") +
        ",\"locks\":" + locks_json(r.locks) + '}';
}
bool valid_radius(const MutationRadius radius) noexcept {
    return radius == MutationRadius::low || radius == MutationRadius::medium || radius == MutationRadius::high;
}
bool valid_family(const GeneFamily family) noexcept {
    return parse_gene_family(gene_family_name(family)).has_value();
}

std::optional<ScoreError> validate_layout(const ScoreTrajectoryLayout& layout) {
    if (layout.keyframe_frames.size() < 2U || layout.keyframe_frames.size() > kMaximumScoreKeyframes) {
        return error("$.layout.keyframe_frames", "trajectory requires 2..64 explicit keyframe placements", ScoreErrorCode::resource_limit);
    }
    if (layout.frame_count < 2U || layout.frame_count > kMaximumRenaissanceReplayTicks) {
        return error("$.layout.frame_count", "trajectory score duration must be 2..4096 frames", ScoreErrorCode::resource_limit);
    }
    if (layout.incoming != ScoreTransition::morph && layout.incoming != ScoreTransition::hold) {
        return error("$.layout.incoming", "trajectory incoming transition must be morph or hold");
    }
    for (std::size_t i = 0U; i < layout.keyframe_frames.size(); ++i) {
        if ((i == 0U && layout.keyframe_frames[i] != 0U) || layout.keyframe_frames[i] >= layout.frame_count ||
            (i != 0U && layout.keyframe_frames[i] <= layout.keyframe_frames[i - 1U])) {
            return error("$.layout.keyframe_frames", "trajectory placements must strictly increase from frame0 within duration");
        }
    }
    return std::nullopt;
}

Score make_scaffold(const Genome& anchor, const MutationLocks& locks,
    const ScoreTrajectoryLayout& layout, const ScoreTrajectoryScene& scene) {
    Score score; score.frame_count = layout.frame_count; score.locks = locks;
    score.sources = scene.sources; score.source_cues = scene.source_cues; score.reset_cues = scene.reset_cues;
    score.keyframes.reserve(layout.keyframe_frames.size());
    for (const auto frame : layout.keyframe_frames) score.keyframes.push_back({frame, anchor, layout.incoming});
    score.keyframes.back().transition = ScoreTransition::hold;
    return score;
}

std::optional<ScoreError> generation_budget(const Genome& anchor, const MutationLocks& locks,
    const ScoreTrajectoryLayout& layout, const ScoreTrajectoryScene& scene) {
    // Reject aggregate expansion before duplicating the anchor K times. The
    // ordinary score validator subsequently checks exact serialized overhead.
    std::size_t parameters{};
    for (const auto& instance : anchor.operators) parameters += instance.parameters.size();
    if (parameters > kMaximumScoreParameterValues / layout.keyframe_frames.size() ||
        serialize_canonical_genome(anchor).size() > kMaximumScoreJsonBytes / layout.keyframe_frames.size()) {
        return error("$.layout", "expanded trajectory keys exceed score parameter or JSON byte budget", ScoreErrorCode::resource_limit);
    }
    if (scene.sources.empty() || scene.sources.size() > kMaximumScoreSources || scene.source_cues.empty() ||
        scene.source_cues.size() > kMaximumScoreCues || scene.reset_cues.size() > kMaximumScoreCues ||
        locks.operators.size() > kMaximumGenomeOperators || locks.parameters.size() > 4096U) {
        return error("$.scene", "trajectory scene/lock counts exceed score limits", ScoreErrorCode::resource_limit);
    }
    for (const auto& source : scene.sources) {
        if (source.identity.size() != 64U) return error("$.sources", "source identity must be a lowercase SHA-256 string");
    }
    for (const auto& cue : scene.source_cues) {
        if (cue.source_indices.empty() || cue.source_indices.size() > kMaximumScoreSources) {
            return error("$.source_cues", "source cue requires 1..64 ordered indices", ScoreErrorCode::resource_limit);
        }
    }
    for (const auto& cue : scene.reset_cues) {
        if (cue.operators.size() > kMaximumGenomeOperators) return error("$.reset_cues", "reset target count exceeds 64", ScoreErrorCode::resource_limit);
    }
    for (const auto& lock : locks.parameters) {
        if (lock.parameter.size() > 256U) return error("$.locks", "exploration record parameter names exceed 256 bytes", ScoreErrorCode::resource_limit);
    }
    return std::nullopt;
}

std::optional<ScoreError> bounded_parent(const Genome& parent, const OperatorRegistry& registry,
    const std::string& path, std::size_t& bytes) {
    if (parent.operators.size() > kMaximumGenomeOperators) {
        return error(path, "trajectory parent exceeds 64 operators", ScoreErrorCode::resource_limit);
    }
    std::size_t parameters{}, text{};
    for (const auto& instance : parent.operators) {
        if (instance.parameters.size() > kMaximumScoreParameterValues - parameters) {
            return error(path, "trajectory parent exceeds 65536 parameter values", ScoreErrorCode::resource_limit);
        }
        parameters += instance.parameters.size();
        if (!take_bytes(text, instance.type_id.size())) return error(path, "parent text exceeds sidecar bound", ScoreErrorCode::resource_limit);
        for (const auto& [name, value] : instance.parameters) {
            if (!take_bytes(text, name.size())) return error(path, "parent text exceeds sidecar bound", ScoreErrorCode::resource_limit);
            if (const auto* value_text = std::get_if<std::string>(&value); value_text != nullptr && !take_bytes(text, value_text->size())) {
                return error(path, "parent text exceeds sidecar bound", ScoreErrorCode::resource_limit);
            }
        }
    }
    if (const auto invalid = validate_genome(parent, registry)) return error(path + invalid->path.substr(1U), invalid->message);
    if (!take_bytes(bytes, serialize_canonical_genome(parent).size())) {
        return error("$", "trajectory parent/record bytes exceed 8 MiB", ScoreErrorCode::resource_limit);
    }
    return std::nullopt;
}

std::optional<ScoreError> bounded_derivation(const Score& score, const ScoreTrajectoryDerivation& derivation,
    const OperatorRegistry& registry) {
    if (derivation.schema_version != kScoreTrajectorySchemaVersion || derivation.policy_version != kScoreTrajectoryPolicyVersion) {
        return error("$", "unsupported trajectory sidecar schema or policy");
    }
    if (derivation.score_identity.size() != 64U || derivation.ordered_parents.size() != (derivation.excavation ? 1U : 2U)) {
        return error("$.ordered_parents", "trajectory requires its complete score binding and exactly one excavation or two ordered morph parents");
    }
    if (derivation.keys.size() != score.keyframes.size() || derivation.keys.size() < 2U) {
        return error("$.keys", "trajectory records must match every one of 2..64 score keys");
    }
    std::size_t bytes{};
    for (std::size_t i = 0U; i < derivation.ordered_parents.size(); ++i) {
        if (auto invalid = bounded_parent(derivation.ordered_parents[i], registry,
            "$.ordered_parents[" + std::to_string(i) + "].genome", bytes)) return invalid;
    }
    if (derivation.excavation) {
        const auto& request = derivation.excavation->request;
        if (!same_locks(request.locks, score.locks) || !valid_radius(request.radius) || !valid_family(request.family) ||
            request.direction < -1 || request.direction > 1) {
            return error("$.excavation", "excavation recipe must have valid radius/family/direction and the score's exact lock set");
        }
        if (!take_bytes(bytes, excavation_json(*derivation.excavation).size())) {
            return error("$.excavation", "trajectory recipe exceeds sidecar byte bound", ScoreErrorCode::resource_limit);
        }
    }
    for (std::size_t i = 0U; i < derivation.keys.size(); ++i) {
        const auto& key = derivation.keys[i]; const auto path = "$.keys[" + std::to_string(i) + ']';
        if (key.frame != score.keyframes[i].frame) return error(path + ".frame", "trajectory placement differs from bound score");
        if (!key.derivation) {
            if (!derivation.excavation || i != 0U) return error(path + ".derivation", "only excavation's exact anchor may have no derivation record");
            continue;
        }
        if (derivation.excavation && i == 0U) return error(path + ".derivation", "excavation anchor must remain explicit and underived");
        const auto& record = *key.derivation;
        if (!same_locks(record.locks, score.locks) || record.ordered_parent_identities.size() != derivation.ordered_parents.size() ||
            record.operation.size() > 32U || record.result_genome_identity.size() != 64U ||
            std::any_of(record.ordered_parent_identities.begin(), record.ordered_parent_identities.end(),
                [](const auto& identity) { return identity.size() != 64U; })) {
            return error(path + ".derivation", "record parent/lock/identity shape differs from trajectory");
        }
        const auto text = serialize_exploration_record(record);
        if (!take_bytes(bytes, text.size())) return error(path, "trajectory records exceed 8 MiB", ScoreErrorCode::resource_limit);
        if (const auto parsed = parse_exploration_record(text); !parsed.ok()) return error(path + ".derivation", parsed.error);
    }
    if (serialize_canonical_score_trajectory(derivation).size() > kMaximumScoreTrajectoryJsonBytes) {
        return error("$", "trajectory sidecar exceeds 8 MiB", ScoreErrorCode::resource_limit);
    }
    return std::nullopt;
}

}  // namespace

std::string serialize_canonical_score_trajectory(const ScoreTrajectoryDerivation& derivation) {
    std::string out = "{\"format\":\"faultmine-score-trajectory\",\"schema_version\":" + std::to_string(derivation.schema_version) +
        ",\"policy_version\":" + std::to_string(derivation.policy_version) + ",\"score_identity\":" + quote(derivation.score_identity) +
        ",\"operation\":" + quote(derivation.excavation ? "excavation" : "morph") + ",\"excavation\":" +
        (derivation.excavation ? excavation_json(*derivation.excavation) : "null") + ",\"ordered_parents\":[";
    for (std::size_t i = 0U; i < derivation.ordered_parents.size(); ++i) {
        if (i != 0U) out += ',';
        out += "{\"genome_identity\":" + quote(genome_identity_hex(derivation.ordered_parents[i])) +
            ",\"genome\":" + object_text(serialize_canonical_genome(derivation.ordered_parents[i])) + '}';
    }
    out += "],\"keys\":[";
    for (std::size_t i = 0U; i < derivation.keys.size(); ++i) {
        if (i != 0U) out += ',';
        out += "{\"frame\":" + std::to_string(derivation.keys[i].frame) + ",\"derivation\":" +
            (derivation.keys[i].derivation ? object_text(serialize_exploration_record(*derivation.keys[i].derivation)) : "null") + '}';
    }
    return out + "]}\n";
}

std::string score_trajectory_identity_hex(const ScoreTrajectoryDerivation& derivation) {
    return sha256_hex("FAULTMINE-SCORE-TRAJECTORY-v1\n" + serialize_canonical_score_trajectory(derivation));
}

std::optional<ScoreError> validate_score_trajectory(const Score& score,
    const ScoreTrajectoryDerivation& derivation, const OperatorRegistry& registry) {
    if (const auto invalid = validate_score(score, registry)) return invalid;
    if (const auto invalid = bounded_derivation(score, derivation, registry)) return invalid;
    if (score_identity_hex(score) != derivation.score_identity) {
        return error("$.score_identity", "trajectory sidecar binds a different complete score");
    }
    if (score.keyframes.front().genome != derivation.ordered_parents.front()) {
        return error("$.ordered_parents[0]", "trajectory frame0 must be the exact first parent genome");
    }
    for (std::size_t i = 0U; i + 1U < score.keyframes.size(); ++i) {
        if (score.keyframes[i].transition != score.keyframes.front().transition) {
            return error("$.keyframes", "trajectory uses one explicit incoming transition policy for every interval");
        }
    }
    TrajectoryResult regenerated;
    const std::size_t offset = derivation.excavation ? 1U : 0U;
    if (derivation.excavation) {
        regenerated = excavation_trajectory(derivation.ordered_parents.front(), registry,
            derivation.excavation->request, derivation.keys.size() - 1U, derivation.excavation->expanding);
    } else {
        regenerated = morph_trajectory(derivation.ordered_parents[0U], derivation.ordered_parents[1U],
            registry, derivation.keys.size(), score.locks);
    }
    if (!regenerated.ok()) return error("$.keys", "trajectory recipe cannot replay: " + regenerated.error);
    for (std::size_t i = offset; i < derivation.keys.size(); ++i) {
        const auto& expected = regenerated.points[i - offset];
        const auto& record = *derivation.keys[i].derivation;
        const auto path = "$.keys[" + std::to_string(i) + "].derivation";
        if (serialize_exploration_record(record) != serialize_exploration_record(expected.record)) {
            return error(path, "record differs from exact trajectory recipe at this ordinal/fraction");
        }
        if (*expected.genome != score.keyframes[i].genome) {
            return error(path, "regenerated trajectory key differs from the bound ordinary genome");
        }
        const auto replay = replay_exploration(record, derivation.ordered_parents, registry);
        if (!replay.ok()) return error(path, replay.error);
        if (*replay.genome != score.keyframes[i].genome) return error(path, "individual derivation replay differs from score key");
    }
    return std::nullopt;
}

ScoreTrajectoryResult make_excavation_score_trajectory(const Genome& anchor,
    const OperatorRegistry& registry, const ExcavationRequest& request, const bool expanding,
    const ScoreTrajectoryLayout& layout, const ScoreTrajectoryScene& scene) {
    if (const auto invalid = validate_layout(layout)) return {{}, {}, invalid};
    std::size_t parent_bytes{};
    if (const auto invalid = bounded_parent(anchor, registry, "$.ordered_parents[0].genome", parent_bytes)) return {{}, {}, invalid};
    if (!valid_radius(request.radius) || !valid_family(request.family) || request.direction < -1 || request.direction > 1) {
        return {{}, {}, error("$.excavation", "invalid excavation family/radius/direction")};
    }
    if (const auto invalid = generation_budget(anchor, request.locks, layout, scene)) return {{}, {}, invalid};
    Score score = make_scaffold(anchor, request.locks, layout, scene);
    if (const auto invalid = validate_score(score, registry)) return {{}, {}, invalid};
    const auto generated = excavation_trajectory(anchor, registry, request, layout.keyframe_frames.size() - 1U, expanding);
    if (!generated.ok()) return {{}, {}, error("$.excavation", generated.error)};
    ScoreTrajectoryDerivation derivation;
    derivation.ordered_parents = {anchor}; derivation.excavation = ScoreTrajectoryExcavation{request, expanding};
    derivation.keys.push_back({0U, std::nullopt});
    for (std::size_t i = 0U; i < generated.points.size(); ++i) {
        score.keyframes[i + 1U].genome = *generated.points[i].genome;
        derivation.keys.push_back({layout.keyframe_frames[i + 1U], generated.points[i].record});
    }
    if (const auto invalid = validate_score(score, registry)) return {{}, {}, invalid};
    derivation.score_identity = score_identity_hex(score);
    if (const auto invalid = validate_score_trajectory(score, derivation, registry)) return {{}, {}, invalid};
    return {std::move(score), std::move(derivation), std::nullopt};
}

ScoreTrajectoryResult make_morph_score_trajectory(const Genome& first, const Genome& second,
    const OperatorRegistry& registry, const MutationLocks& locks,
    const ScoreTrajectoryLayout& layout, const ScoreTrajectoryScene& scene) {
    if (const auto invalid = validate_layout(layout)) return {{}, {}, invalid};
    std::size_t parent_bytes{};
    if (const auto invalid = bounded_parent(first, registry, "$.ordered_parents[0].genome", parent_bytes)) return {{}, {}, invalid};
    if (const auto invalid = bounded_parent(second, registry, "$.ordered_parents[1].genome", parent_bytes)) return {{}, {}, invalid};
    if (const auto invalid = generation_budget(first, locks, layout, scene)) return {{}, {}, invalid};
    if (const auto invalid = generation_budget(second, locks, layout, scene)) return {{}, {}, invalid};
    Score score = make_scaffold(first, locks, layout, scene);
    if (const auto invalid = validate_score(score, registry)) return {{}, {}, invalid};
    const auto generated = morph_trajectory(first, second, registry, layout.keyframe_frames.size(), locks);
    if (!generated.ok()) return {{}, {}, error("$.keys", generated.error)};
    ScoreTrajectoryDerivation derivation; derivation.ordered_parents = {first, second};
    for (std::size_t i = 0U; i < generated.points.size(); ++i) {
        score.keyframes[i].genome = *generated.points[i].genome;
        derivation.keys.push_back({layout.keyframe_frames[i], generated.points[i].record});
    }
    if (const auto invalid = validate_score(score, registry)) return {{}, {}, invalid};
    derivation.score_identity = score_identity_hex(score);
    if (const auto invalid = validate_score_trajectory(score, derivation, registry)) return {{}, {}, invalid};
    return {std::move(score), std::move(derivation), std::nullopt};
}

namespace {

struct ParseFailure {
    std::string path;
    std::string message;
};
[[noreturn]] void fail(const std::string& path, const std::string& message) {
    throw ParseFailure{path, message};
}
void exact_fields(const json::Value& value, const std::initializer_list<std::string_view> names,
    const std::string& path) {
    if (value.type != json::ValueType::object || value.object.size() != names.size()) {
        fail(path, "expected object with exactly the required fields");
    }
    for (const auto& [name, ignored] : value.object) {
        (void)ignored;
        if (std::find(names.begin(), names.end(), name) == names.end()) fail(path + '.' + name, "unknown field");
    }
}
const json::Value& field(const json::Value& object, const std::string_view name) {
    for (const auto& item : object.object) if (item.first == name) return item.second;
    throw std::logic_error("trajectory parser required fields were not checked");
}
std::uint64_t unsigned_value(const json::Value& value, const std::string& path) {
    if (value.type != json::ValueType::number || value.text.empty() || value.text.front() == '-' ||
        value.text.find_first_of(".eE") != std::string::npos) fail(path, "expected unsigned decimal integer");
    std::uint64_t result{};
    const auto converted = std::from_chars(value.text.data(), value.text.data() + value.text.size(), result);
    if (converted.ec != std::errc{} || converted.ptr != value.text.data() + value.text.size()) {
        fail(path, "unsigned integer is invalid or exceeds uint64");
    }
    return result;
}
std::uint32_t version_value(const json::Value& value, const std::string& path) {
    const auto result = unsigned_value(value, path);
    if (result > std::numeric_limits<std::uint32_t>::max()) fail(path, "version exceeds uint32");
    return static_cast<std::uint32_t>(result);
}
std::string text_value(const json::Value& value, const std::string& path, const std::size_t limit) {
    if (value.type != json::ValueType::string || value.text.size() > limit) fail(path, "expected bounded text field");
    return value.text;
}
bool boolean_value(const json::Value& value, const std::string& path) {
    if (value.type != json::ValueType::boolean) fail(path, "expected boolean");
    return value.boolean;
}
std::span<const json::Value> array_value(const json::Value& value, const std::string& path,
    const std::size_t minimum, const std::size_t maximum) {
    if (value.type != json::ValueType::array || value.array.size() < minimum || value.array.size() > maximum) {
        fail(path, "array count exceeds the required bounded range");
    }
    return value.array;
}
std::string value_json(const json::Value& value) {
    switch (value.type) {
        case json::ValueType::null_value: return "null";
        case json::ValueType::boolean: return value.boolean ? "true" : "false";
        case json::ValueType::number: return value.text;
        case json::ValueType::string: return quote(value.text);
        case json::ValueType::array: {
            std::string out = "[";
            for (std::size_t i = 0U; i < value.array.size(); ++i) {
                if (i != 0U) out += ',';
                out += value_json(value.array[i]);
            }
            return out + ']';
        }
        case json::ValueType::object: {
            std::string out = "{";
            for (std::size_t i = 0U; i < value.object.size(); ++i) {
                if (i != 0U) out += ',';
                out += quote(value.object[i].first) + ':' + value_json(value.object[i].second);
            }
            return out + '}';
        }
    }
    throw std::logic_error("unknown parsed JSON type");
}
InstanceId read_instance(const json::Value& value, const std::string& path) {
    const auto text = text_value(value, path, 32U); const auto id = InstanceId::parse(text);
    if (!id) fail(path, "invalid operator instance identity");
    return *id;
}
MutationLocks read_locks(const json::Value& value, const std::string& path) {
    exact_fields(value, {"operators", "parameters"}, path);
    MutationLocks locks;
    const std::string operator_path = path + ".operators", parameter_path = path + ".parameters";
    for (const auto& item : array_value(field(value, "operators"), operator_path, 0U, kMaximumGenomeOperators)) {
        locks.operators.push_back(read_instance(item, path + ".operators"));
    }
    for (const auto& item : array_value(field(value, "parameters"), parameter_path, 0U, 4096U)) {
        exact_fields(item, {"instance_id", "parameter"}, path + ".parameters");
        locks.parameters.push_back({read_instance(field(item, "instance_id"), path + ".parameters.instance_id"),
            text_value(field(item, "parameter"), path + ".parameters.parameter", 256U)});
    }
    return locks;
}
ScoreTrajectoryExcavation read_excavation(const json::Value& value) {
    const std::string path = "$.excavation";
    exact_fields(value, {"seed", "first_ordinal", "radius", "family", "direction", "expanding", "locks"}, path);
    ScoreTrajectoryExcavation result;
    const auto seed = RootSeed::parse(text_value(field(value, "seed"), path + ".seed", 16U));
    if (!seed) fail(path + ".seed", "invalid excavation seed");
    result.request.seed = *seed;
    result.request.ordinal = unsigned_value(field(value, "first_ordinal"), path + ".first_ordinal");
    const auto radius = text_value(field(value, "radius"), path + ".radius", 6U);
    if (radius == "low") result.request.radius = MutationRadius::low;
    else if (radius == "medium") result.request.radius = MutationRadius::medium;
    else if (radius == "high") result.request.radius = MutationRadius::high;
    else fail(path + ".radius", "invalid mutation radius");
    const auto family = parse_gene_family(text_value(field(value, "family"), path + ".family", 32U));
    if (!family) fail(path + ".family", "invalid gene family");
    result.request.family = *family;
    const auto& direction = field(value, "direction");
    if (direction.type != json::ValueType::number) fail(path + ".direction", "expected integer direction -1,0,1");
    if (direction.text == "-1") result.request.direction = -1;
    else if (direction.text == "0") result.request.direction = 0;
    else if (direction.text == "1") result.request.direction = 1;
    else fail(path + ".direction", "direction must be exactly -1,0,1");
    result.expanding = boolean_value(field(value, "expanding"), path + ".expanding");
    result.request.locks = read_locks(field(value, "locks"), path + ".locks");
    return result;
}

}  // namespace

ScoreTrajectoryParseResult parse_score_trajectory(const std::string_view text,
    const Score& score, const OperatorRegistry& registry) {
    if (text.size() > kMaximumScoreTrajectoryJsonBytes) {
        return {{}, error("$", "trajectory sidecar exceeds 8 MiB", ScoreErrorCode::resource_limit)};
    }
    const auto parsed = json::parse(text);
    if (!parsed.value) return {{}, error("$", "invalid trajectory JSON: " + parsed.error->message)};
    try {
        const auto& root = *parsed.value;
        exact_fields(root, {"format", "schema_version", "policy_version", "score_identity", "operation", "excavation", "ordered_parents", "keys"}, "$");
        if (text_value(field(root, "format"), "$.format", 32U) != "faultmine-score-trajectory") fail("$.format", "unexpected format");
        ScoreTrajectoryDerivation derivation;
        derivation.schema_version = version_value(field(root, "schema_version"), "$.schema_version");
        derivation.policy_version = version_value(field(root, "policy_version"), "$.policy_version");
        derivation.score_identity = text_value(field(root, "score_identity"), "$.score_identity", 64U);
        const auto operation = text_value(field(root, "operation"), "$.operation", 16U);
        if (operation == "excavation") derivation.excavation = read_excavation(field(root, "excavation"));
        else if (operation != "morph" || field(root, "excavation").type != json::ValueType::null_value) {
            fail("$.operation", "operation must be excavation with recipe or morph with null recipe");
        }
        const auto parents = array_value(field(root, "ordered_parents"), "$.ordered_parents", 1U, 2U);
        for (std::size_t i = 0U; i < parents.size(); ++i) {
            const auto path = "$.ordered_parents[" + std::to_string(i) + ']';
            exact_fields(parents[i], {"genome_identity", "genome"}, path);
            const auto identity = text_value(field(parents[i], "genome_identity"), path + ".genome_identity", 64U);
            auto genome = parse_genome(value_json(field(parents[i], "genome")), registry);
            if (!genome.ok()) fail(path + ".genome" + genome.error->path.substr(1U), genome.error->message);
            if (genome_identity_hex(*genome.genome) != identity) fail(path + ".genome_identity", "embedded parent identity mismatch");
            derivation.ordered_parents.push_back(std::move(*genome.genome));
        }
        const auto keys = array_value(field(root, "keys"), "$.keys", 2U, kMaximumScoreKeyframes);
        for (std::size_t i = 0U; i < keys.size(); ++i) {
            const auto path = "$.keys[" + std::to_string(i) + ']';
            exact_fields(keys[i], {"frame", "derivation"}, path);
            ScoreTrajectoryKey key; key.frame = unsigned_value(field(keys[i], "frame"), path + ".frame");
            const auto& record = field(keys[i], "derivation");
            if (record.type != json::ValueType::null_value) {
                auto parsed_record = parse_exploration_record(value_json(record));
                if (!parsed_record.ok()) fail(path + ".derivation", parsed_record.error);
                key.derivation = std::move(*parsed_record.record);
            }
            derivation.keys.push_back(std::move(key));
        }
        if (const auto invalid = validate_score_trajectory(score, derivation, registry)) return {{}, invalid};
        return {std::move(derivation), std::nullopt};
    } catch (const ParseFailure& failure) {
        return {{}, error(failure.path, failure.message)};
    }
}

}  // namespace faultmine::core
