#include "faultmine/fault_catalogue.hpp"
#include "faultmine/lineage.hpp"
#include "faultmine/project.hpp"
#include "faultmine/score_review.hpp"
#include "faultmine/temporal_analysis.hpp"
#include "tools/research_cli_common.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
using namespace faultmine::research;
using namespace faultmine::research::cli;
namespace fs = std::filesystem;
using U = std::uint64_t;
using Json = faultmine::core::json::Value;
using JsonType = faultmine::core::json::ValueType;
constexpr U kVisitLimit = 512ULL * 1024U * 1024U;
constexpr U kOutputLimit = 1024ULL * 1024U * 1024U;
constexpr U kMemoryLimit = 512ULL * 1024U * 1024U;
constexpr U kMetadataReserve = 16ULL * 1024U * 1024U;
volatile std::sig_atomic_t interrupted = 0;
void interrupt_handler(int) { interrupted = 1; }

struct Options {
    fs::path campaign, photo, out;
    U stop_after{512U};
    WriteMode mode{WriteMode::create};
};
Options options(const std::vector<fs::path>& arguments) {
    Options result;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto key = path_utf8(arguments[i]);
        if (key == "--help") {
            std::cout << "FAULTMINE-temporal-exhibition --campaign EDITION2 --photo CANONICAL.bmp --out DIRECTORY\n"
                      << "  [--resume | --verify] [--stop-after 1..512]\n"
                      << "Ten explicit manual studies, 1600 CPU frames, exact parent provenance.\n"
                      << "Parent score/source/trajectory bundles are required; parent exported frames are not.\n";
            return {};
        }
        if (!seen.insert(key).second) throw std::runtime_error("duplicate option: " + key);
        if (key == "--resume" || key == "--verify") {
            if (result.mode != WriteMode::create) throw std::runtime_error("choose resume or verify");
            result.mode = key == "--resume" ? WriteMode::resume : WriteMode::verify;
            continue;
        }
        if (++i == arguments.size()) throw std::runtime_error("missing value: " + key);
        if (key == "--campaign") result.campaign = filesystem_path(arguments[i]);
        else if (key == "--photo") result.photo = filesystem_path(arguments[i]);
        else if (key == "--out") result.out = filesystem_path(arguments[i]);
        else if (key == "--stop-after") result.stop_after = number(path_utf8(arguments[i]), 512U);
        else throw std::runtime_error("unknown option: " + key);
    }
    if (result.campaign.empty() || result.photo.empty() || result.out.empty() || result.stop_after == 0U)
        throw std::runtime_error("campaign, photo, out and positive stop-after are required");
    if (result.mode == WriteMode::verify && seen.contains("--stop-after"))
        throw std::runtime_error("verify always replays all 1600 frames");
    return result;
}

const Json& member(const Json& value, const std::string_view key) {
    if (value.type != JsonType::object) throw std::runtime_error("expected a JSON object");
    for (const auto& [name, child] : value.object) if (name == key) return child;
    throw std::runtime_error("missing JSON field: " + std::string{key});
}
void fields(const Json& value, const std::initializer_list<std::string_view> names) {
    if (value.type != JsonType::object || value.object.size() != names.size())
        throw std::runtime_error("unexpected JSON object fields");
    for (const auto name : names) (void)member(value, name);
}
std::string string_value(const Json& value) {
    if (value.type != JsonType::string) throw std::runtime_error("expected a JSON string");
    return value.text;
}
U unsigned_value(const Json& value, const U maximum) {
    if (value.type != JsonType::number) throw std::runtime_error("expected an unsigned JSON integer");
    return number(value.text, maximum);
}
Json document(const std::string& text) {
    auto parsed = faultmine::core::json::parse(text);
    if (!parsed.value) throw std::runtime_error("invalid or duplicate-field JSON");
    return std::move(*parsed.value);
}
void regular_file(const fs::path& path) {
    if (fs::symlink_status(path).type() != fs::file_type::regular)
        throw std::runtime_error("expected a regular, non-symlink file: " + path_utf8(path));
}
void safe_directory(const fs::path& path, const bool required) {
    const auto type = fs::symlink_status(path).type();
    if (type == fs::file_type::not_found && !required) return;
    if (type != fs::file_type::directory) throw std::runtime_error("expected a non-symlink directory: " + path_utf8(path));
}
void reject_symlinks(const fs::path& root) {
    safe_directory(root, true);
    std::size_t entries = 0U;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (++entries > 10000U) throw std::runtime_error("bundle exceeds 10000 filesystem entries");
        const auto type = entry.symlink_status().type();
        if (type != fs::file_type::regular && type != fs::file_type::directory)
            throw std::runtime_error("bundle contains a symlink or special file: " + path_utf8(entry.path()));
    }
}

struct Entry { const char* name; const char* parent; U frames; unsigned kind; };
constexpr std::array<Entry, 10U> catalogue{{
    {"01-vault-ignition-extended", "01-vault-ignition", 192U, 0U},
    {"02-vault-attrition-extended", "07-vault-attrition", 192U, 0U},
    {"03-terrace-relapse-extended", "09-terrace-relapse", 192U, 0U},
    {"04-city-excavation-extended", "18-city-excavation", 192U, 0U},
    {"05-photograph-ignition", "01-vault-ignition", 160U, 1U},
    {"06-photograph-attrition", "07-vault-attrition", 160U, 1U},
    {"07-photograph-reconstruction", "08-ramp-reconstruction", 160U, 1U},
    {"08-photograph-bitplane-morph", "15-spectral-bitplane-morph", 160U, 1U},
    {"09-terrace-raster-control", "09-terrace-relapse", 96U, 2U},
    {"10-vault-neutral-control", "07-vault-attrition", 96U, 2U}
}};
struct Parent {
    Score score;
    std::optional<ScoreTrajectoryDerivation> trajectory;
    std::optional<ManualScoreOrigin> origin;
    std::string expected_trajectory;
};
struct Work {
    std::string name, parent, operation;
    Score score;
    ManualScoreOrigin origin;
    PipelineMemoryEstimate memory;
    TemporalAnalysisMemory analysis_memory;
    U bank_bytes{}, contact_peak{}, export_peak{}, postprocess_peak{}, owned_peak{}, output_bound{}, visits{};
};
struct Campaign {
    std::string parent_plan, photo_identity, photo_file_identity;
    std::uint32_t width{}, height{};
    U source_pool_bytes{}, import_peak{}, maximum_owned{}, output_bound{}, visits{}, metadata_bytes{};
    std::map<std::string, ImageBuffer, std::less<>> pool;
    std::vector<Work> works;
};
std::vector<ImageBuffer> materialize(const Work& work, const Campaign& campaign) {
    std::vector<ImageBuffer> result;
    result.reserve(work.score.sources.size());
    for (const auto& source : work.score.sources) result.push_back(campaign.pool.at(source.identity));
    return result;
}
U frame_bytes(const ScoreSource& source) { return static_cast<U>(source.width) * source.height * 4U; }
void add_bounded(U& total, const U amount, const U limit, const char* reason) {
    if (total > limit || amount > limit - total) throw std::runtime_error(reason);
    total += amount;
}
std::string ordered_sources(const Score& score) {
    std::string result = "[";
    for (std::size_t i = 0; i < score.sources.size(); ++i) {
        if (i) result += ',';
        result += quote(score.sources[i].identity);
    }
    return result + ']';
}

Campaign prepare(const Options& o, const FaultRegistry& registry) {
    Campaign result;
    safe_directory(o.campaign, true);
    regular_file(o.campaign / "campaign.plan.json");
    result.parent_plan = read_file(o.campaign / "campaign.plan.json", 256U * 1024U);
    const auto plan = document(result.parent_plan);
    fields(plan, {"temporal_campaign_version", "edition", "source_contract_version", "macro_contract_version", "descriptor_version", "canonical_authority", "width", "height", "frames", "seed", "count", "works"});
    for (const auto key : {"temporal_campaign_version", "edition"})
        if (unsigned_value(member(plan, key), 2U) != 2U) throw std::runtime_error("exhibition requires edition2 parent plan");
    for (const auto key : {"source_contract_version", "macro_contract_version", "descriptor_version"})
        if (unsigned_value(member(plan, key), 1U) != 1U) throw std::runtime_error("unsupported parent contract");
    if (string_value(member(plan, "canonical_authority")) != "CPU") throw std::runtime_error("parent pixels must be CPU authored");
    result.width = static_cast<std::uint32_t>(unsigned_value(member(plan, "width"), 1024U));
    result.height = static_cast<std::uint32_t>(unsigned_value(member(plan, "height"), 1024U));
    const auto parent_frames = unsigned_value(member(plan, "frames"), 192U);
    if (result.width < 16U || result.height < 16U || parent_frames < 12U) throw std::runtime_error("parent canvas/duration below campaign contract");
    const auto& declared = member(plan, "works");
    if (declared.type != JsonType::array || unsigned_value(member(plan, "count"), 20U) != declared.array.size())
        throw std::runtime_error("parent work count mismatch");
    std::map<std::string, const Json*, std::less<>> declarations;
    for (const auto& item : declared.array) {
        fields(item, {"directory", "family", "macro", "score_identity", "ordered_source_identities", "trajectory_identity"});
        const auto name = string_value(member(item, "directory"));
        if (name.empty() || name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz-") != std::string::npos || !declarations.emplace(name, &item).second)
            throw std::runtime_error("unsafe or duplicate parent directory");
    }
    std::map<std::string, Parent, std::less<>> parents;
    std::map<std::string, ScoreSource, std::less<>> declared_sources;
    U largest_bank = 0U;
    for (const auto& entry : catalogue) if (!parents.contains(entry.parent)) {
        const auto found = declarations.find(entry.parent);
        if (found == declarations.end()) throw std::runtime_error("missing required parent: " + std::string{entry.parent});
        const auto path = o.campaign / entry.parent / "piece.fmscore";
        safe_directory(path.parent_path(), true); regular_file(path);
        const auto text = read_file(path, kMaximumScoreJsonBytes);
        auto parsed = parse_score(text, registry.schema_registry());
        if (!parsed.ok() || serialize_canonical_score(*parsed.score) != text) throw std::runtime_error("invalid or noncanonical parent score");
        if (score_identity_hex(*parsed.score) != string_value(member(*found->second, "score_identity")) || parsed.score->frame_count != parent_frames)
            throw std::runtime_error("parent score differs from immutable campaign plan");
        const auto& ids = member(*found->second, "ordered_source_identities");
        if (ids.type != JsonType::array || ids.array.size() != parsed.score->sources.size()) throw std::runtime_error("parent source list mismatch");
        U bank = 0U;
        for (std::size_t i = 0; i < ids.array.size(); ++i) {
            const auto& source = parsed.score->sources[i];
            if (string_value(ids.array[i]) != source.identity || source.width != result.width || source.height != result.height)
                throw std::runtime_error("parent source identity/canvas mismatch");
            declared_sources.emplace(source.identity, source); bank += frame_bytes(source);
        }
        largest_bank = std::max(largest_bank, bank);
        const auto& trajectory = member(*found->second, "trajectory_identity");
        if (trajectory.type != JsonType::null_value && trajectory.type != JsonType::string) throw std::runtime_error("invalid trajectory identity");
        Parent parent; parent.score = std::move(*parsed.score);
        parent.expected_trajectory = trajectory.type == JsonType::string ? trajectory.text : "";
        add_bounded(result.metadata_bytes, text.size(), kMetadataReserve, "parent metadata exceeds 16 MiB");
        parents.emplace(entry.parent, std::move(parent));
    }
    for (const auto& [id, source] : declared_sources) { (void)id; result.source_pool_bytes += frame_bytes(source); }
    const U canvas_bytes = static_cast<U>(result.width) * result.height * 4U;
    // Import can hold the pooled bank, one incoming duplicate bank, a decoded
    // image and its canonical bytes. This admission happens before bitmap IO.
    result.import_peak = largest_bank + 3U * canvas_bytes + kMetadataReserve;
    if (result.source_pool_bytes + canvas_bytes + result.import_peak > kMemoryLimit)
        throw std::runtime_error("parent source import exceeds 512 MiB payload/reserve limit");
    for (auto& [name, parent] : parents) {
        const auto source_directory = o.campaign / name / "sources";
        safe_directory(source_directory, true);
        for (const auto& source : parent.score.sources) {
            const auto path = source_directory / (source.identity + ".bmp");
            regular_file(path);
            const auto bytes = read_file(path, static_cast<std::size_t>(canvas_bytes + 122U));
            const auto image = decode_bmp(bytes);
            if (image.width != result.width || image.height != result.height || source_identity_hex(image) != source.identity || encode_bmp(image) != bytes)
                throw std::runtime_error("parent source is not its declared canonical bitmap");
        }
        auto bundle = load_score_bundle(o.campaign / name / "piece.fmscore", registry);
        if (score_identity_hex(bundle.score) != score_identity_hex(parent.score)) throw std::runtime_error("parent changed during intake");
        const auto proof = bundle.trajectory ? score_trajectory_identity_hex(*bundle.trajectory) : std::string{};
        if (proof != parent.expected_trajectory) throw std::runtime_error("parent typed trajectory differs from campaign plan");
        if (bundle.trajectory && read_file(score_trajectory_path(bundle.score_path), kMaximumScoreTrajectoryJsonBytes) != serialize_canonical_score_trajectory(*bundle.trajectory))
            throw std::runtime_error("parent typed trajectory is not canonical");
        if (bundle.trajectory) add_bounded(result.metadata_bytes, serialize_canonical_score_trajectory(*bundle.trajectory).size(), kMetadataReserve, "parent proof metadata exceeds 16 MiB");
        if (bundle.manual_origin) add_bounded(result.metadata_bytes, manual_score_origin_payload_bytes(bundle.score, *bundle.manual_origin), kMetadataReserve, "parent origin metadata exceeds 16 MiB");
        parent.trajectory = std::move(bundle.trajectory); parent.origin = std::move(bundle.manual_origin);
        for (std::size_t i = 0; i < bundle.sources.size(); ++i)
            result.pool.try_emplace(bundle.score.sources[i].identity, std::move(bundle.sources[i]));
    }
    regular_file(o.photo);
    const auto photo_bytes = read_file(o.photo, static_cast<std::size_t>(canvas_bytes + 122U));
    auto photo = decode_bmp(photo_bytes);
    if (photo.width != result.width || photo.height != result.height || encode_bmp(photo) != photo_bytes)
        throw std::runtime_error("photo must be a canonical RGBA BMP matching the parent canvas");
    result.photo_identity = source_identity_hex(photo); result.photo_file_identity = sha256_hex(photo_bytes);
    if (result.pool.try_emplace(result.photo_identity, std::move(photo)).second) result.source_pool_bytes += canvas_bytes;
    for (const auto& entry : catalogue) {
        const auto& parent = parents.at(entry.parent);
        Work work; work.name = entry.name; work.parent = entry.parent; work.score = parent.score;
        const U old_end = parent.score.frame_count - 1U, new_end = entry.frames - 1U;
        work.score.frame_count = entry.frames;
        const auto rescale = [old_end, new_end](const U frame) { return frame * new_end / old_end; };
        for (auto& key : work.score.keyframes) key.frame = rescale(key.frame);
        for (auto& cue : work.score.source_cues) cue.frame = rescale(cue.frame);
        for (auto& cue : work.score.reset_cues) cue.frame = rescale(cue.frame);
        std::optional<std::uint32_t> photo_index;
        if (entry.kind == 1U) {
            for (std::size_t i = 0; i < work.score.sources.size(); ++i)
                if (work.score.sources[i].identity == result.photo_identity) photo_index = static_cast<std::uint32_t>(i);
            if (!photo_index) {
                photo_index = static_cast<std::uint32_t>(work.score.sources.size());
                work.score.sources.push_back({result.photo_identity, result.width, result.height});
            }
            work.score.source_cues = {{0U, {*photo_index}, 1U, ScoreSourceMode::hold, true}};
        }
        std::set<std::string> disabled;
        if (entry.kind == 2U) {
            for (auto& key : work.score.keyframes) for (auto& op : key.genome.operators)
                if (op.type_id == "temporal.memory-reconstruction") { op.enabled = false; disabled.insert(op.instance_id.to_string()); }
            if (disabled.empty()) throw std::runtime_error("control parent has no memory-reconstruction operator");
        }
        if (parent.origin) work.origin = *parent.origin;
        work.origin.ordered_ancestors.push_back({parent.score, parent.trajectory});
        if (const auto invalid = validate_manual_score_origin(work.score, work.origin, registry)) throw std::runtime_error(*invalid);
        const auto kind = entry.kind == 0U ? "timeline-rescale" : entry.kind == 1U ? "photograph-restaging" : "disable-memory-control";
        work.operation = "{\"format\":\"faultmine-temporal-manual-operation\",\"version\":1,\"kind\":" + quote(kind)
            + ",\"parent_directory\":" + quote(work.parent) + ",\"parent_score_identity\":" + quote(score_identity_hex(parent.score))
            + ",\"child_score_identity\":" + quote(score_identity_hex(work.score))
            + ",\"old_frames\":" + std::to_string(parent.score.frame_count) + ",\"new_frames\":" + std::to_string(entry.frames)
            + ",\"frame_map\":\"floor(frame*(new_frames-1)/(old_frames-1))\",\"operator_clocks_rescaled\":false"
            + ",\"parent_source_prefix_count\":" + std::to_string(parent.score.sources.size())
            + ",\"photo_source_index\":" + (photo_index ? std::to_string(*photo_index) : "null")
            + ",\"photo_identity\":" + (photo_index ? quote(result.photo_identity) : "null")
            + ",\"source_cues_replaced\":" + (photo_index ? "true" : "false") + ",\"disabled_memory_instances\":[";
        bool first = true;
        for (const auto& id : disabled) { if (!first) work.operation += ','; first = false; work.operation += quote(id); }
        work.operation += "]}\n";
        const auto metadata = serialize_canonical_score(work.score).size() + manual_score_origin_payload_bytes(work.score, work.origin) + work.operation.size();
        add_bounded(result.metadata_bytes, metadata, kMetadataReserve, "combined authored metadata exceeds 16 MiB");
        for (const auto& source : work.score.sources) work.bank_bytes += frame_bytes(source);
        auto bank = materialize(work, result);
        auto cursor = create_score_cursor(work.score, std::move(bank), registry);
        if (!cursor.ok()) throw std::runtime_error(cursor.error ? cursor.error->path + ": " + cursor.error->message : "cursor admission failed");
        work.memory = cursor.cursor->memory_estimate();
        TemporalAnalysisSpec analysis; analysis.frame_end_exclusive = entry.frames;
        if (const auto invalid = estimate_temporal_analysis_memory(result.width, result.height, analysis, work.analysis_memory)) throw std::runtime_error(*invalid);
        work.contact_peak = 36U * canvas_bytes;
        // Export owns a materialized bank in addition to the independently
        // conservative cursor bound. Encoder/comparison can hold two frames.
        work.export_peak = work.bank_bytes + static_cast<U>(work.memory.peak_bytes) + 2U * canvas_bytes + kMetadataReserve;
        work.postprocess_peak = static_cast<U>(work.analysis_memory.peak_bytes) + work.contact_peak + kMetadataReserve;
        work.owned_peak = std::max(work.export_peak, work.postprocess_peak);
        U maximum_operators = 1U;
        for (const auto& key : work.score.keyframes) maximum_operators = std::max(maximum_operators, static_cast<U>(key.genome.operators.size()));
        work.visits = (canvas_bytes / 4U) * entry.frames * maximum_operators;
        // Covers frames, sources, twelve-tile contact+cover, receipts, all
        // canonical metadata, player, and 1 MiB of bounded auxiliary text.
        work.output_bound = (entry.frames + 16U + work.score.sources.size()) * (canvas_bytes + 4096U) + 4U * metadata + 1024U * 1024U;
        add_bounded(result.visits, work.visits, kVisitLimit, "exhibition exceeds 512 Mi pixel-operator visits");
        add_bounded(result.output_bound, work.output_bound, kOutputLimit, "exhibition exceeds 1 GiB output");
        result.maximum_owned = std::max(result.maximum_owned, work.owned_peak);
        if (result.source_pool_bytes + std::max(result.maximum_owned, result.import_peak) > kMemoryLimit)
            throw std::runtime_error("exhibition exceeds 512 MiB combined pixel payload and metadata reserve");
        result.works.push_back(std::move(work));
    }
    return result;
}

std::string plan_text(const Campaign& campaign) {
    std::string result = "{\"format\":\"faultmine-temporal-exhibition-plan\",\"version\":1,\"canonical_authority\":\"CPU\",\"parent_campaign_plan_sha256\":" + quote(sha256_hex(campaign.parent_plan))
        + ",\"photo_identity\":" + quote(campaign.photo_identity) + ",\"photo_file_sha256\":" + quote(campaign.photo_file_identity)
        + ",\"width\":" + std::to_string(campaign.width) + ",\"height\":" + std::to_string(campaign.height) + ",\"count\":10,\"frames\":1600,\"works\":[";
    for (std::size_t i = 0; i < campaign.works.size(); ++i) {
        if (i) result += ',';
        const auto& w = campaign.works[i];
        result += "{\"directory\":" + quote(w.name) + ",\"parent_directory\":" + quote(w.parent)
            + ",\"score_identity\":" + quote(score_identity_hex(w.score)) + ",\"frames\":" + std::to_string(w.score.frame_count)
            + ",\"ordered_source_identities\":" + ordered_sources(w.score)
            + ",\"manual_origin_identity\":" + quote(sha256_hex(serialize_manual_score_origin(w.score, w.origin)))
            + ",\"operation_identity\":" + quote(sha256_hex(w.operation)) + "}";
    }
    return result + "]}\n";
}
void preflight_existing(const Options& o, const Campaign& campaign, const std::string& plan) {
    safe_directory(o.out, o.mode != WriteMode::create);
    if (o.mode == WriteMode::create) {
        if (fs::exists(o.out) && !fs::is_empty(o.out)) throw std::runtime_error("create requires a new or empty output directory");
        return;
    }
    reject_symlinks(o.out);
    if (fs::exists(o.out / ".faultmine-writing")) throw std::runtime_error("exhibition has an active or interrupted writer lease");
    for (const auto& w : campaign.works)
        if (fs::exists(o.out / w.name / ".faultmine-writing")) throw std::runtime_error("study has an active or interrupted writer lease");
    if (read_file(o.out / "exhibition.plan.json", 8U * 1024U * 1024U) != plan) throw std::runtime_error("immutable exhibition request changed");
    // Check every authoritative source before acquiring a lease or extending
    // any work. Resume never repairs or replaces a changed source silently.
    for (const auto& w : campaign.works) for (const auto& source : w.score.sources) {
        const auto path = o.out / w.name / "sources" / (source.identity + ".bmp");
        if (fs::exists(path)) {
            regular_file(path);
            if (read_file(path, kMaximumBmpBytes) != encode_bmp(campaign.pool.at(source.identity)))
                throw std::runtime_error("immutable exhibition source changed: " + path_utf8(path));
        } else if (o.mode == WriteMode::verify) throw std::runtime_error("missing exhibition source: " + path_utf8(path));
    }
}
void editor_assets(const Work& w, const fs::path& directory, const FaultRegistry& registry, const WriteMode mode) {
    for (std::size_t key = 0; key < w.score.keyframes.size(); ++key)
        write_file(directory / ("key-" + padded(key, 2U) + ".fmgenome"), serialize_canonical_genome(w.score.keyframes[key].genome), mode);
    faultmine::app::ProjectDocument project; project.genome = w.score.keyframes.front().genome;
    const auto& source = w.score.sources[w.score.source_cues.front().source_indices.front()];
    project.source = {"sources/" + source.identity + ".bmp", source.identity, std::nullopt};
    project.session.proxy_enabled = false;
    faultmine::app::LineageGraph graph; std::string error;
    if (!graph.reset_root(source.identity, project.genome, faultmine::app::DerivationKind::imported_genome, registry.schema_registry(), &error)) throw std::runtime_error(error);
    project.lineage = graph.state();
    write_file(directory / "stack.fmproj", faultmine::app::serialize_project_canonical(project), mode);
    write_file(directory / "exhibition-operation.json", w.operation, mode);
}
std::string analyze(const Work& w, const Campaign& campaign, const fs::path& directory, const WriteMode mode) {
    TemporalAnalysisSpec spec; spec.frame_end_exclusive = w.score.frame_count;
    auto analyzer = create_temporal_analyzer(campaign.width, campaign.height, spec);
    if (!analyzer.ok()) throw std::runtime_error(*analyzer.error);
    auto contact = make_rgba8_image(campaign.width * 3U, campaign.height * 4U);
    if (!contact.ok()) throw std::runtime_error(contact.error->message);
    std::array<U, 12U> frames{};
    for (U i = 0; i < 12U; ++i) frames[static_cast<std::size_t>(i)] = i * (w.score.frame_count - 1U) / 11U;
    std::set<std::string> identities;
    for (U frame = 0; frame < w.score.frame_count; ++frame) {
        if (interrupted) throw std::runtime_error("interrupted during analysis; resume the identical request");
        const auto image = load_bmp(directory / "frames" / ("frame-" + padded(frame) + ".bmp"));
        if (const auto invalid = analyzer.analyzer->observe(frame, image)) throw std::runtime_error(*invalid);
        identities.insert(source_identity_hex(image));
        for (std::size_t key = 0; key < frames.size(); ++key) if (frame == frames[key]) {
            const auto x = static_cast<std::uint32_t>(key % 3U) * campaign.width;
            const auto y = static_cast<std::uint32_t>(key / 3U) * campaign.height;
            for (std::uint32_t row = 0; row < campaign.height; ++row) {
                const auto src = image.bytes.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row) * campaign.width * 4U);
                const auto dst = contact.image->bytes.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y + row) * campaign.width * 3U + x) * 4U);
                std::copy_n(src, static_cast<std::size_t>(campaign.width) * 4U, dst);
            }
        }
        if (frame == w.score.frame_count * 5U / 8U) write_file(directory / "cover.bmp", encode_bmp(image), mode);
    }
    const auto& report = analyzer.analyzer->report();
    write_file(directory / "temporal-analysis.json", "{\"format\":\"faultmine-score-temporal-analysis\",\"version\":1,\"score_identity\":" + quote(score_identity_hex(w.score)) + ",\"analysis\":" + serialize_temporal_analysis(report) + "}\n", mode);
    write_file(directory / "contact-sheet.bmp", encode_bmp(*contact.image), mode);
    std::string keys = "{\"contact_sheet_version\":1,\"columns\":3,\"rows\":4,\"frames\":[";
    for (std::size_t i = 0; i < frames.size(); ++i) { if (i) keys += ','; keys += std::to_string(frames[i]); }
    write_file(directory / "contact-sheet.json", keys + "]}\n", mode);
    return "{\"directory\":" + quote(w.name) + ",\"score_identity\":" + quote(score_identity_hex(w.score))
        + ",\"frames\":" + std::to_string(w.score.frame_count) + ",\"distinct_pixel_identities\":" + std::to_string(identities.size())
        + ",\"phase_events\":" + std::to_string(report.phase_events) + ",\"source_bytes\":" + std::to_string(w.bank_bytes)
        + ",\"retained_bytes\":" + std::to_string(w.memory.retained_history_bytes) + ",\"private_field_bytes\":" + std::to_string(w.memory.private_field_bytes)
        + ",\"working_bytes\":" + std::to_string(w.memory.working_bytes) + ",\"cursor_peak_bytes\":" + std::to_string(w.memory.peak_bytes)
        + ",\"analysis_peak_bytes\":" + std::to_string(w.analysis_memory.peak_bytes) + ",\"contact_payload_peak_bytes\":" + std::to_string(w.contact_peak)
        + ",\"export_peak_bytes\":" + std::to_string(w.export_peak) + ",\"postprocess_peak_bytes\":" + std::to_string(w.postprocess_peak)
        + ",\"owned_peak_bytes\":" + std::to_string(w.owned_peak) + ",\"pixel_operator_visit_bound\":" + std::to_string(w.visits)
        + ",\"output_byte_bound\":" + std::to_string(w.output_bound) + "}";
}
std::string gallery(const Campaign& campaign) {
    std::string html = "<!doctype html><html lang=\"en\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><title>FAULTMINE temporal exhibition</title><style>body{background:#101923;color:#eee;font:16px/1.5 system-ui;max-width:1200px;margin:auto;padding:32px}a{color:#8fd5cb}img{width:100%;height:auto}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:24px}</style><h1>Temporal exhibition / 002</h1><p>Experimental / Draft / HOLD. Ten manual continuations with exact ordered parent scores and typed proofs. Four longer studies, four photographic restagings and two matched controls. CPU-authored canonical frames; playback rate changes presentation only.</p><p>Timeline edits rescale explicit key/cue/reset positions. Operator clocks keep their original tick semantics. Manual edits do not claim to be original mutation or morph recipes.</p><main class=\"grid\">";
    for (const auto& w : campaign.works) html += "<article><a href=\"" + w.name + "/OPEN-SCORE.html\"><img loading=\"lazy\" src=\"" + w.name + "/cover.bmp\" alt=\"" + w.name + "\"></a><h2>" + w.name + "</h2><p>" + std::to_string(w.score.frame_count) + " ticks · parent " + w.parent + "</p><p><a href=\"" + w.name + "/OPEN-SCORE.html\">Play</a> · <a href=\"" + w.name + "/piece.fmscore\">Editable score</a> · <a href=\"" + w.name + "/stack.fmproj\">Initial stack</a> · <a href=\"" + w.name + "/contact-sheet.bmp\">Twelve ticks</a> · <a href=\"" + w.name + "/exhibition-operation.json\">Manual operation</a></p></article>";
    return html + "</main></html>\n";
}
int run(const std::vector<fs::path>& args) {
    try {
        const auto o = options(args); if (o.out.empty()) return 0;
        std::signal(SIGINT, interrupt_handler);
        const auto registry = make_default_fault_registry();
        const auto campaign = prepare(o, registry);
        const auto plan = plan_text(campaign);
        preflight_existing(o, campaign, plan);
        if (interrupted) return 130;
        std::unique_ptr<OutputLease> lease;
        if (o.mode != WriteMode::verify) lease = std::make_unique<OutputLease>(o.out);
        write_file(o.out / "exhibition.plan.json", plan, o.mode);
        write_file(o.out / "parent-campaign.plan.json", campaign.parent_plan, o.mode);
        std::string report = "{\"format\":\"faultmine-temporal-exhibition\",\"version\":1,\"complete\":true,\"count\":10,\"frames\":1600"
            ",\"source_pool_bytes\":" + std::to_string(campaign.source_pool_bytes) + ",\"import_peak_bytes\":" + std::to_string(campaign.import_peak)
            + ",\"peak_working_set_bound\":" + std::to_string(campaign.source_pool_bytes + std::max(campaign.maximum_owned, campaign.import_peak))
            + ",\"metadata_reserve_bytes\":" + std::to_string(kMetadataReserve) + ",\"authored_metadata_bytes\":" + std::to_string(campaign.metadata_bytes)
            + ",\"pixel_operator_visit_bound\":" + std::to_string(campaign.visits) + ",\"output_byte_bound\":" + std::to_string(campaign.output_bound) + ",\"works\":[";
        const auto started = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < campaign.works.size(); ++i) {
            const auto& w = campaign.works[i]; const auto directory = o.out / w.name;
            const auto begin = std::chrono::steady_clock::now();
            {
                const auto bank = materialize(w, campaign);
                ScoreReviewRequest request; request.directory = directory; request.frame_end_exclusive = w.score.frame_count;
                request.mode = o.mode; request.stop_after = o.stop_after; request.maximum_output_bytes = kOutputLimit; request.manual_origin = &w.origin;
                const auto exported = export_score_review(w.score, bank, registry, request, [](U, const ScoreFrameReceipt&) { return interrupted == 0; });
                if (!exported.ok()) throw std::runtime_error(w.name + ": " + *exported.error);
                if (!exported.complete) {
                    std::cout << "partial " << w.name << " / " << exported.delivered_frames << " exact frames; resume with identical request plus --resume\n";
                    return interrupted ? 130 : 0;
                }
            }
            editor_assets(w, directory, registry, o.mode);
            if (i) report += ',';
            report += analyze(w, campaign, directory, o.mode);
            const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - begin).count();
            std::cout << w.name << " / " << w.score.frame_count << " frames / " << us << " us export+analysis / " << w.owned_peak << " admitted owned bytes / " << score_identity_hex(w.score) << '\n';
        }
        write_file(o.out / "exhibition.json", report + "]}\n", o.mode);
        write_file(o.out / "OPEN-TEMPORAL-EXHIBITION.html", gallery(campaign), o.mode);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
        std::cout << (o.mode == WriteMode::verify ? "verified " : "completed ") << "10 studies / 1600 canonical frames / " << ms << " ms\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAULTMINE-temporal-exhibition: " << error.what() << '\n';
        return interrupted ? 130 : 2;
    }
}
} // namespace
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) { return run(faultmine::research::cli::arguments(argc, argv)); }
#else
int main(int argc, char** argv) { return run(faultmine::research::cli::arguments(argc, argv)); }
#endif
