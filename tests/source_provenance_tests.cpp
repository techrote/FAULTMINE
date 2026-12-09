#include "faultmine/source_provenance.hpp"

#include "faultmine/research_io.hpp"
#include "faultmine/source_lab.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
using namespace faultmine;
namespace fs = std::filesystem;
int failures{};

void expect(const bool condition, const std::string& message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

template<class F> void rejects(F action, const std::string& message, const std::string& detail = {}) {
    bool rejected = false;
    try { action(); }
    catch (const std::exception& error) {
        rejected = detail.empty() || std::string{error.what()}.find(detail) != std::string::npos;
        if (!rejected) std::cerr << "Unexpected rejection detail: " << error.what() << '\n';
    }
    expect(rejected, message);
}

std::string changed(std::string value, const std::string& before, const std::string& after) {
    const auto at = value.find(before);
    if (at == std::string::npos) throw std::logic_error("negative test replacement was not found: " + before);
    value.replace(at, before.size(), after);
    return value;
}

std::string ledger(const std::string& records) {
    return "{\n\t\"source_provenance_version\":1,\"origins\":[" + records + "]}\n \t";
}

std::string record(const std::string& id, const core::GeneratedSourceSpec& recipe,
    const std::string& transforms) {
    return "{\"identity\":\"" + id + "\",\"recipe\":" + core::serialize_generated_source_spec(recipe) +
        ",\"transforms\":[" + transforms + "]}";
}

struct Fixture {
    std::array<core::GeneratedSourceSpec, 2> recipes;
    std::array<core::SourceTransformSpec, 2> transforms;
    std::array<std::string, 2> identities, transformed_identities, records;
    std::vector<core::ImageBuffer> origins, bank;
    std::string bytes;

    Fixture() {
        for (std::size_t i = 0U; i < recipes.size(); ++i) {
            auto& recipe = recipes[i]; recipe.width = 7U; recipe.height = 5U;
            recipe.pattern = i == 0U ? "noise" : "test-chart";
            recipe.seed = core::RootSeed{0x0123456789abcdefULL + i};
            auto generated = core::generate_source(recipe);
            if (!generated.ok()) throw std::logic_error("fixture generation failed");
            origins.push_back(std::move(*generated.image));
            identities[i] = core::source_identity_hex(origins.back());
            auto& transform = transforms[i];
            transform.crop_x = 1U; transform.crop_y = 1U;
            transform.crop_width = 4U; transform.crop_height = 3U;
            transform.output_width = 5U; transform.output_height = 3U;
            transform.tiles_x = 2U; transform.tiles_y = 3U; transform.mirror_alternate = true;
            transform.channels = i == 0U ? "luminance" : "rgba";
            auto transformed = core::transform_source(origins.back(), transform);
            if (!transformed.ok()) throw std::logic_error("fixture transform failed");
            bank.push_back(std::move(*transformed.image));
            transformed_identities[i] = core::source_identity_hex(bank.back());
            records[i] = record(identities[i], recipe,
                core::serialize_source_transform(identities[i], transformed_identities[i], transform));
        }
        bytes = ledger(records[0] + ',' + records[1]);
    }

    void save(const fs::path& directory) const {
        for (std::size_t i = 0U; i < origins.size(); ++i) {
            research::write_file(directory / "origins" / (identities[i] + ".bmp"),
                research::encode_bmp(origins[i]), research::WriteMode::create);
        }
        research::write_file(directory / "source-provenance.json", bytes, research::WriteMode::create);
    }
};

void roundtrip_and_publication(const fs::path& directory, const Fixture& fixture) {
    static_assert(!std::is_default_constructible_v<research::GeneratedSourceProvenance>);
    static_assert(!std::is_copy_constructible_v<research::GeneratedSourceProvenance>);
    static_assert(std::is_nothrow_move_constructible_v<research::GeneratedSourceProvenance>);
    const auto input = directory / fs::path{u8"origine-色"}; fixture.save(input);
    auto loaded = research::load_generated_source_provenance(input, fixture.bank);
    expect(loaded.has_value(), "valid complete generator/transform ledger loads");
    if (!loaded) return;
    expect(loaded->ledger_bytes() == fixture.bytes, "ledger whitespace and nested serialization retained byte for byte");
    expect(loaded->origins().size() == 2U, "two generated origins retained");
    std::vector<std::string> expected_bank{fixture.transformed_identities.begin(), fixture.transformed_identities.end()};
    std::sort(expected_bank.begin(), expected_bank.end());
    expect(std::equal(loaded->bank_identities().begin(), loaded->bank_identities().end(), expected_bank.begin(), expected_bank.end()),
        "immutable snapshot exposes the complete validated bank identity set in sorted order");
    auto reordered_bank = fixture.bank; std::reverse(reordered_bank.begin(), reordered_bank.end());
    const auto reordered = research::load_generated_source_provenance(input, reordered_bank);
    expect(reordered && std::equal(reordered->bank_identities().begin(), reordered->bank_identities().end(), expected_bank.begin(), expected_bank.end()),
        "provenance binds normalized source membership independently of score sampling order");
    std::size_t encoded = fixture.bytes.size();
    for (const auto& image : fixture.origins) encoded += image.bytes.size() + 122U;
    expect(loaded->encoded_bytes() == encoded, "exact provenance output bytes available before export admission");

    const auto output = directory / fs::path{u8"exporté-時"};
    research::save_generated_source_provenance(output, *loaded, research::WriteMode::create);
    research::save_generated_source_provenance(output, *loaded, research::WriteMode::resume);
    research::save_generated_source_provenance(output, *loaded, research::WriteMode::verify);
    auto replayed = research::load_generated_source_provenance(output, fixture.bank);
    expect(replayed && replayed->ledger_bytes() == fixture.bytes, "export reopens with every generated origin and transform replayed");
    expect(replayed && std::equal(replayed->bank_identities().begin(), replayed->bank_identities().end(), expected_bank.begin(), expected_bank.end()),
        "reopened provenance retains exact source bank binding");
    for (std::size_t i = 0U; i < fixture.origins.size(); ++i) {
        expect(research::read_file(output / "origins" / (fixture.identities[i] + ".bmp"), 1024U) ==
            research::encode_bmp(fixture.origins[i]), "export retains complete canonical origin BMP bytes");
    }
    rejects([&] { research::save_generated_source_provenance(output, *loaded, research::WriteMode::create); },
        "create refuses an existing identical ledger");

    fs::remove(output / "origins" / (fixture.identities[0] + ".bmp"));
    rejects([&] { research::save_generated_source_provenance(output, *loaded, research::WriteMode::verify); },
        "verify rejects missing origins without reconstructing them");
    expect(!fs::exists(output / "origins" / (fixture.identities[0] + ".bmp")), "verify performed no missing-origin write");
    research::save_generated_source_provenance(output, *loaded, research::WriteMode::resume);
    research::save_generated_source_provenance(output, *loaded, research::WriteMode::verify);
    const auto absent = directory / "verify-does-not-create";
    rejects([&] { research::save_generated_source_provenance(absent, *loaded, research::WriteMode::verify); },
        "verify rejects an absent bundle");
    expect(!fs::exists(absent), "verify did not create even a directory");

    const auto mismatch = directory / "preflight-mismatch";
    auto altered = fixture.origins[1]; altered.bytes[0] ^= 1U;
    research::write_file(mismatch / "origins" / (fixture.identities[1] + ".bmp"), research::encode_bmp(altered), research::WriteMode::create);
    rejects([&] { research::save_generated_source_provenance(mismatch, *loaded, research::WriteMode::resume); },
        "known origin mismatch is rejected before publication");
    expect(!fs::exists(mismatch / "origins" / (fixture.identities[0] + ".bmp")) &&
        !fs::exists(mismatch / "source-provenance.json"), "preflight leaves earlier missing output and ledger absent");

    const auto ledger_mismatch = directory / "preflight-ledger";
    research::write_file(ledger_mismatch / "source-provenance.json", fixture.bytes + "\n", research::WriteMode::create);
    rejects([&] { research::save_generated_source_provenance(ledger_mismatch, *loaded, research::WriteMode::resume); },
        "resume rejects different ledger bytes even when JSON has the same meaning");
    expect(!fs::exists(ledger_mismatch / "origins"), "ledger mismatch is preflighted before origin creation");

    const auto partial = directory / "partial-publication";
    research::write_file(partial / "origins" / (fixture.identities[0] + ".bmp"), research::encode_bmp(fixture.origins[0]), research::WriteMode::create);
    research::save_generated_source_provenance(partial, *loaded, research::WriteMode::create);
    expect(research::load_generated_source_provenance(partial, fixture.bank).has_value(),
        "create can finish shared identical content-addressed origin files before publishing a new ledger");

    // A validated snapshot must retain its original input even if the source
    // directory is subsequently changed by the caller.
    research::replace_checkpoint(input / "source-provenance.json", "{}");
    research::replace_checkpoint(input / "origins" / (fixture.identities[0] + ".bmp"), "changed");
    const auto snapshot = directory / "snapshot";
    research::save_generated_source_provenance(snapshot, *loaded, research::WriteMode::create);
    expect(research::load_generated_source_provenance(snapshot, fixture.bank).has_value(), "save uses immutable validated bytes, not mutable input filenames");
    auto moved = std::move(*loaded);
    rejects([&] { research::save_generated_source_provenance(directory / "moved-from", *loaded, research::WriteMode::create); },
        "moved-from snapshot cannot publish an empty ledger");
    research::save_generated_source_provenance(snapshot, moved, research::WriteMode::verify);
}

void strict_schema(const fs::path& directory, const Fixture& fixture) {
    const auto input = directory / "strict"; fixture.save(input);
    const auto path = input / "source-provenance.json";
    const std::vector<std::pair<std::string, std::string>> cases{
        {"unsupported ledger version", changed(fixture.bytes, "\"source_provenance_version\":1", "\"source_provenance_version\":2")},
        {"unsupported generator version", changed(fixture.bytes, "\"source_lab_version\":1", "\"source_lab_version\":2")},
        {"unsupported transform version", changed(fixture.bytes, "\"source_transform_version\":1", "\"source_transform_version\":2")},
        {"duplicate top-level key", changed(fixture.bytes, "\"source_provenance_version\":1", "\"source_provenance_version\":1,\"source_\\u0070rovenance_version\":1")},
        {"duplicate nested key", changed(fixture.bytes, "\"width\":7", "\"width\":7,\"width\":7")},
        {"unknown top-level field", changed(fixture.bytes, "\"origins\":", "\"extra\":0,\"origins\":")},
        {"unknown origin field", changed(fixture.bytes, "\"recipe\":", "\"extra\":0,\"recipe\":")},
        {"unknown recipe field", changed(fixture.bytes, "\"pattern\":", "\"extra\":0,\"pattern\":")},
        {"unknown transform field", changed(fixture.bytes, "\"crop_x\":", "\"extra\":0,\"crop_x\":")},
        {"missing transform field", changed(fixture.bytes, ",\"channels\":\"luminance\"", "")},
        {"missing recipe field", changed(fixture.bytes, "\"width\":7,", "")},
        {"boolean is not an integer", changed(fixture.bytes, "\"width\":7", "\"width\":true")},
        {"fractional integer rejected", changed(fixture.bytes, "\"width\":7", "\"width\":7.0")},
        {"exponent integer rejected", changed(fixture.bytes, "\"width\":7", "\"width\":7e0")},
        {"negative zero integer rejected", changed(fixture.bytes, "\"crop_x\":1", "\"crop_x\":-0")},
        {"integer overflow rejected", changed(fixture.bytes, "\"width\":7", "\"width\":18446744073709551616")},
        {"invalid transform boolean", changed(fixture.bytes, "\"mirror_alternate\":true", "\"mirror_alternate\":1")},
        {"zero generator width", changed(fixture.bytes, "\"width\":7", "\"width\":0")},
        {"generator dimensions bounded", changed(fixture.bytes, "\"width\":7", "\"width\":4097")},
        {"invalid seed representation", changed(fixture.bytes, "0123456789abcdef", "123456789abcdef")},
        {"unrecognized source pattern", changed(fixture.bytes, "\"pattern\":\"noise\"", "\"pattern\":\"unknown\"")},
        {"unrecognized transform channels", changed(fixture.bytes, "\"channels\":\"luminance\"", "\"channels\":\"rgb\"")},
        {"unpaired Unicode surrogate", changed(fixture.bytes, "\"pattern\":\"noise\"", "\"pattern\":\"\\ud800\"")},
        {"invalid UTF-8", changed(fixture.bytes, "\"pattern\":\"noise\"", std::string{"\"pattern\":\""} + static_cast<char>(0xc0U) + static_cast<char>(0xafU) + "\"")},
        {"embedded NUL has no generator meaning", changed(fixture.bytes, "\"pattern\":\"noise\"", "\"pattern\":\"noise\\u0000\"")},
        {"digest cannot contain a path", changed(fixture.bytes, fixture.identities[0], "../outside")},
        {"digest cannot be uppercase", changed(fixture.bytes, fixture.identities[0], std::string(64U, 'A'))},
        {"wrong original transform identity", changed(fixture.bytes, "\"original_identity\":\"" + fixture.identities[0], "\"original_identity\":\"" + fixture.identities[1])},
        {"crop origin must be contained", changed(fixture.bytes, "\"crop_x\":1", "\"crop_x\":7")},
        {"crop extent must be contained", changed(fixture.bytes, "\"crop_width\":4", "\"crop_width\":7")},
        {"tile count positive", changed(fixture.bytes, "\"tiles_x\":2", "\"tiles_x\":0")},
        {"tile count bounded", changed(fixture.bytes, "\"tiles_y\":3", "\"tiles_y\":65")},
        {"empty origins array", ledger("")},
        {"nonobject root", "[]"},
        {"nonarray origins", "{\"source_provenance_version\":1,\"origins\":null}"},
        {"trailing JSON rejected", fixture.bytes + "{}"},
    };
    for (const auto& [name, bytes] : cases) {
        research::replace_checkpoint(path, bytes);
        rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, name);
    }
    // Legal Unicode escapes in known field values remain ordinary strict JSON;
    // their exact original bytes must not be replaced by a reserialization.
    const auto escaped = changed(fixture.bytes, "\"pattern\":\"noise\"", "\"pattern\":\"n\\u006fise\"");
    research::replace_checkpoint(path, escaped);
    const auto loaded = research::load_generated_source_provenance(input, fixture.bank);
    expect(loaded && loaded->ledger_bytes() == escaped, "valid Unicode escape preserved exactly after strict parsing");
    research::replace_checkpoint(path, fixture.bytes);
}

void replay_and_coverage(const fs::path& directory, const Fixture& fixture) {
    const auto input = directory / "replay"; fixture.save(input);
    const auto path = input / "source-provenance.json";
    for (const auto& bytes : {
        changed(fixture.bytes, "0123456789abcdef", "fedcba9876543210"),
        changed(fixture.bytes, "\"pattern\":\"noise\"", "\"pattern\":\"test-chart\""),
        changed(fixture.bytes, "\"crop_x\":1", "\"crop_x\":2"),
        changed(fixture.bytes, "\"mirror_alternate\":true", "\"mirror_alternate\":false"),
        changed(fixture.bytes, "\"transformed_identity\":\"" + fixture.transformed_identities[0],
            "\"transformed_identity\":\"" + fixture.transformed_identities[1]),
        changed(fixture.bytes, "\"output_width\":5", "\"output_width\":6"),
    }) {
        research::replace_checkpoint(path, bytes);
        rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); },
            "plausible recipe/transform metadata must actually reproduce its bound pixels");
    }
    research::replace_checkpoint(path, fixture.bytes);
    auto altered_bank = fixture.bank; altered_bank[0].bytes[0] ^= 1U;
    rejects([&] { (void)research::load_generated_source_provenance(input, altered_bank); }, "changed bank pixels cannot impersonate the transform result");
    auto extra_bank = fixture.bank; extra_bank.push_back(fixture.origins[0]);
    expect(research::load_generated_source_provenance(input, extra_bank).has_value(), "an origin may be sampled directly as well as transformed");
    auto extra = core::make_rgba8_image(5U, 3U);
    extra_bank.push_back(std::move(*extra.image));
    rejects([&] { (void)research::load_generated_source_provenance(input, extra_bank); }, "every normalized bank identity requires provenance coverage");
    rejects([&] { (void)research::load_generated_source_provenance(input, std::span<const core::ImageBuffer>{fixture.bank.data(), 1U}); },
        "every recorded transform must occur in the supplied bank");
    research::replace_checkpoint(path, ledger(fixture.records[0]));
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "incomplete ledger cannot drop another bank origin");
    research::replace_checkpoint(path, fixture.bytes);

    const auto origin_path = input / "origins" / (fixture.identities[0] + ".bmp");
    const auto original_bytes = research::encode_bmp(fixture.origins[0]);
    auto wrong_header = original_bytes; wrong_header[66U] ^= 1;
    research::replace_checkpoint(origin_path, wrong_header);
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "origin header must match the exact straight-alpha BITMAPV4 encoding");
    auto wrong_origin = fixture.origins[0]; wrong_origin.bytes[3] = 0U;
    research::replace_checkpoint(origin_path, research::encode_bmp(wrong_origin));
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "origin alpha belongs to its normalized identity and generator replay");
    research::replace_checkpoint(origin_path, original_bytes.substr(0U, original_bytes.size() - 1U));
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "truncated origin file rejected");
    research::replace_checkpoint(origin_path, original_bytes);
    fs::remove(origin_path);
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "missing origin file rejected");
    research::write_file(origin_path, original_bytes, research::WriteMode::create);
    research::write_file(input / "origins" / "untracked.bmp", "x", research::WriteMode::create);
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "origins namespace rejects untracked content");
    fs::remove(input / "origins" / "untracked.bmp");

    const auto direct = directory / "direct-origin";
    research::write_file(direct / "origins" / (fixture.identities[0] + ".bmp"), original_bytes, research::WriteMode::create);
    research::write_file(direct / "source-provenance.json", ledger(record(fixture.identities[0], fixture.recipes[0], "")), research::WriteMode::create);
    const std::array direct_bank{fixture.origins[0]};
    const auto direct_provenance = research::load_generated_source_provenance(direct, direct_bank);
    expect(direct_provenance.has_value(), "an untransformed generated origin needs no identity transform record");
    const auto full_provenance = research::load_generated_source_provenance(input, fixture.bank);
    expect(direct_provenance && full_provenance && !std::equal(direct_provenance->bank_identities().begin(), direct_provenance->bank_identities().end(),
        full_provenance->bank_identities().begin(), full_provenance->bank_identities().end()),
        "a valid provenance snapshot from another bank has a distinct binding; exporters can reject substitution without rereading files");
    rejects([&] { (void)research::load_generated_source_provenance(direct, fixture.bank); }, "unused origin cannot stand in for missing normalized source provenance");

    const auto repeated = directory / "repeated-origin";
    research::write_file(repeated / "origins" / (fixture.identities[0] + ".bmp"), original_bytes, research::WriteMode::create);
    const auto repeated_ledger = ledger(fixture.records[0] + ',' + fixture.records[0]);
    research::write_file(repeated / "source-provenance.json", repeated_ledger, research::WriteMode::create);
    const std::array repeated_bank{fixture.bank[0], fixture.bank[0]};
    const auto duplicate = research::load_generated_source_provenance(repeated, repeated_bank);
    expect(duplicate && duplicate->origins().size() == 1U && duplicate->bank_identities().size() == 1U &&
        duplicate->bank_identities().front() == fixture.transformed_identities[0] && duplicate->ledger_bytes() == repeated_ledger &&
        duplicate->encoded_bytes() == repeated_ledger.size() + original_bytes.size(),
        "repeated genuine recipes and bank references retain exact records while sharing one origin BMP");
}

void admission_and_absence(const fs::path& directory, const Fixture& fixture) {
    expect(!research::load_generated_source_provenance(directory / "absent", {}), "missing ledger remains valid for ordinary normalized-source inputs");
    const auto input = directory / "budgets"; fixture.save(input);
    const auto path = input / "source-provenance.json";
    const auto negative = [&](const std::string& bytes, const std::string& message, const std::string& detail = {}) {
        research::replace_checkpoint(path, bytes);
        rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, message, detail);
    };
    negative(fixture.bytes + std::string(research::kMaximumSourceProvenanceJsonBytes, ' '), "JSON byte ceiling checked before parsing", "ceiling");
    std::string many;
    for (std::size_t i = 0U; i < 65U; ++i) { if (i != 0U) many += ','; many += fixture.records[0]; }
    negative(ledger(many), "origin count ceiling checked before generation", "1..64");
    auto large_recipe = fixture.recipes[0]; large_recipe.width = 4096U; large_recipe.height = 4096U;
    const auto large_record = record(fixture.identities[0], large_recipe, "");
    negative(ledger(large_record + ',' + large_record + ',' + large_record), "origin work ceiling checked before allocating large images", "byte ceiling");
    many.clear();
    const auto ordinary_transform = core::serialize_source_transform(fixture.identities[0], fixture.transformed_identities[0], fixture.transforms[0]);
    for (std::size_t i = 0U; i < 257U; ++i) { if (i != 0U) many += ','; many += ordinary_transform; }
    negative(ledger(record(fixture.identities[0], fixture.recipes[0], many)), "total transform count ceiling checked before replay", "256-transform");
    auto large_transform = fixture.transforms[0]; large_transform.output_width = 4096U; large_transform.output_height = 4096U;
    const auto large_transform_text = core::serialize_source_transform(fixture.identities[0], fixture.transformed_identities[0], large_transform);
    many.clear();
    for (std::size_t i = 0U; i < 9U; ++i) { if (i != 0U) many += ','; many += large_transform_text; }
    negative(ledger(record(fixture.identities[0], fixture.recipes[0], many)), "transform work ceiling checked before allocating large outputs", "byte ceiling");
    research::replace_checkpoint(path, fixture.bytes);
    rejects([&] { (void)research::load_generated_source_provenance(input, {}); }, "present ledger requires a nonempty bank");
    const std::vector<core::ImageBuffer> too_many(65U, fixture.bank[0]);
    rejects([&] { (void)research::load_generated_source_provenance(input, too_many); }, "bank entry count bounded before hashing", "1..64");
    auto malformed = fixture.bank; ++malformed[0].row_stride;
    rejects([&] { (void)research::load_generated_source_provenance(input, malformed); }, "noncanonical bank rejected before replay");
}

void no_links(const fs::path& directory, const Fixture& fixture) {
#ifndef _WIN32
    const auto input = directory / "links"; fixture.save(input);
    const auto ledger_path = input / "source-provenance.json";
    fs::rename(ledger_path, input / "actual.json");
    fs::create_symlink(input / "actual.json", ledger_path);
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "ledger symlink rejected");
    fs::remove(ledger_path); fs::create_symlink(input / "missing.json", ledger_path);
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "dangling ledger symlink is an error, not absent provenance");
    fs::remove(ledger_path); fs::rename(input / "actual.json", ledger_path);
    const auto origin_path = input / "origins" / (fixture.identities[0] + ".bmp");
    fs::rename(origin_path, input / "actual.bmp"); fs::create_symlink(input / "actual.bmp", origin_path);
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "origin image symlink rejected");
    fs::remove(origin_path); fs::rename(input / "actual.bmp", origin_path);
    fs::rename(input / "origins", input / "actual-origins"); fs::create_directory_symlink(input / "actual-origins", input / "origins");
    rejects([&] { (void)research::load_generated_source_provenance(input, fixture.bank); }, "origins directory symlink rejected");
    fs::remove(input / "origins"); fs::rename(input / "actual-origins", input / "origins");
    const auto loaded = research::load_generated_source_provenance(input, fixture.bank);
    fs::create_directory_symlink(input, directory / "linked-root");
    rejects([&] { (void)research::load_generated_source_provenance(directory / "linked-root", fixture.bank); }, "bundle root symlink rejected");
    rejects([&] { research::save_generated_source_provenance(directory / "linked-root", *loaded, research::WriteMode::verify); }, "save/verify does not follow bundle root symlinks");
#else
    (void)directory; (void)fixture;
    std::cout << "SKIP: symlink creation tests require a portable unprivileged symlink capability\n";
#endif
}

void standalone_recipe_contract(const Fixture& fixture) {
    for (const auto pattern : core::generated_source_patterns()) {
        const core::GeneratedSourceSpec specification{std::string{pattern}, 9U, 7U, {0x123456789abcdef0ULL}};
        const auto generated = core::generate_source(specification);
        if (!generated.ok()) throw std::logic_error("standalone recipe fixture failed");
        research::validate_generated_source_recipe(core::serialize_generated_source_spec(specification), *generated.image);
    }
    const auto text = core::serialize_generated_source_spec(fixture.recipes[0]);
    research::validate_generated_source_recipe(text, fixture.origins[0]);
    research::validate_generated_source_recipe(changed(text, "\"noise\"", "\"n\\u006fise\""), fixture.origins[0]);
    for (const auto& bad : {
        changed(text, "\"source_lab_version\":1", "\"source_lab_version\":2"),
        changed(text, "\"width\":7", "\"width\":7,\"width\":7"),
        changed(text, "\"width\":7", "\"width\":7.0"),
        changed(text, "\"width\":7", "\"width\":true"),
        changed(text, "\"width\":7", "\"width\":7,\"extension\":0"),
        changed(text, "\"noise\"", "\"\\ud800\""),
        changed(text, "0123456789abcdef", "fedcba9876543210"),
        std::string{"{}"},
        text + std::string(research::kMaximumGeneratedSourceRecipeBytes, ' '),
    }) {
        rejects([&] { research::validate_generated_source_recipe(bad, fixture.origins[0]); }, "standalone generated recipe retains strict schema, Unicode, byte limit and actual replay");
    }
    auto changed_source = fixture.origins[0]; changed_source.bytes[3] = 0U;
    rejects([&] { research::validate_generated_source_recipe(text, changed_source); }, "standalone recipe must reproduce alpha as well as colour");
    changed_source = fixture.origins[0]; ++changed_source.row_stride;
    rejects([&] { research::validate_generated_source_recipe(text, changed_source); }, "standalone recipe rejects noncanonical normalized input");
    auto large = core::make_rgba8_image(4097U, 1U);
    if (!large.ok()) throw std::logic_error("large-width recipe fixture failed");
    rejects([&] { research::validate_generated_source_recipe(text, *large.image); }, "unsupported source dimensions fail before generation", "1..4096");
    auto declared_large = fixture.recipes[0]; declared_large.width = 4096U; declared_large.height = 4096U;
    const auto large_text = core::serialize_generated_source_spec(declared_large);
    rejects([&] { research::validate_generated_source_recipe(large_text, fixture.origins[0]); }, "mismatched large recipe dimensions fail before allocating its generated image", "dimensions differ");
}

}  // namespace

int main() {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = fs::temp_directory_path() / ("faultmine-source-provenance-" + std::to_string(nonce));
    try {
        fs::create_directory(directory);
        const Fixture fixture;
        roundtrip_and_publication(directory, fixture);
        strict_schema(directory, fixture);
        replay_and_coverage(directory, fixture);
        admission_and_absence(directory, fixture);
        no_links(directory, fixture);
        standalone_recipe_contract(fixture);
    } catch (const std::exception& error) { ++failures; std::cerr << "Unexpected error: " << error.what() << '\n'; }
    std::error_code ignored; fs::remove_all(directory, ignored);
    if (failures == 0) std::cout << "Generated source provenance, exact export, strict Unicode and bounded replay contracts passed\n";
    return failures == 0 ? 0 : 1;
}
