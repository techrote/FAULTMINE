#include "faultmine/source_provenance.hpp"

#include "faultmine/research_io.hpp"
#include "faultmine/source_lab.hpp"
#include "core/json.hpp"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <map>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace faultmine::research {
namespace {
namespace fs = std::filesystem;
using core::json::Value;
using core::json::ValueType;
static_assert(core::kSourceLabVersion == 1U,
    "Source provenance version 1 requires the preserved source laboratory version 1 replay");

[[noreturn]] void invalid(const std::string& path, const std::string& message) {
    throw std::runtime_error("source provenance " + path + ": " + message);
}

fs::file_status checked_status(const fs::path& path) {
    std::error_code error;
    const auto status = fs::symlink_status(filesystem_path(path), error);
    if (error == std::errc::no_such_file_or_directory) return fs::file_status{fs::file_type::not_found};
    if (error) throw fs::filesystem_error("cannot inspect source provenance path", path, error);
    if (fs::is_symlink(status)) invalid(path_utf8(path), "symbolic links are not followed");
    return status;
}

void check_directory(const fs::path& path) {
    const auto status = checked_status(path);
    if (fs::exists(status) && !fs::is_directory(status)) invalid(path_utf8(path), "expected a directory");
}

const Value& member(const Value& value, const std::string_view name) {
    const auto found = std::find_if(value.object.begin(), value.object.end(),
        [name](const auto& item) { return item.first == name; });
    if (found == value.object.end()) throw std::logic_error("validated source provenance member is absent");
    return found->second;
}

void object(const Value& value, const std::initializer_list<std::string_view> keys, const std::string& path) {
    if (value.type != ValueType::object) invalid(path, "expected an object");
    for (const auto& [key, ignored] : value.object) {
        (void)ignored;
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) invalid(path + "." + key, "unknown field");
    }
    for (const auto key : keys) {
        if (std::none_of(value.object.begin(), value.object.end(),
            [key](const auto& item) { return item.first == key; })) invalid(path + "." + std::string(key), "missing field");
    }
}

const std::string& string(const Value& value, const std::string& path) {
    if (value.type != ValueType::string) invalid(path, "expected a string");
    return value.text;
}

std::string identity(const Value& value, const std::string& path) {
    const auto& text = string(value, path);
    if (text.size() != 64U || !std::all_of(text.begin(), text.end(), [](const char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    })) invalid(path, "expected a lowercase 64-digit normalized identity");
    return text;
}

std::uint32_t number(const Value& value, const std::uint32_t minimum,
    const std::uint32_t maximum, const std::string& path) {
    if (value.type != ValueType::number) invalid(path, "expected an unsigned decimal integer");
    std::uint32_t result{};
    const auto converted = std::from_chars(value.text.data(), value.text.data() + value.text.size(), result);
    if (converted.ec != std::errc{} || converted.ptr != value.text.data() + value.text.size() ||
        result < minimum || result > maximum) invalid(path, "unsigned integer is outside its supported range");
    return result;
}

void version(const Value& value, const std::string& path) { (void)number(value, 1U, 1U, path); }

core::GeneratedSourceSpec recipe(const Value& value, const std::string& path) {
    object(value, {"source_lab_version", "pattern", "width", "height", "seed"}, path);
    version(member(value, "source_lab_version"), path + ".source_lab_version");
    core::GeneratedSourceSpec result;
    result.pattern = string(member(value, "pattern"), path + ".pattern");
    const auto patterns = core::generated_source_patterns();
    if (std::find(patterns.begin(), patterns.end(), result.pattern) == patterns.end()) invalid(path + ".pattern", "unknown generator");
    result.width = number(member(value, "width"), 1U, 4096U, path + ".width");
    result.height = number(member(value, "height"), 1U, 4096U, path + ".height");
    const auto seed = core::RootSeed::parse(string(member(value, "seed"), path + ".seed"));
    if (!seed) invalid(path + ".seed", "expected the existing 16-digit hexadecimal seed format");
    result.seed = *seed;
    return result;
}

struct Transform {
    std::string identity;
    core::SourceTransformSpec spec;
};

Transform transform(const Value& value, const std::string& origin_identity,
    const core::GeneratedSourceSpec& origin, const std::string& path) {
    object(value, {"source_transform_version", "original_identity", "transformed_identity",
        "crop_x", "crop_y", "crop_width", "crop_height", "output_width", "output_height",
        "tiles_x", "tiles_y", "mirror_alternate", "channels"}, path);
    version(member(value, "source_transform_version"), path + ".source_transform_version");
    if (identity(member(value, "original_identity"), path + ".original_identity") != origin_identity) {
        invalid(path + ".original_identity", "version 1 transforms refer directly to their enclosing generated origin");
    }
    Transform result;
    result.identity = identity(member(value, "transformed_identity"), path + ".transformed_identity");
    auto& spec = result.spec;
    spec.crop_x = number(member(value, "crop_x"), 0U, origin.width - 1U, path + ".crop_x");
    spec.crop_y = number(member(value, "crop_y"), 0U, origin.height - 1U, path + ".crop_y");
    spec.crop_width = number(member(value, "crop_width"), 0U, origin.width - spec.crop_x, path + ".crop_width");
    spec.crop_height = number(member(value, "crop_height"), 0U, origin.height - spec.crop_y, path + ".crop_height");
    spec.output_width = number(member(value, "output_width"), 1U, 4096U, path + ".output_width");
    spec.output_height = number(member(value, "output_height"), 1U, 4096U, path + ".output_height");
    spec.tiles_x = number(member(value, "tiles_x"), 1U, 64U, path + ".tiles_x");
    spec.tiles_y = number(member(value, "tiles_y"), 1U, 64U, path + ".tiles_y");
    const auto& mirror = member(value, "mirror_alternate");
    if (mirror.type != ValueType::boolean) invalid(path + ".mirror_alternate", "expected a boolean");
    spec.mirror_alternate = mirror.boolean;
    spec.channels = string(member(value, "channels"), path + ".channels");
    if (spec.channels != "rgba" && spec.channels != "r" && spec.channels != "g" &&
        spec.channels != "b" && spec.channels != "luminance") invalid(path + ".channels", "unknown channel transform");
    return result;
}

struct Origin {
    std::string identity;
    core::GeneratedSourceSpec recipe;
    std::vector<Transform> transforms;
    std::size_t pixel_bytes{};
};

void add_budget(std::size_t& total, const std::size_t bytes, const std::size_t limit, const std::string& path) {
    if (bytes > limit - total) invalid(path, "declared generation or transform work exceeds its byte ceiling");
    total += bytes;
}

std::vector<Origin> parse_ledger(const std::string_view bytes) {
    auto parsed = core::json::parse(bytes);
    if (!parsed.value || parsed.error) invalid("source-provenance.json",
        parsed.error ? parsed.error->message : "invalid strict JSON");
    const auto& root = *parsed.value;
    object(root, {"source_provenance_version", "origins"}, "$");
    version(member(root, "source_provenance_version"), "$.source_provenance_version");
    const auto& origins = member(root, "origins");
    if (origins.type != ValueType::array || origins.array.empty() || origins.array.size() > kMaximumSourceProvenanceOrigins) {
        invalid("$.origins", "expected 1..64 generated origin records");
    }
    std::vector<Origin> result;
    result.reserve(origins.array.size());
    std::size_t origin_bytes = 0U, transform_bytes = 0U, transform_count = 0U;
    for (std::size_t i = 0U; i < origins.array.size(); ++i) {
        const auto path = "$.origins[" + std::to_string(i) + "]";
        const auto& value = origins.array[i];
        object(value, {"identity", "recipe", "transforms"}, path);
        Origin origin;
        origin.identity = identity(member(value, "identity"), path + ".identity");
        origin.recipe = recipe(member(value, "recipe"), path + ".recipe");
        origin.pixel_bytes = static_cast<std::size_t>(origin.recipe.width) * origin.recipe.height * 4U;
        add_budget(origin_bytes, origin.pixel_bytes, kMaximumSourceProvenanceOriginBytes, path + ".recipe");
        const auto& transforms = member(value, "transforms");
        if (transforms.type != ValueType::array || transforms.array.size() > kMaximumSourceProvenanceTransforms - transform_count) {
            invalid(path + ".transforms", "expected an array within the 256-transform total ceiling");
        }
        transform_count += transforms.array.size();
        origin.transforms.reserve(transforms.array.size());
        for (std::size_t t = 0U; t < transforms.array.size(); ++t) {
            const auto transform_path = path + ".transforms[" + std::to_string(t) + "]";
            auto item = transform(transforms.array[t], origin.identity, origin.recipe, transform_path);
            const auto size = static_cast<std::size_t>(item.spec.output_width) * item.spec.output_height * 4U;
            add_budget(transform_bytes, size, kMaximumSourceProvenanceTransformBytes, transform_path);
            origin.transforms.push_back(std::move(item));
        }
        result.push_back(std::move(origin));
    }
    return result;
}

// An origins directory is a closed, digest-named namespace. In save preflight
// the known files may be a subset (an interrupted export), never a different set.
void check_inventory(const fs::path& directory, const std::set<std::string>& identities, const bool complete) {
    const auto status = checked_status(directory);
    if (!fs::exists(status)) {
        if (complete) invalid(path_utf8(directory), "missing origins directory");
        return;
    }
    if (!fs::is_directory(status)) invalid(path_utf8(directory), "expected an origins directory");
    std::size_t present = 0U;
    for (const auto& entry : fs::directory_iterator(filesystem_path(directory))) {
        const auto name = path_utf8(entry.path().filename());
        if (name.size() != 68U || name.substr(64U) != ".bmp" || !identities.contains(name.substr(0U, 64U))) {
            invalid(path_utf8(entry.path()), "unexpected file in the origins namespace");
        }
        if (!fs::is_regular_file(checked_status(entry.path()))) invalid(path_utf8(entry.path()), "expected a regular origin BMP");
        ++present;
    }
    if (complete && present != identities.size()) invalid(path_utf8(directory), "one or more origin BMPs are missing");
}

std::map<std::string, const core::ImageBuffer*> validate_bank(const std::span<const core::ImageBuffer> bank) {
    if (bank.empty() || bank.size() > core::kMaximumScoreSources) invalid("bank", "expected 1..64 normalized source images");
    std::size_t bytes = 0U;
    for (const auto& image : bank) {
        if (const auto error = core::validate_canonical_image(image)) invalid("bank", error->message);
        if (image.bytes.size() > kMaximumBmpBytes || image.bytes.size() > core::kMaximumScoreSourceBytes - bytes) {
            invalid("bank", "normalized source bank exceeds the 64 MiB image or 256 MiB total ceiling");
        }
        bytes += image.bytes.size();
    }
    std::map<std::string, const core::ImageBuffer*> result;
    for (const auto& image : bank) {
        const auto [item, inserted] = result.emplace(core::source_identity_hex(image), &image);
        if (!inserted && *item->second != image) invalid("bank", "equal normalized identities have inconsistent pixels");
    }
    return result;
}

void preflight_file(const fs::path& path, const std::string_view bytes, const bool required) {
    const auto status = checked_status(path);
    if (!fs::exists(status)) {
        if (required) invalid(path_utf8(path), "missing verification file");
        return;
    }
    if (!fs::is_regular_file(status) || read_file(path, bytes.size()) != bytes) invalid(path_utf8(path), "existing bytes differ from validated provenance");
}

}  // namespace

void validate_generated_source_recipe(const std::string_view text, const core::ImageBuffer& source) {
    if (text.size() > kMaximumGeneratedSourceRecipeBytes) invalid("source.recipe.json", "recipe exceeds the 16 KiB byte ceiling");
    if (source.width == 0U || source.height == 0U || source.width > 4096U || source.height > 4096U) {
        invalid("source", "generated source dimensions must be 1..4096 before recipe replay");
    }
    if (const auto error = core::validate_canonical_image(source)) invalid("source", error->message);
    auto parsed = core::json::parse(text);
    if (!parsed.value || parsed.error) invalid("source.recipe.json",
        parsed.error ? parsed.error->message : "invalid strict JSON");
    const auto specification = recipe(*parsed.value, "source.recipe.json");
    if (specification.width != source.width || specification.height != source.height) {
        invalid("source.recipe.json", "recipe dimensions differ from the normalized source");
    }
    const auto generated = core::generate_source(specification);
    if (!generated.ok() || *generated.image != source) invalid("source.recipe.json", "CPU generator recipe does not reconstruct the normalized source pixels");
}

std::size_t GeneratedSourceProvenance::encoded_bytes() const noexcept {
    auto bytes = ledger_.size();
    for (const auto& origin : origins_) bytes += origin.bitmap_bytes.size();
    return bytes;
}

std::optional<GeneratedSourceProvenance> load_generated_source_provenance(
    const fs::path& directory, const std::span<const core::ImageBuffer> bank) {
    const auto root = directory.empty() ? fs::path{"."} : directory;
    check_directory(root);
    const auto ledger_path = root / "source-provenance.json";
    const auto status = checked_status(ledger_path);
    if (!fs::exists(status)) return std::nullopt;
    if (!fs::is_regular_file(status)) invalid(path_utf8(ledger_path), "expected a regular JSON ledger");
    GeneratedSourceProvenance result;
    result.ledger_ = read_file(ledger_path, kMaximumSourceProvenanceJsonBytes);
    const auto records = parse_ledger(result.ledger_);
    const auto sources = validate_bank(bank);
    result.bank_identities_.reserve(sources.size());
    for (const auto& [identity, image] : sources) {
        (void)image;
        result.bank_identities_.push_back(identity);
    }
    std::set<std::string> expected_origins, covered;
    for (const auto& record : records) {
        expected_origins.insert(record.identity);
        if (sources.contains(record.identity)) covered.insert(record.identity);
        if (record.transforms.empty() && !sources.contains(record.identity)) invalid(record.identity, "origin does not contribute to the source bank");
        for (const auto& item : record.transforms) {
            const auto target = sources.find(item.identity);
            if (target == sources.end()) invalid(item.identity, "transform result is absent from the normalized source bank");
            if (target->second->width != item.spec.output_width || target->second->height != item.spec.output_height) {
                invalid(item.identity, "transform output dimensions disagree with the normalized source bank");
            }
            covered.insert(item.identity);
        }
    }
    if (covered.size() != sources.size()) invalid("bank", "ledger does not account for every normalized source identity");
    check_inventory(root / "origins", expected_origins, true);
    std::map<std::string, std::size_t> retained;
    for (const auto& record : records) {
        auto found = retained.find(record.identity);
        if (found == retained.end()) {
            auto bytes = read_file(root / "origins" / (record.identity + ".bmp"), record.pixel_bytes + 122U);
            const auto index = result.origins_.size();
            result.origins_.push_back({record.identity, std::move(bytes)});
            found = retained.emplace(record.identity, index).first;
        }
        const auto origin = decode_bmp(result.origins_[found->second].bitmap_bytes);
        if (origin.width != record.recipe.width || origin.height != record.recipe.height || core::source_identity_hex(origin) != record.identity) {
            invalid(record.identity, "materialized origin dimensions or normalized identity disagree");
        }
        {
            const auto generated = core::generate_source(record.recipe);
            if (!generated.ok() || *generated.image != origin) invalid(record.identity, "CPU generator recipe does not reconstruct the materialized origin");
        }
        const auto direct = sources.find(record.identity);
        if (direct != sources.end() && *direct->second != origin) invalid(record.identity, "direct origin source does not match the normalized bank");
        for (const auto& item : record.transforms) {
            const auto generated = core::transform_source(origin, item.spec);
            if (!generated.ok() || core::source_identity_hex(*generated.image) != item.identity || *generated.image != *sources.at(item.identity)) {
                invalid(item.identity, "CPU source transform does not reconstruct its normalized bank image");
            }
        }
    }
    return std::optional<GeneratedSourceProvenance>{std::move(result)};
}

void save_generated_source_provenance(const fs::path& directory,
    const GeneratedSourceProvenance& provenance, const WriteMode mode) {
    if (mode != WriteMode::create && mode != WriteMode::resume && mode != WriteMode::verify) invalid("write", "unsupported write mode");
    if (provenance.ledger_bytes().empty() || provenance.origins().empty()) invalid("write", "a moved-from provenance snapshot cannot be saved");
    const auto root = directory.empty() ? fs::path{"."} : directory;
    check_directory(root);
    const auto ledger_path = root / "source-provenance.json";
    const auto ledger_status = checked_status(ledger_path);
    if (mode == WriteMode::create && fs::exists(ledger_status)) invalid(path_utf8(ledger_path), "create refuses an existing ledger");
    std::set<std::string> identities;
    for (const auto& origin : provenance.origins()) identities.insert(origin.identity);
    check_inventory(root / "origins", identities, mode == WriteMode::verify);
    preflight_file(ledger_path, provenance.ledger_bytes(), mode == WriteMode::verify);
    for (const auto& origin : provenance.origins()) {
        preflight_file(root / "origins" / (origin.identity + ".bmp"), origin.bitmap_bytes, mode == WriteMode::verify);
    }
    // The ledger is the final publication marker. Origin files are addressed by
    // validated lowercase digests; existing identical blobs can be shared.
    const auto image_mode = mode == WriteMode::create ? WriteMode::resume : mode;
    for (const auto& origin : provenance.origins()) {
        write_file(root / "origins" / (origin.identity + ".bmp"), origin.bitmap_bytes, image_mode);
    }
    write_file(ledger_path, provenance.ledger_bytes(), mode);
}

}  // namespace faultmine::research
