#include "faultmine/score.hpp"

#include "faultmine/exploration.hpp"
#include "faultmine/sha256.hpp"
#include "json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <exception>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace faultmine::core {
namespace {

static_assert(kExplorationPolicyVersion == 1U,
    "Score policy 1 requires the preserved exploration policy 1 morph contract");

ScoreError error(const ScoreErrorCode code, std::string path, std::string message,
    const std::optional<std::uint64_t> frame = std::nullopt) {
    return ScoreError{code, std::move(path), std::move(message), frame, std::nullopt};
}

bool valid_identity(const std::string_view identity) noexcept {
    return identity.size() == 64U && std::all_of(identity.begin(), identity.end(), [](const char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

bool less_id(const InstanceId a, const InstanceId b) noexcept {
    return a.high < b.high || (a.high == b.high && a.low < b.low);
}

std::vector<InstanceId> sorted_ids(std::vector<InstanceId> ids) {
    std::sort(ids.begin(), ids.end(), less_id);
    return ids;
}

std::vector<MutationParameterLock> sorted_parameter_locks(std::vector<MutationParameterLock> locks) {
    std::sort(locks.begin(), locks.end(), [](const auto& a, const auto& b) {
        return a.instance_id == b.instance_id ? a.parameter < b.parameter : less_id(a.instance_id, b.instance_id);
    });
    return locks;
}

const OperatorInstance* find_instance(const Genome& genome, const InstanceId id) noexcept {
    const auto found = std::find_if(genome.operators.begin(), genome.operators.end(),
        [id](const OperatorInstance& instance) { return instance.instance_id == id; });
    return found == genome.operators.end() ? nullptr : &*found;
}

std::string_view transition_name(const ScoreTransition transition) noexcept {
    switch (transition) {
        case ScoreTransition::morph: return "morph";
        case ScoreTransition::hold: return "hold";
    }
    return "invalid";
}

std::string_view source_mode_name(const ScoreSourceMode mode) noexcept {
    switch (mode) {
        case ScoreSourceMode::hold: return "hold";
        case ScoreSourceMode::loop: return "loop";
        case ScoreSourceMode::ping_pong: return "ping-pong";
    }
    return "invalid";
}

void append_ids(std::string& out, const std::vector<InstanceId>& ids) {
    out += '[';
    bool first = true;
    for (const auto id : sorted_ids(ids)) {
        if (!first) out += ',';
        first = false;
        out += '"'; out += id.to_string(); out += '"';
    }
    out += ']';
}

std::optional<ScoreError> compatible_keyframe(const Genome& base, const Genome& other,
    const MutationLocks& locks, const std::string& path) {
    if (base.root_seed != other.root_seed || base.operators.size() != other.operators.size()) {
        return error(ScoreErrorCode::invalid_score, path,
            "score keyframes must preserve the first genome's root seed and operator count");
    }
    for (std::size_t i = 0U; i < base.operators.size(); ++i) {
        const auto& a = base.operators[i];
        const auto& b = other.operators[i];
        if (a.instance_id != b.instance_id || a.type_id != b.type_id || a.type_version != b.type_version ||
            a.parameters.size() != b.parameters.size()) {
            return error(ScoreErrorCode::invalid_score, path,
                "score keyframes require identical ordered instance IDs, types, versions and parameter keys");
        }
        for (const auto& [name, value] : a.parameters) {
            const auto found = b.parameters.find(name);
            if (found == b.parameters.end() || parameter_kind(value) != parameter_kind(found->second)) {
                return error(ScoreErrorCode::invalid_score, path,
                    "score keyframes require identical typed parameter keys");
            }
        }
        if (std::find(locks.operators.begin(), locks.operators.end(), a.instance_id) != locks.operators.end() && a != b) {
            return error(ScoreErrorCode::invalid_score, path,
                "keyframe changes a locked operator; locked values must equal the first keyframe");
        }
    }
    for (const auto& lock : locks.parameters) {
        if (find_instance(base, lock.instance_id)->parameters.at(lock.parameter) !=
            find_instance(other, lock.instance_id)->parameters.at(lock.parameter)) {
            return error(ScoreErrorCode::invalid_score, path,
                "keyframe changes a locked parameter; locked values must equal the first keyframe");
        }
    }
    return std::nullopt;
}

ScoreFramePlanResult evaluate_validated_score(const Score& score, const OperatorRegistry& registry,
    const std::uint64_t frame) {
    ScoreFramePlan plan;
    plan.frame_index = frame;
    const auto next_key = std::upper_bound(score.keyframes.begin(), score.keyframes.end(), frame,
        [](const auto n, const ScoreKeyframe& key) { return n < key.frame; });
    const auto& key = *std::prev(next_key);
    if (key.transition == ScoreTransition::morph && next_key != score.keyframes.end() && frame != key.frame) {
        const auto morph = morph_genomes(key.genome, next_key->genome, registry,
            MorphRequest{static_cast<std::uint32_t>(frame - key.frame),
                static_cast<std::uint32_t>(next_key->frame - key.frame), score.locks});
        if (!morph.ok()) {
            return {std::nullopt, error(ScoreErrorCode::invalid_score, "$.keyframes", morph.error, frame)};
        }
        plan.genome = *morph.genome;
    } else {
        plan.genome = key.genome;
    }
    const auto next_cue = std::upper_bound(score.source_cues.begin(), score.source_cues.end(), frame,
        [](const auto n, const ScoreSourceCue& cue) { return n < cue.frame; });
    const auto& source_cue = *std::prev(next_cue);
    plan.source_cue_frame = source_cue.frame;
    const auto count = static_cast<std::uint64_t>(source_cue.source_indices.size());
    const auto step = (frame - source_cue.frame) / source_cue.frames_per_source;
    std::uint64_t cursor{};
    if (source_cue.mode == ScoreSourceMode::hold) {
        cursor = std::min(step, count - 1U);
    } else if (source_cue.mode == ScoreSourceMode::loop) {
        cursor = step % count;
    } else if (count > 1U) {
        const auto period = 2U * (count - 1U);
        const auto phase = step % period;
        cursor = phase < count ? phase : period - phase;
    }
    plan.source_index = source_cue.source_indices[static_cast<std::size_t>(cursor)];
    plan.reset_all_history = frame == 0U || (source_cue.frame == frame && source_cue.reset_history);
    const auto reset = std::lower_bound(score.reset_cues.begin(), score.reset_cues.end(), frame,
        [](const ScoreResetCue& cue, const auto n) { return cue.frame < n; });
    if (reset != score.reset_cues.end() && reset->frame == frame) {
        if (reset->operators.empty()) plan.reset_all_history = true;
        else if (!plan.reset_all_history) plan.reset_operators = sorted_ids(reset->operators);
    }
    return {std::move(plan), std::nullopt};
}

}  // namespace

std::optional<ScoreError> validate_score(const Score& score, const OperatorRegistry& registry) {
    if (score.schema_version != kScoreSchemaVersion || score.policy_version != kScorePolicyVersion ||
        score.engine_contract_version != kEngineContractVersion) {
        return error(ScoreErrorCode::invalid_score, "$", "unsupported score schema, policy or engine version");
    }
    if (score.frame_count == 0U || score.frame_count > kMaximumRenaissanceReplayTicks) {
        return error(ScoreErrorCode::resource_limit, "$.frame_count", "score duration must be 1..4096 semantic frames");
    }
    if (score.sources.empty() || score.sources.size() > kMaximumScoreSources) {
        return error(ScoreErrorCode::resource_limit, "$.sources", "score requires 1..64 normalized sources");
    }
    std::set<std::string> source_ids;
    std::size_t source_bytes{};
    for (std::size_t i = 0U; i < score.sources.size(); ++i) {
        const auto& source = score.sources[i];
        const auto path = "$.sources[" + std::to_string(i) + "]";
        if (!valid_identity(source.identity) || !source_ids.insert(source.identity).second) {
            return error(ScoreErrorCode::invalid_score, path + ".identity", "source identities must be unique lowercase SHA-256 strings");
        }
        const auto bytes = canonical_rgba8_byte_size(source.width, source.height);
        if (!bytes || source.width != score.sources.front().width || source.height != score.sources.front().height) {
            return error(ScoreErrorCode::invalid_score, path, "all source dimensions must be valid and identical");
        }
        if (*bytes > kMaximumScoreSourceBytes - source_bytes) {
            return error(ScoreErrorCode::resource_limit, "$.sources", "normalized score source bank exceeds 256 MiB");
        }
        source_bytes += *bytes;
    }
    if (score.keyframes.empty() || score.keyframes.size() > kMaximumScoreKeyframes || score.keyframes.front().frame != 0U) {
        return error(ScoreErrorCode::invalid_score, "$.keyframes", "score requires 1..64 ordered genome keyframes beginning at frame 0");
    }
    if (score.locks.operators.size() > kMaximumGenomeOperators || score.locks.parameters.size() > 4096U) {
        return error(ScoreErrorCode::resource_limit, "$.locks", "score lock count exceeds 64 operators or 4096 parameters");
    }
    const auto& base = score.keyframes.front().genome;
    const auto sorted_operator_locks = sorted_ids(score.locks.operators);
    if (std::adjacent_find(sorted_operator_locks.begin(), sorted_operator_locks.end()) != sorted_operator_locks.end()) {
        return error(ScoreErrorCode::invalid_score, "$.locks.operators", "duplicate operator lock");
    }
    for (const auto id : sorted_operator_locks) {
        if (find_instance(base, id) == nullptr) return error(ScoreErrorCode::invalid_score, "$.locks.operators", "operator lock targets an absent instance");
    }
    const auto sorted_parameters = sorted_parameter_locks(score.locks.parameters);
    if (std::adjacent_find(sorted_parameters.begin(), sorted_parameters.end()) != sorted_parameters.end()) {
        return error(ScoreErrorCode::invalid_score, "$.locks.parameters", "duplicate parameter lock");
    }
    for (const auto& lock : sorted_parameters) {
        const auto* instance = find_instance(base, lock.instance_id);
        if (instance == nullptr || !instance->parameters.contains(lock.parameter)) {
            return error(ScoreErrorCode::invalid_score, "$.locks.parameters", "parameter lock targets an absent gene");
        }
    }
    std::size_t parameter_count{};
    std::size_t text_bytes{};
    for (std::size_t i = 0U; i < score.keyframes.size(); ++i) {
        const auto& key = score.keyframes[i];
        const auto path = "$.keyframes[" + std::to_string(i) + "]";
        if (key.frame >= score.frame_count || (i != 0U && key.frame <= score.keyframes[i - 1U].frame)) {
            return error(ScoreErrorCode::invalid_score, path + ".frame", "keyframe frames must strictly increase within score duration");
        }
        if (transition_name(key.transition) == "invalid" || (i + 1U == score.keyframes.size() && key.transition != ScoreTransition::hold)) {
            return error(ScoreErrorCode::invalid_score, path + ".transition", "transition must be morph or hold; final keyframe must hold");
        }
        if (key.genome.operators.size() > kMaximumGenomeOperators) {
            return error(ScoreErrorCode::resource_limit, path + ".genome", "score genome exceeds 64 operators");
        }
        for (const auto& instance : key.genome.operators) {
            if (instance.parameters.size() > kMaximumScoreParameterValues - parameter_count) {
                return error(ScoreErrorCode::resource_limit, "$.keyframes", "score exceeds 65536 total keyframe parameter values");
            }
            parameter_count += instance.parameters.size();
            for (const auto& [name, value] : instance.parameters) {
                if (name.size() > kMaximumScoreJsonBytes - text_bytes) {
                    return error(ScoreErrorCode::resource_limit, "$.keyframes", "score text exceeds 8 MiB");
                }
                text_bytes += name.size();
                if (const auto* text = std::get_if<std::string>(&value); text != nullptr) {
                    if (text->size() > kMaximumScoreJsonBytes - text_bytes) {
                        return error(ScoreErrorCode::resource_limit, "$.keyframes", "score text exceeds 8 MiB");
                    }
                    text_bytes += text->size();
                }
            }
        }
        if (const auto invalid = validate_genome(key.genome, registry)) {
            return error(ScoreErrorCode::invalid_score, path + ".genome" + invalid->path.substr(1U), invalid->message);
        }
        if (const auto invalid = compatible_keyframe(base, key.genome, score.locks, path + ".genome")) return invalid;
    }
    if (score.source_cues.empty() || score.source_cues.size() > kMaximumScoreCues || score.source_cues.front().frame != 0U) {
        return error(ScoreErrorCode::invalid_score, "$.source_cues", "score requires 1..256 ordered source cues beginning at frame 0");
    }
    for (std::size_t i = 0U; i < score.source_cues.size(); ++i) {
        const auto& cue = score.source_cues[i];
        const auto path = "$.source_cues[" + std::to_string(i) + "]";
        if (cue.frame >= score.frame_count || (i != 0U && cue.frame <= score.source_cues[i - 1U].frame)) {
            return error(ScoreErrorCode::invalid_score, path + ".frame", "source cue frames must strictly increase within score duration");
        }
        if (cue.source_indices.empty() || cue.source_indices.size() > kMaximumScoreSources ||
            cue.frames_per_source == 0U || cue.frames_per_source > kMaximumRenaissanceReplayTicks || source_mode_name(cue.mode) == "invalid") {
            return error(ScoreErrorCode::invalid_score, path, "source cue requires 1..64 indices, 1..4096 frames per source and hold, loop or ping-pong mode");
        }
        for (const auto index : cue.source_indices) {
            if (index >= score.sources.size()) return error(ScoreErrorCode::invalid_score, path + ".source_indices", "source cue references an absent source");
        }
    }
    if (score.reset_cues.size() > kMaximumScoreCues) {
        return error(ScoreErrorCode::resource_limit, "$.reset_cues", "score exceeds 256 reset cues");
    }
    for (std::size_t i = 0U; i < score.reset_cues.size(); ++i) {
        const auto& cue = score.reset_cues[i];
        const auto path = "$.reset_cues[" + std::to_string(i) + "]";
        if (cue.frame >= score.frame_count || (i != 0U && cue.frame <= score.reset_cues[i - 1U].frame)) {
            return error(ScoreErrorCode::invalid_score, path + ".frame", "reset cue frames must strictly increase within score duration");
        }
        if (cue.operators.size() > kMaximumGenomeOperators) return error(ScoreErrorCode::resource_limit, path + ".operators", "reset cue exceeds 64 target instances");
        const auto ids = sorted_ids(cue.operators);
        if (std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return error(ScoreErrorCode::invalid_score, path + ".operators", "duplicate reset target");
        for (const auto id : ids) {
            if (find_instance(base, id) == nullptr) return error(ScoreErrorCode::invalid_score, path + ".operators", "reset cue targets an absent instance");
        }
    }
    if (serialize_canonical_score(score).size() > kMaximumScoreJsonBytes) {
        return error(ScoreErrorCode::resource_limit, "$", "canonical score exceeds 8 MiB");
    }
    return std::nullopt;
}

std::optional<ScoreError> validate_score_sources(const Score& score, const std::span<const ImageBuffer> sources) {
    if (sources.empty() || sources.size() != score.sources.size() || sources.size() > kMaximumScoreSources) {
        return error(ScoreErrorCode::invalid_source, "$.sources", "supplied source bank must match every declared ordered source");
    }
    std::size_t bytes{};
    for (std::size_t i = 0U; i < sources.size(); ++i) {
        const auto& image = sources[i];
        const auto& declared = score.sources[i];
        const auto path = "$.sources[" + std::to_string(i) + "]";
        if (const auto invalid = validate_canonical_image(image)) return error(ScoreErrorCode::invalid_source, path, invalid->message);
        if (image.width != declared.width || image.height != declared.height ||
            image.width != sources.front().width || image.height != sources.front().height) {
            return error(ScoreErrorCode::invalid_source, path, "normalized source dimensions do not match the score canvas");
        }
        if (image.bytes.size() > kMaximumScoreSourceBytes - bytes) {
            return error(ScoreErrorCode::resource_limit, "$.sources", "normalized score source bank exceeds 256 MiB");
        }
        bytes += image.bytes.size();
    }
    // Validate dimensions/count/bytes for the entire bank before hashing any.
    for (std::size_t i = 0U; i < sources.size(); ++i) {
        if (source_identity_hex(sources[i]) != score.sources[i].identity) {
            return error(ScoreErrorCode::invalid_source, "$.sources[" + std::to_string(i) + "].identity",
                "normalized source identity mismatch; changed or reordered sources are not accepted");
        }
    }
    return std::nullopt;
}

std::string serialize_canonical_score(const Score& score) {
    std::string out = "{\"format\":\"faultmine-score\",\"schema_version\":" + std::to_string(score.schema_version);
    out += ",\"policy_version\":" + std::to_string(score.policy_version);
    out += ",\"engine_contract_version\":" + std::to_string(score.engine_contract_version);
    out += ",\"frame_count\":" + std::to_string(score.frame_count) + ",\"sources\":[";
    for (std::size_t i = 0U; i < score.sources.size(); ++i) {
        if (i != 0U) out += ',';
        const auto& source = score.sources[i];
        out += "{\"identity\":\"" + json::escape_string(source.identity) + "\",\"width\":" + std::to_string(source.width);
        out += ",\"height\":" + std::to_string(source.height) + '}';
    }
    out += "],\"keyframes\":[";
    for (std::size_t i = 0U; i < score.keyframes.size(); ++i) {
        if (i != 0U) out += ',';
        const auto& key = score.keyframes[i];
        auto genome = serialize_canonical_genome(key.genome);
        const auto identity = sha256_hex(genome);
        if (!genome.empty() && genome.back() == '\n') genome.pop_back();
        out += "{\"frame\":" + std::to_string(key.frame) + ",\"transition\":\"" + std::string{transition_name(key.transition)};
        out += "\",\"genome_identity\":\"" + identity + "\",\"genome\":" + genome + '}';
    }
    out += "],\"locks\":{\"operators\":";
    append_ids(out, score.locks.operators);
    out += ",\"parameters\":[";
    bool first_lock = true;
    for (const auto& lock : sorted_parameter_locks(score.locks.parameters)) {
        if (!first_lock) out += ',';
        first_lock = false;
        out += "{\"instance_id\":\"" + lock.instance_id.to_string() + "\",\"parameter\":\"";
        out += json::escape_string(lock.parameter) + "\"}";
    }
    out += "]},\"source_cues\":[";
    for (std::size_t i = 0U; i < score.source_cues.size(); ++i) {
        if (i != 0U) out += ',';
        const auto& cue = score.source_cues[i];
        out += "{\"frame\":" + std::to_string(cue.frame) + ",\"source_indices\":[";
        for (std::size_t j = 0U; j < cue.source_indices.size(); ++j) {
            if (j != 0U) out += ',';
            out += std::to_string(cue.source_indices[j]);
        }
        out += "],\"frames_per_source\":" + std::to_string(cue.frames_per_source);
        out += ",\"mode\":\"" + std::string{source_mode_name(cue.mode)} + "\",\"reset_history\":";
        out += cue.reset_history ? "true}" : "false}";
    }
    out += "],\"reset_cues\":[";
    for (std::size_t i = 0U; i < score.reset_cues.size(); ++i) {
        if (i != 0U) out += ',';
        out += "{\"frame\":" + std::to_string(score.reset_cues[i].frame) + ",\"operators\":";
        append_ids(out, score.reset_cues[i].operators);
        out += '}';
    }
    out += "]}\n";
    return out;
}

std::string score_identity_hex(const Score& score) {
    return sha256_hex("FAULTMINE-SCORE-v1\n" + serialize_canonical_score(score));
}

ScoreFramePlanResult evaluate_score_frame(const Score& score, const OperatorRegistry& registry,
    const std::uint64_t frame_index) {
    if (const auto invalid = validate_score(score, registry)) return {std::nullopt, invalid};
    if (frame_index >= score.frame_count) {
        return {std::nullopt, error(ScoreErrorCode::invalid_frame, "$.frame", "requested frame lies outside score duration", frame_index)};
    }
    return evaluate_validated_score(score, registry, frame_index);
}

namespace {

const json::Value& member(const json::Value& object, const std::string_view key) {
    // Every call follows exact-object-field validation below.
    return std::find_if(object.object.begin(), object.object.end(),
        [key](const auto& item) { return item.first == key; })->second;
}

std::string encode_json(const json::Value& value) {
    switch (value.type) {
        case json::ValueType::null_value: return "null";
        case json::ValueType::boolean: return value.boolean ? "true" : "false";
        case json::ValueType::number: return value.text;
        case json::ValueType::string: return '"' + json::escape_string(value.text) + '"';
        case json::ValueType::array: {
            std::string out{"["};
            for (std::size_t i = 0U; i < value.array.size(); ++i) {
                if (i != 0U) out += ',';
                out += encode_json(value.array[i]);
            }
            return out + ']';
        }
        case json::ValueType::object: {
            std::string out{"{"};
            for (std::size_t i = 0U; i < value.object.size(); ++i) {
                if (i != 0U) out += ',';
                out += '"' + json::escape_string(value.object[i].first) + "\":";
                out += encode_json(value.object[i].second);
            }
            return out + '}';
        }
    }
    return {};
}

class ScoreJsonReader {
public:
    std::optional<ScoreError> problem;

    bool fail(std::string path, std::string message) {
        if (!problem) problem = error(ScoreErrorCode::invalid_score, std::move(path), std::move(message));
        return false;
    }
    bool fields(const json::Value& value, const std::initializer_list<std::string_view> keys,
        const std::string& path) {
        if (value.type != json::ValueType::object) return fail(path, "expected an object");
        for (const auto& item : value.object) {
            if (std::find(keys.begin(), keys.end(), item.first) == keys.end()) return fail(path + '.' + item.first, "unexpected field");
        }
        for (const auto key : keys) {
            if (std::none_of(value.object.begin(), value.object.end(),
                [key](const auto& item) { return item.first == key; })) return fail(path + '.' + std::string{key}, "required field is missing");
        }
        return true;
    }
    bool array(const json::Value& value, const std::size_t limit, const std::string& path) {
        if (value.type != json::ValueType::array) return fail(path, "expected an array");
        if (value.array.size() > limit) return fail(path, "array exceeds the score resource ceiling");
        return true;
    }
    bool text(const json::Value& value, std::string& out, const std::string& path) {
        if (value.type != json::ValueType::string) return fail(path, "expected a string");
        out = value.text;
        return true;
    }
    bool u64(const json::Value& value, std::uint64_t& out, const std::string& path) {
        if (value.type != json::ValueType::number || value.text.empty() || value.text.front() == '-') return fail(path, "expected an unsigned decimal integer");
        const auto parsed = std::from_chars(value.text.data(), value.text.data() + value.text.size(), out, 10);
        if (parsed.ec != std::errc{} || parsed.ptr != value.text.data() + value.text.size()) return fail(path, "invalid or overflowing unsigned decimal integer");
        return true;
    }
    bool u32(const json::Value& value, std::uint32_t& out, const std::string& path) {
        std::uint64_t wide{};
        if (!u64(value, wide, path)) return false;
        if (wide > std::numeric_limits<std::uint32_t>::max()) return fail(path, "integer exceeds uint32 range");
        out = static_cast<std::uint32_t>(wide);
        return true;
    }
    bool boolean(const json::Value& value, bool& out, const std::string& path) {
        if (value.type != json::ValueType::boolean) return fail(path, "expected a boolean");
        out = value.boolean;
        return true;
    }
    bool id(const json::Value& value, InstanceId& out, const std::string& path) {
        if (value.type != json::ValueType::string) return fail(path, "expected an instance ID string");
        const auto parsed = InstanceId::parse(value.text);
        if (!parsed || parsed->to_string() != value.text) return fail(path, "expected a canonical lowercase 128-bit instance ID");
        out = *parsed;
        return true;
    }
    bool ids(const json::Value& value, std::vector<InstanceId>& out, const std::string& path) {
        if (!array(value, kMaximumGenomeOperators, path)) return false;
        for (std::size_t i = 0U; i < value.array.size(); ++i) {
            InstanceId parsed;
            if (!id(value.array[i], parsed, path + '[' + std::to_string(i) + ']')) return false;
            out.push_back(parsed);
        }
        return true;
    }
};

}  // namespace

ScoreParseResult parse_score(const std::string_view text, const OperatorRegistry& registry) {
    if (text.size() > kMaximumScoreJsonBytes) return {std::nullopt, error(ScoreErrorCode::resource_limit, "$", "score JSON exceeds 8 MiB")};
    const auto parsed = json::parse(text);
    if (!parsed.value) {
        return {std::nullopt, error(ScoreErrorCode::invalid_score, "$",
            "score JSON at byte " + std::to_string(parsed.error->offset) + ": " + parsed.error->message)};
    }
    ScoreJsonReader read;
    const auto& root = *parsed.value;
    if (!read.fields(root, {"format", "schema_version", "policy_version", "engine_contract_version", "frame_count",
        "sources", "keyframes", "locks", "source_cues", "reset_cues"}, "$")) return {std::nullopt, read.problem};
    Score score;
    std::string format;
    if (!read.text(member(root, "format"), format, "$.format") ||
        !read.u32(member(root, "schema_version"), score.schema_version, "$.schema_version") ||
        !read.u32(member(root, "policy_version"), score.policy_version, "$.policy_version") ||
        !read.u32(member(root, "engine_contract_version"), score.engine_contract_version, "$.engine_contract_version") ||
        !read.u64(member(root, "frame_count"), score.frame_count, "$.frame_count")) return {std::nullopt, read.problem};
    if (format != "faultmine-score") return {std::nullopt, error(ScoreErrorCode::invalid_score, "$.format", "expected faultmine-score format")};
    const auto& sources = member(root, "sources");
    if (!read.array(sources, kMaximumScoreSources, "$.sources")) return {std::nullopt, read.problem};
    for (std::size_t i = 0U; i < sources.array.size(); ++i) {
        const auto& value = sources.array[i];
        const auto path = "$.sources[" + std::to_string(i) + ']';
        ScoreSource source;
        if (!read.fields(value, {"identity", "width", "height"}, path) ||
            !read.text(member(value, "identity"), source.identity, path + ".identity") ||
            !read.u32(member(value, "width"), source.width, path + ".width") ||
            !read.u32(member(value, "height"), source.height, path + ".height")) return {std::nullopt, read.problem};
        score.sources.push_back(std::move(source));
    }
    const auto& keyframes = member(root, "keyframes");
    if (!read.array(keyframes, kMaximumScoreKeyframes, "$.keyframes")) return {std::nullopt, read.problem};
    for (std::size_t i = 0U; i < keyframes.array.size(); ++i) {
        const auto& value = keyframes.array[i];
        const auto path = "$.keyframes[" + std::to_string(i) + ']';
        ScoreKeyframe key;
        std::string transition, identity;
        if (!read.fields(value, {"frame", "transition", "genome_identity", "genome"}, path) ||
            !read.u64(member(value, "frame"), key.frame, path + ".frame") ||
            !read.text(member(value, "transition"), transition, path + ".transition") ||
            !read.text(member(value, "genome_identity"), identity, path + ".genome_identity")) return {std::nullopt, read.problem};
        if (transition == "morph") key.transition = ScoreTransition::morph;
        else if (transition == "hold") key.transition = ScoreTransition::hold;
        else return {std::nullopt, error(ScoreErrorCode::invalid_score, path + ".transition", "transition must be morph or hold")};
        auto genome = parse_genome(encode_json(member(value, "genome")), registry);
        if (!genome.ok()) return {std::nullopt, error(ScoreErrorCode::invalid_score, path + ".genome" + genome.error->path.substr(1U), genome.error->message)};
        if (!valid_identity(identity) || genome_identity_hex(*genome.genome) != identity) {
            return {std::nullopt, error(ScoreErrorCode::invalid_score, path + ".genome_identity", "embedded keyframe genome identity mismatch")};
        }
        key.genome = std::move(*genome.genome);
        score.keyframes.push_back(std::move(key));
    }
    const auto& locks = member(root, "locks");
    if (!read.fields(locks, {"operators", "parameters"}, "$.locks") ||
        !read.ids(member(locks, "operators"), score.locks.operators, "$.locks.operators")) return {std::nullopt, read.problem};
    const auto& parameter_locks = member(locks, "parameters");
    if (!read.array(parameter_locks, 4096U, "$.locks.parameters")) return {std::nullopt, read.problem};
    for (std::size_t i = 0U; i < parameter_locks.array.size(); ++i) {
        const auto& value = parameter_locks.array[i];
        const auto path = "$.locks.parameters[" + std::to_string(i) + ']';
        MutationParameterLock lock;
        if (!read.fields(value, {"instance_id", "parameter"}, path) ||
            !read.id(member(value, "instance_id"), lock.instance_id, path + ".instance_id") ||
            !read.text(member(value, "parameter"), lock.parameter, path + ".parameter")) return {std::nullopt, read.problem};
        score.locks.parameters.push_back(std::move(lock));
    }
    const auto& source_cues = member(root, "source_cues");
    if (!read.array(source_cues, kMaximumScoreCues, "$.source_cues")) return {std::nullopt, read.problem};
    score.source_cues.clear();
    for (std::size_t i = 0U; i < source_cues.array.size(); ++i) {
        const auto& value = source_cues.array[i];
        const auto path = "$.source_cues[" + std::to_string(i) + ']';
        ScoreSourceCue cue;
        std::string mode;
        if (!read.fields(value, {"frame", "source_indices", "frames_per_source", "mode", "reset_history"}, path) ||
            !read.u64(member(value, "frame"), cue.frame, path + ".frame") ||
            !read.u32(member(value, "frames_per_source"), cue.frames_per_source, path + ".frames_per_source") ||
            !read.text(member(value, "mode"), mode, path + ".mode") ||
            !read.boolean(member(value, "reset_history"), cue.reset_history, path + ".reset_history")) return {std::nullopt, read.problem};
        if (mode == "hold") cue.mode = ScoreSourceMode::hold;
        else if (mode == "loop") cue.mode = ScoreSourceMode::loop;
        else if (mode == "ping-pong") cue.mode = ScoreSourceMode::ping_pong;
        else return {std::nullopt, error(ScoreErrorCode::invalid_score, path + ".mode", "source mode must be hold, loop or ping-pong")};
        const auto& indices = member(value, "source_indices");
        if (!read.array(indices, kMaximumScoreSources, path + ".source_indices")) return {std::nullopt, read.problem};
        cue.source_indices.clear();
        for (std::size_t j = 0U; j < indices.array.size(); ++j) {
            std::uint32_t index{};
            if (!read.u32(indices.array[j], index, path + ".source_indices[" + std::to_string(j) + ']')) return {std::nullopt, read.problem};
            cue.source_indices.push_back(index);
        }
        score.source_cues.push_back(std::move(cue));
    }
    const auto& resets = member(root, "reset_cues");
    if (!read.array(resets, kMaximumScoreCues, "$.reset_cues")) return {std::nullopt, read.problem};
    for (std::size_t i = 0U; i < resets.array.size(); ++i) {
        const auto& value = resets.array[i];
        const auto path = "$.reset_cues[" + std::to_string(i) + ']';
        ScoreResetCue cue;
        if (!read.fields(value, {"frame", "operators"}, path) ||
            !read.u64(member(value, "frame"), cue.frame, path + ".frame") ||
            !read.ids(member(value, "operators"), cue.operators, path + ".operators")) return {std::nullopt, read.problem};
        score.reset_cues.push_back(std::move(cue));
    }
    if (const auto invalid = validate_score(score, registry)) return {std::nullopt, invalid};
    return {std::move(score), std::nullopt};
}

namespace {

ScoreError execution_error(const std::uint64_t frame, const std::size_t index,
    const OperatorInstance& instance, std::string message,
    const PipelineErrorCode code = PipelineErrorCode::execution_failed) {
    auto result = error(ScoreErrorCode::execution_failed,
        "$.frames[" + std::to_string(frame) + "].operators[" + std::to_string(index) + ']'
        , message, frame);
    result.pipeline_error = PipelineError{code, index, instance.type_id, std::move(message)};
    return result;
}

std::optional<ScoreError> estimate_history(const ImageBuffer& source, const OperatorInstance& instance,
    const FaultRegistry& registry, const std::uint64_t frame, const std::size_t index, std::size_t& bytes) {
    bytes = 0U;
    if (!instance.enabled) return std::nullopt;
    const auto temporal = registry.find_temporal_executor(instance.type_id);
    if (temporal == nullptr) {
        if (registry.find_executor(instance.type_id) == nullptr) {
            return execution_error(frame, index, instance, "validated score operator has no registered executor", PipelineErrorCode::unknown_executor);
        }
        return std::nullopt;
    }
    const auto estimator = registry.find_history_estimator(instance.type_id);
    if (estimator != nullptr) {
        if (const auto invalid = estimator(source, instance, bytes)) {
            return execution_error(frame, index, instance, *invalid, PipelineErrorCode::invalid_parameter);
        }
    } else {
        // Legacy temporal faults retain at most one previous operator output.
        // Reserving one also for signal-only faults is conservative and stable.
        bytes = source.bytes.size();
    }
    if (bytes > kMaximumOperatorHistoryBytes || bytes % source.bytes.size() != 0U ||
        bytes / source.bytes.size() > kMaximumTemporalHistoryFrames) {
        return error(ScoreErrorCode::resource_limit,
            "$.frames[" + std::to_string(frame) + "].operators[" + std::to_string(index) + ']'
            , "score operator history estimate exceeds 8 frames or 64 MiB, or is not a whole-frame allocation", frame);
    }
    return std::nullopt;
}

std::optional<ScoreError> preflight_replay(const Score& score, const std::span<const ImageBuffer> sources,
    const FaultRegistry& registry, const std::uint64_t end,
    std::vector<ScoreFramePlan>* prepared_plans = nullptr,
    PipelineMemoryEstimate* memory_estimate = nullptr) {
    std::size_t maximum_genome_bytes{};
    for (const auto& key : score.keyframes) {
        maximum_genome_bytes = std::max(maximum_genome_bytes, serialize_canonical_genome(key.genome).size());
    }
    if (maximum_genome_bytes > kMaximumScoreGenomeByteVisits / end) {
        return error(ScoreErrorCode::resource_limit, "$.keyframes",
            "score replay exceeds 128 MiB of genome-byte visits; reduce requested frames or keyframe genome size");
    }
    if (prepared_plans != nullptr) {
        std::size_t parameters_per_frame{};
        for (const auto& instance : score.keyframes.front().genome.operators) parameters_per_frame += instance.parameters.size();
        if (score.keyframes.front().genome.operators.size() > kMaximumScoreCursorPlanOperators / end ||
            parameters_per_frame > kMaximumScoreCursorPlanParameters / end) {
            return error(ScoreErrorCode::resource_limit, "$.keyframes",
                "cursor plans exceed 65536 total operator instances or 262144 parameter values; use reference replay or shorten the score");
        }
        prepared_plans->reserve(static_cast<std::size_t>(end));
    }
    std::size_t prepared_bytes{};
    std::uint64_t total_work{};
    const auto pixels = static_cast<std::uint64_t>(sources.front().bytes.size() / 4U);
    std::vector<std::size_t> maximum_history(score.keyframes.front().genome.operators.size());
    std::vector<std::size_t> maximum_private_fields(maximum_history.size());
    std::size_t total_history{};
    std::size_t maximum_workspace{};
    PipelineMemoryEstimate memory;
    for (const auto& source : sources) memory.source_bytes += source.bytes.size();
    for (std::uint64_t frame = 0U; frame < end; ++frame) {
        auto evaluated = evaluate_validated_score(score, registry.schema_registry(), frame);
        if (!evaluated.ok()) return evaluated.error;
        const auto& plan = *evaluated.plan;
        std::uint64_t enabled_count{};
        for (std::size_t index = 0U; index < plan.genome.operators.size(); ++index) {
            const auto& instance = plan.genome.operators[index];
            if (instance.enabled) ++enabled_count;
            std::size_t required{};
            if (const auto invalid = estimate_history(sources[plan.source_index], instance, registry, frame, index, required)) return invalid;
            if (required > maximum_history[index]) {
                const auto additional = required - maximum_history[index];
                if (additional > kMaximumPipelineHistoryBytes - total_history) {
                    return error(ScoreErrorCode::resource_limit, "$.keyframes",
                        "sum of each score operator's peak history exceeds 256 MiB; reduce source size or history depths", frame);
                }
                total_history += additional;
                maximum_history[index] = required;
            }
            if (instance.enabled) {
                OperatorWorkspaceEstimate workspace;
                if (const auto invalid = estimate_operator_workspace(sources[plan.source_index], instance, registry, workspace)) return execution_error(frame, index, instance, *invalid, PipelineErrorCode::invalid_parameter);
                if (workspace.private_field_bytes > required || (workspace.private_field_bytes != 0U && workspace.private_field_bytes != sources[plan.source_index].bytes.size())) return execution_error(frame, index, instance, "private-field estimate must be one retained canvas-sized image");
                if (workspace.transition_bytes > std::numeric_limits<std::size_t>::max() - workspace.scratch_bytes) return execution_error(frame, index, instance, "operator workspace estimate overflow");
                maximum_workspace = std::max(maximum_workspace, workspace.scratch_bytes + workspace.transition_bytes);
                maximum_private_fields[index] = std::max(maximum_private_fields[index], workspace.private_field_bytes);
                memory.strict_peak_limit = memory.strict_peak_limit || registry.find_workspace_estimator(instance.type_id) != nullptr;
            }
        }
        const auto work_units = std::max(std::uint64_t{1U}, enabled_count);
        if (pixels > (kMaximumRenaissancePixelOperatorVisits - total_work) / work_units) {
            return error(ScoreErrorCode::resource_limit, "$.frame_count",
                "score replay exceeds 512 Mi pixel-operator visits; reduce requested frames, source size or enabled operators", frame);
        }
        total_work += pixels * work_units;
        if (prepared_plans != nullptr) {
            const auto plan_bytes = serialize_canonical_genome(plan.genome).size();
            if (plan_bytes > kMaximumScoreCursorPlanBytes - prepared_bytes) {
                return error(ScoreErrorCode::resource_limit, "$.keyframes",
                    "cursor's evaluated genome plans exceed 16 MiB; use reference replay or shorten the score", frame);
            }
            prepared_bytes += plan_bytes;
            prepared_plans->push_back(std::move(*evaluated.plan));
        }
    }
    memory.retained_history_bytes = total_history;
    for (const auto bytes : maximum_private_fields) memory.private_field_bytes += bytes;
    const auto image_buffers = sources.front().bytes.size() * (prepared_plans == nullptr ? 2U : 4U);
    // Cursor: old cached output + one seek-result snapshot may coexist with
    // the next current/output pair. Extra caller-owned snapshots are external.
    const auto fixed_bytes = memory.source_bytes + memory.retained_history_bytes + image_buffers;
    if (maximum_workspace > std::numeric_limits<std::size_t>::max() - fixed_bytes) return error(ScoreErrorCode::resource_limit, "$.keyframes", "score peak pixel-memory estimate overflow");
    memory.working_bytes = image_buffers + maximum_workspace;
    memory.peak_bytes = fixed_bytes + maximum_workspace;
    if (memory_estimate != nullptr) *memory_estimate = memory;
    if (memory.strict_peak_limit && memory.peak_bytes > kMaximumTemporalWorkingSetBytes) return error(ScoreErrorCode::resource_limit, "$.keyframes", "temporal-corruption score peak pixel buffers exceed 512 MiB, including source bank, retained state, working buffers and cursor images");
    return std::nullopt;
}

std::optional<std::string> valid_score_output(const ImageBuffer& image, const ImageBuffer& source) {
    if (const auto invalid = validate_canonical_image(image)) return invalid->message;
    if (image.width != source.width || image.height != source.height || image.format != source.format) {
        return "score operator must preserve the canonical canvas dimensions and format";
    }
    return std::nullopt;
}

std::optional<std::string> valid_score_state(const OperatorTemporalState& state,
    const ImageBuffer& source, const std::size_t declared_bytes) {
    const auto frames = state.history.size() + (state.previous_output ? 1U : 0U) + (state.private_field ? 1U : 0U);
    if (state.history.size() > kMaximumTemporalHistoryFrames || frames > kMaximumTemporalHistoryFrames ||
        frames > declared_bytes / source.bytes.size()) {
        return "score operator returned more temporal state than its preflight declaration";
    }
    if (state.previous_output) {
        if (const auto invalid = valid_score_output(*state.previous_output, source)) return invalid;
    }
    if (state.private_field) {
        if (const auto invalid = valid_score_output(*state.private_field, source)) return invalid;
    }
    for (const auto& retained : state.history) {
        if (!retained) return "score operator retained a null history frame";
        if (const auto invalid = valid_score_output(*retained, source)) return invalid;
    }
    return std::nullopt;
}

std::string receipt_binding(const ScoreFrameReceipt& receipt) {
    std::string out = "{\"format\":\"faultmine-score-frame\",\"policy_version\":" + std::to_string(receipt.policy_version);
    out += ",\"score_identity\":\"" + json::escape_string(receipt.score_identity) + '"';
    out += ",\"frame_index\":" + std::to_string(receipt.frame_index);
    out += ",\"source_index\":" + std::to_string(receipt.source_index);
    out += ",\"source_cue_frame\":" + std::to_string(receipt.source_cue_frame);
    out += ",\"source_identity\":\"" + json::escape_string(receipt.source_identity) + '"';
    out += ",\"genome_identity\":\"" + json::escape_string(receipt.genome_identity) + '"';
    out += ",\"output_identity\":\"" + json::escape_string(receipt.output_identity) + '"';
    return out;
}

ScoreFrameReceipt make_receipt(const Score& score, const std::string& identity,
    const ScoreFramePlan& plan, const ImageBuffer& output, const std::string* prepared_genome_identity = nullptr) {
    ScoreFrameReceipt receipt;
    receipt.score_identity = identity;
    receipt.frame_index = plan.frame_index;
    receipt.source_index = plan.source_index;
    receipt.source_cue_frame = plan.source_cue_frame;
    receipt.source_identity = score.sources[plan.source_index].identity;
    receipt.genome_identity = prepared_genome_identity == nullptr ? genome_identity_hex(plan.genome) : *prepared_genome_identity;
    receipt.output_identity = source_identity_hex(output);
    receipt.frame_identity = sha256_hex("FAULTMINE-SCORE-FRAME-v1\n" + receipt_binding(receipt) + "}\n");
    return receipt;
}

using ScoreStates = std::vector<std::optional<OperatorTemporalState>>;
struct ScoreTickResult {
    std::optional<ImageBuffer> image;
    std::optional<ScoreError> error;
};

ScoreTickResult render_score_tick(const ScoreFramePlan& plan, const ImageBuffer& source,
    const FaultRegistry& registry, ScoreStates& states) {
    const auto frame = plan.frame_index;
    if (plan.reset_all_history) {
        for (auto& state : states) state.reset();
    } else {
        for (std::size_t index = 0U; index < states.size(); ++index) {
            const auto id = plan.genome.operators[index].instance_id;
            if (std::find(plan.reset_operators.begin(), plan.reset_operators.end(), id) != plan.reset_operators.end()) states[index].reset();
        }
    }
    ImageBuffer current = source;
    for (std::size_t index = 0U; index < plan.genome.operators.size(); ++index) {
        const auto& instance = plan.genome.operators[index];
        if (!instance.enabled) {
            states[index].reset();
            continue;
        }
        ImageBuffer output;
        if (const auto temporal = registry.find_temporal_executor(instance.type_id); temporal != nullptr) {
            std::size_t declared_bytes{};
            if (const auto invalid = estimate_history(source, instance, registry, frame, index, declared_bytes)) return {std::nullopt, invalid};
            const auto capacity = declared_bytes / source.bytes.size();
            if (capacity == 0U) {
                states[index].reset();
            } else if (states[index]) {
                auto& retained = states[index]->history;
                const auto fixed_slots = (states[index]->previous_output ? 1U : 0U) + (states[index]->private_field ? 1U : 0U);
                if (fixed_slots > capacity) states[index].reset();
                else {
                    const auto capacity_for_history = capacity - fixed_slots;
                    if (retained.size() > capacity_for_history) retained.resize(capacity_for_history);
                }
            }
            OperatorTemporalState next_state;
            const auto* previous = states[index] ? &*states[index] : nullptr;
            if (const auto invalid = temporal(current, output, instance, plan.genome.root_seed, frame, previous, next_state)) {
                return {std::nullopt, execution_error(frame, index, instance, *invalid, PipelineErrorCode::invalid_parameter)};
            }
            if (const auto invalid = valid_score_output(output, source)) return {std::nullopt, execution_error(frame, index, instance, *invalid)};
            if (const auto invalid = valid_score_state(next_state, source, declared_bytes)) return {std::nullopt, execution_error(frame, index, instance, *invalid)};
            if (next_state.private_field) {
                if (registry.find_workspace_estimator(instance.type_id) == nullptr) return {std::nullopt, execution_error(frame, index, instance, "temporal private field requires an explicit workspace estimator")};
                OperatorWorkspaceEstimate workspace;
                if (const auto invalid = estimate_operator_workspace(source, instance, registry, workspace)) return {std::nullopt, execution_error(frame, index, instance, *invalid)};
                if (workspace.private_field_bytes != source.bytes.size()) return {std::nullopt, execution_error(frame, index, instance, "temporal private field exceeds its declared private-state allocation")};
            }
            states[index] = std::move(next_state);
        } else {
            const auto executor = registry.find_executor(instance.type_id);
            if (executor == nullptr) {
                return {std::nullopt, execution_error(frame, index, instance, "validated score operator has no registered executor", PipelineErrorCode::unknown_executor)};
            }
            if (const auto invalid = executor(current, output, instance, plan.genome.root_seed)) {
                return {std::nullopt, execution_error(frame, index, instance, *invalid, PipelineErrorCode::invalid_parameter)};
            }
            if (const auto invalid = valid_score_output(output, source)) return {std::nullopt, execution_error(frame, index, instance, *invalid)};
        }
        current = std::move(output);
    }
    return {std::move(current), std::nullopt};
}

}  // namespace

std::string serialize_score_frame_receipt(const ScoreFrameReceipt& receipt) {
    return receipt_binding(receipt) + ",\"frame_identity\":\"" + json::escape_string(receipt.frame_identity) + "\"}\n";
}

ScoreSequenceResult render_score_sequence(const Score& score, const std::span<const ImageBuffer> sources,
    const FaultRegistry& registry, const std::uint64_t frame_begin, const std::uint64_t frame_end_exclusive,
    const std::function<bool(const ScoreFrameReceipt&, const ImageBuffer&)>& on_frame) {
    ScoreSequenceResult result;
    if (!on_frame || frame_begin >= frame_end_exclusive || frame_end_exclusive > score.frame_count ||
        frame_end_exclusive > kMaximumRenaissanceReplayTicks) {
        result.error = error(ScoreErrorCode::invalid_frame, "$.frame_range",
            "score sequence requires a callback and 0 <= begin < end <= score duration <= 4096");
        return result;
    }
    if (const auto invalid = validate_score(score, registry.schema_registry())) { result.error = invalid; return result; }
    if (const auto invalid = validate_score_sources(score, sources)) { result.error = invalid; return result; }
    if (const auto invalid = preflight_replay(score, sources, registry, frame_end_exclusive)) { result.error = invalid; return result; }
    const auto identity = score_identity_hex(score);
    ScoreStates states(score.keyframes.front().genome.operators.size());
    for (std::uint64_t frame = 0U; frame < frame_end_exclusive; ++frame) {
        auto evaluated = evaluate_validated_score(score, registry.schema_registry(), frame);
        if (!evaluated.ok()) { result.error = evaluated.error; return result; }
        const auto& plan = *evaluated.plan;
        auto tick = render_score_tick(plan, sources[plan.source_index], registry, states);
        if (tick.error) { result.error = tick.error; return result; }
        if (frame >= frame_begin) {
            const auto receipt = make_receipt(score, identity, plan, *tick.image);
            ++result.delivered_frames;
            if (!on_frame(receipt, *tick.image)) { result.cancelled = true; return result; }
        }
    }
    return result;
}

ScoreRenderResult render_score_at_frame(const Score& score, const std::span<const ImageBuffer> sources,
    const FaultRegistry& registry, const std::uint64_t frame_index) {
    ScoreRenderResult result;
    if (frame_index >= score.frame_count || frame_index >= kMaximumRenaissanceReplayTicks) {
        result.error = error(ScoreErrorCode::invalid_frame, "$.frame", "requested frame lies outside score duration", frame_index);
        return result;
    }
    const auto sequence = render_score_sequence(score, sources, registry, frame_index, frame_index + 1U,
        [&result](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            result.image = image;
            result.receipt = receipt;
            return true;
        });
    result.error = sequence.error;
    return result;
}

struct ScoreCursor::Impl {
    Score definition;
    std::vector<ImageBuffer> source_bank;
    FaultRegistry registry;
    std::string score_identity;
    std::vector<ScoreFramePlan> plans;
    std::vector<std::string> genome_identities;
    ScoreStates states;
    std::optional<std::uint64_t> frame;
    std::optional<ImageBuffer> output;
    std::optional<ScoreFrameReceipt> receipt;
    ScoreCursorStats statistics;
    PipelineMemoryEstimate memory;
    bool active{};

    void restart_history() noexcept {
        for (auto& state : states) state.reset();
        frame.reset(); output.reset(); receipt.reset();
        if (statistics.history_restarts != std::numeric_limits<std::uint64_t>::max()) ++statistics.history_restarts;
    }
};

ScoreCursor::ScoreCursor(std::unique_ptr<Impl> implementation) : impl_(std::move(implementation)) {}
ScoreCursor::~ScoreCursor() = default;
const Score& ScoreCursor::score() const noexcept { return impl_->definition; }
std::span<const ImageBuffer> ScoreCursor::sources() const noexcept { return impl_->source_bank; }
std::string_view ScoreCursor::identity() const noexcept { return impl_->score_identity; }
const ScoreFramePlan* ScoreCursor::frame_plan(const std::uint64_t frame_index) const noexcept {
    return frame_index < impl_->plans.size() ? &impl_->plans[static_cast<std::size_t>(frame_index)] : nullptr;
}
std::optional<std::uint64_t> ScoreCursor::current_frame() const noexcept { return impl_->frame; }
ScoreCursorStats ScoreCursor::stats() const noexcept { return impl_->statistics; }
PipelineMemoryEstimate ScoreCursor::memory_estimate() const noexcept { return impl_->memory; }
void ScoreCursor::reset() {
    if (impl_->active) throw std::logic_error("cannot reset an active score cursor from its callback");
    impl_->restart_history();
}

ScoreSequenceResult ScoreCursor::render_sequence(const std::uint64_t frame_begin,
    const std::uint64_t frame_end_exclusive,
    const std::function<bool(const ScoreFrameReceipt&, const ImageBuffer&)>& on_frame) {
    ScoreSequenceResult result;
    if (impl_->active) {
        result.error = error(ScoreErrorCode::execution_failed, "$", "score cursor rendering is not reentrant");
        return result;
    }
    if (!on_frame || frame_begin >= frame_end_exclusive || frame_end_exclusive > impl_->definition.frame_count) {
        result.error = error(ScoreErrorCode::invalid_frame, "$.frame_range",
            "cursor sequence requires a callback and 0 <= begin < end <= score duration");
        return result;
    }
    struct ActiveGuard {
        Impl& state;
        int exceptions{std::uncaught_exceptions()};
        explicit ActiveGuard(Impl& value) : state(value) { state.active = true; }
        ~ActiveGuard() {
            if (std::uncaught_exceptions() > exceptions) state.restart_history();
            state.active = false;
        }
        ActiveGuard(const ActiveGuard&) = delete;
        ActiveGuard& operator=(const ActiveGuard&) = delete;
    } guard{*impl_};
    if (impl_->frame && frame_begin < *impl_->frame) impl_->restart_history();
    if (impl_->frame && frame_begin == *impl_->frame) {
        ++result.delivered_frames;
        if (!on_frame(*impl_->receipt, *impl_->output)) { result.cancelled = true; return result; }
    }
    const auto first = impl_->frame ? *impl_->frame + 1U : 0U;
    for (std::uint64_t frame = first; frame < frame_end_exclusive; ++frame) {
        const auto& plan = impl_->plans[static_cast<std::size_t>(frame)];
        auto tick = render_score_tick(plan, impl_->source_bank[plan.source_index], impl_->registry, impl_->states);
        if (tick.error) {
            // An error may follow an earlier instance's state update in this
            // same tick. Discard the partial replay instead of permitting it
            // to contaminate a future seek or retry.
            impl_->restart_history();
            result.error = tick.error;
            return result;
        }
        if (impl_->statistics.executed_ticks != std::numeric_limits<std::uint64_t>::max()) ++impl_->statistics.executed_ticks;
        impl_->frame = frame;
        if (frame >= frame_begin) {
            impl_->output = std::move(*tick.image);
            impl_->receipt = make_receipt(impl_->definition, impl_->score_identity, plan, *impl_->output,
                &impl_->genome_identities[static_cast<std::size_t>(frame)]);
            ++result.delivered_frames;
            if (!on_frame(*impl_->receipt, *impl_->output)) { result.cancelled = true; return result; }
        }
    }
    return result;
}

ScoreRenderResult ScoreCursor::seek(const std::uint64_t frame_index) {
    ScoreRenderResult result;
    if (frame_index >= impl_->definition.frame_count) {
        result.error = error(ScoreErrorCode::invalid_frame, "$.frame", "requested cursor frame lies outside score duration", frame_index);
        return result;
    }
    const auto sequence = render_sequence(frame_index, frame_index + 1U,
        [&result](const ScoreFrameReceipt& receipt, const ImageBuffer& image) {
            result.image = image; result.receipt = receipt; return true;
        });
    result.error = sequence.error;
    return result;
}

ScoreRenderResult ScoreCursor::next() {
    return seek(impl_->frame ? *impl_->frame + 1U : 0U);
}

ScoreCursorCreateResult create_score_cursor(Score score, std::vector<ImageBuffer> sources, FaultRegistry registry) {
    if (const auto invalid = validate_score(score, registry.schema_registry())) return {nullptr, invalid};
    if (const auto invalid = validate_score_sources(score, sources)) return {nullptr, invalid};
    auto implementation = std::make_unique<ScoreCursor::Impl>();
    if (const auto invalid = preflight_replay(score, sources, registry, score.frame_count, &implementation->plans, &implementation->memory)) return {nullptr, invalid};
    implementation->score_identity = score_identity_hex(score);
    implementation->genome_identities.reserve(implementation->plans.size());
    for (const auto& plan : implementation->plans) implementation->genome_identities.push_back(genome_identity_hex(plan.genome));
    implementation->states.resize(score.keyframes.front().genome.operators.size());
    implementation->definition = std::move(score);
    implementation->source_bank = std::move(sources);
    implementation->registry = std::move(registry);
    return {std::unique_ptr<ScoreCursor>{new ScoreCursor{std::move(implementation)}}, std::nullopt};
}

}  // namespace faultmine::core
