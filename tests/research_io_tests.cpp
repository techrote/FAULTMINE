#include "faultmine/research_io.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/score_review.hpp"
#include "faultmine/temporal.hpp"
#include "tools/foundry_io.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace faultmine;
namespace fs = std::filesystem;
int failures{};
void expect(bool condition, const char* message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
template<class F> void rejects(F action, const char* message) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    expect(rejected, message);
}
core::ImageBuffer fixture() {
    auto result = core::make_rgba8_image(2U, 2U);
    result.image->bytes = {17U,34U,51U,0U, 68U,85U,102U,1U, 119U,136U,153U,127U, 170U,187U,204U,255U};
    return std::move(*result.image);
}
void bmp_contract() {
    const auto image = fixture();
    const auto encoded = research::encode_bmp(image);
    expect(encoded == foundry::bmp(image), "R1 and new bounded BMP adapters retain identical bytes");
    expect(encoded.size() == 138U, "2x2 BMP length is fixed");
    const std::array<unsigned char, 16> expected{153U,136U,119U,127U, 204U,187U,170U,255U, 51U,34U,17U,0U, 102U,85U,68U,1U};
    bool correct = true;
    for (std::size_t i = 0; i < expected.size(); ++i) correct = correct && static_cast<unsigned char>(encoded[122U+i]) == expected[i];
    expect(correct, "independent bottom-up BGRA and straight alpha fixture");
    expect(research::decode_bmp(encoded) == image, "RGBA including transparent RGB survives bundle storage");
    for (const auto offset : {2U, 6U, 10U, 14U, 18U, 22U, 26U, 28U, 30U, 34U, 38U, 54U, 66U, 70U, 100U}) {
        auto bad = encoded; bad[offset] ^= 1;
        rejects([&] { (void)research::decode_bmp(bad); }, "noncanonical header is rejected");
    }
    rejects([&] { (void)research::decode_bmp(encoded.substr(0U, encoded.size()-1U)); }, "truncated pixel payload rejected");
    rejects([&] { (void)research::decode_bmp(encoded + "x"); }, "trailing payload rejected");
    auto bad = encoded; for (std::size_t i=18U; i<26U; ++i) bad[i] = static_cast<char>(255U);
    rejects([&] { (void)research::decode_bmp(bad); }, "oversized signed dimensions rejected before allocation");
}
void files_and_bundle(const fs::path& directory) {
    const auto path = directory / fs::path{u8"témporel-色"} / "bytes.json";
    research::write_file(path, "first", research::WriteMode::create);
    expect(research::read_file(path, 5U) == "first", "Unicode path exact file read");
    research::write_file(path, "first", research::WriteMode::resume);
    research::write_file(path, "first", research::WriteMode::verify);
    rejects([&] { research::write_file(path,"first",research::WriteMode::create); }, "create refuses even identical existing output");
    rejects([&] { research::write_file(path,"other",research::WriteMode::resume); }, "resume refuses changed output");
    rejects([&] { (void)research::read_file(path,4U); }, "read ceiling checked before allocation");
    rejects([&] { research::write_file(directory/"absent","a",research::WriteMode::verify); }, "verify never creates missing files");
    research::replace_checkpoint(path,"second");
    expect(research::read_file(path,6U)=="second", "checkpoint replacement publishes complete bytes");
    fs::create_directory(directory/"interrupted.part");
    rejects([&] { research::write_file(directory/"interrupted","x",research::WriteMode::create); }, "partial writer reservation is not silently removed");
    expect(!fs::exists(directory/"interrupted"), "partial writer does not publish a final file");
    const auto original_directory=directory/"commit-failure";
    fs::create_directory(original_directory);
    research::write_file(original_directory/"keep","untouched",research::WriteMode::create);
    rejects([&]{research::replace_checkpoint(original_directory,"new payload");}, "commit failure after a complete temporary write is reported");
    expect(fs::is_directory(original_directory)&&research::read_file(original_directory/"keep",32U)=="untouched",
        "failed checkpoint commit preserves original directory and unrelated contents");
    auto failed_temporary=original_directory; failed_temporary += ".part";
    expect(!fs::exists(failed_temporary), "caught commit failure cleans only its owned temporary payload and empty reservation");
    expect(fs::is_directory(directory/"interrupted.part"), "unowned pre-existing stale reservation is still untouched");


    const auto image = fixture(); const auto registry = core::make_default_fault_registry();
    core::Score score; score.frame_count=3U;
    score.sources.push_back({core::source_identity_hex(image), image.width,image.height});
    score.keyframes.push_back({0U,core::Genome{},core::ScoreTransition::hold});
    const std::array sources{image}; const auto score_path=directory/"piece.fmscore";
    research::save_score_bundle(score_path,score,sources,registry);
    const auto loaded=research::load_score_bundle(score_path,registry);
    expect(core::serialize_canonical_score(loaded.score)==core::serialize_canonical_score(score), "strict score survives source bundle roundtrip");
    expect(loaded.sources==std::vector<core::ImageBuffer>{image}, "source identity and all RGBA bytes survive bundle roundtrip");
    research::save_score_bundle(directory/"second.fmscore",score,sources,registry);
    research::save_score_bundle(score_path,score,sources,registry,research::WriteMode::verify);
    const auto source_path=directory/"sources"/(score.sources.front().identity+".bmp");
    const auto saved=research::read_file(source_path,1024U);
    auto altered=image; altered.bytes[0]^=1U;
    research::replace_checkpoint(source_path,research::encode_bmp(altered));
    rejects([&] { (void)research::load_score_bundle(score_path,registry); }, "valid BMP with wrong normalized pixels cannot impersonate source identity");
    research::replace_checkpoint(source_path,saved);
    fs::remove(source_path);
    rejects([&] { (void)research::load_score_bundle(score_path,registry); }, "score cannot open without its identified source");
    research::write_file(source_path,saved,research::WriteMode::create);
#ifndef _WIN32
    const auto linked=directory/"linked.bmp"; fs::create_symlink(source_path,linked);
    rejects([&] { (void)research::load_bmp(linked); }, "bundle adapter refuses a symlink source");
    fs::rename(directory/"sources",directory/"actual-sources");
    fs::create_directory_symlink(directory/"actual-sources",directory/"sources");
    rejects([&] { (void)research::load_score_bundle(score_path,registry); }, "source bank cannot redirect through a directory symlink");
#endif
}

void manual_origins(const fs::path& directory) {
    const auto registry = core::make_default_fault_registry(); const auto image = fixture();
    const std::array sources{image};
    core::Genome first; first.root_seed = {7U};
    core::OperatorInstance feedback; feedback.type_id = core::kFaultFeedbackBlend; feedback.instance_id = {2U,3U};
    feedback.parameters["amount_256"] = std::uint64_t{0U}; first.operators.push_back(feedback);
    auto second = first; second.operators[0U].parameters["amount_256"] = std::uint64_t{256U};
    core::ScoreTrajectoryLayout layout; layout.frame_count = 3U; layout.keyframe_frames = {0U,2U};
    core::ScoreTrajectoryScene scene; scene.sources = {{core::source_identity_hex(image),image.width,image.height}};
    auto derived = core::make_morph_score_trajectory(first,second,registry.schema_registry(),{},layout,scene);
    if(!derived.ok()) throw std::runtime_error("manual origin fixture trajectory failed");
    const auto original_path = directory/"original.fmscore";
    research::save_score_bundle(original_path,*derived.score,sources,registry,research::WriteMode::create,&*derived.derivation);
    const auto original_score_bytes = research::read_file(original_path,core::kMaximumScoreJsonBytes);
    const auto original_proof_bytes = research::read_file(research::score_trajectory_path(original_path),core::kMaximumScoreTrajectoryJsonBytes);
    research::ManualScoreOrigin origin; origin.ordered_ancestors.push_back({*derived.score,*derived.derivation});
    auto child = *derived.score; child.keyframes.back().genome.operators[0U].parameters["amount_256"] = std::uint64_t{128U};
    const auto child_path = directory/fs::path{u8"edited-色.fmscore"};
    expect(!research::validate_manual_score_origin(child,origin,registry), "manual child retains a valid exact typed ancestor");
    research::save_score_bundle(child_path,child,sources,registry,research::WriteMode::create,nullptr,&origin);
    const auto loaded = research::load_score_bundle(child_path,registry);
    expect(loaded.manual_origin && !loaded.trajectory && loaded.manual_origin->ordered_ancestors.size()==1U &&
        loaded.manual_origin->ordered_ancestors.front().trajectory.has_value(), "edited child has manual origin while original typed proof stays attached only to its parent");
    expect(research::serialize_manual_score_origin(child,*loaded.manual_origin)==research::serialize_manual_score_origin(child,origin), "manual origin roundtrip retains ordered identities");
    expect(research::read_file(original_path,core::kMaximumScoreJsonBytes)==original_score_bytes &&
        research::read_file(research::score_trajectory_path(original_path),core::kMaximumScoreTrajectoryJsonBytes)==original_proof_bytes, "manual save never rewrites original score or trajectory");
    research::save_score_bundle(child_path,child,sources,registry,research::WriteMode::verify,nullptr,&origin);
    const auto receipt_path = research::manual_score_origin_path(child_path), parent_path = research::manual_score_parent_path(child_path,0U);
    const auto receipt = research::read_file(receipt_path,16384U), parent = research::read_file(parent_path,core::kMaximumScoreJsonBytes);
    const auto proof_path = research::score_trajectory_path(parent_path);
    const auto proof = research::read_file(proof_path,core::kMaximumScoreTrajectoryJsonBytes);
    research::replace_checkpoint(receipt_path,receipt+" ");
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "altered manual receipt is rejected");
    research::replace_checkpoint(receipt_path,receipt);
    auto changed_parent = *derived.score; changed_parent.frame_count = 4U;
    research::replace_checkpoint(parent_path,core::serialize_canonical_score(changed_parent));
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "changed parent cannot retain original binding or typed proof");
    research::replace_checkpoint(parent_path,parent);
    research::replace_checkpoint(proof_path,proof+" ");
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "altered parent trajectory bytes are rejected");
    research::replace_checkpoint(proof_path,proof);
    research::replace_checkpoint(receipt_path,"{\"parent_file\":\"../../outside.fmscore\"}\n");
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "receipt cannot redirect through an injected path");
    research::replace_checkpoint(receipt_path,receipt);
    fs::rename(parent_path,directory/"missing-parent");
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "missing manual parent is explicit");
    fs::rename(directory/"missing-parent",parent_path);
    research::replace_checkpoint(parent_path,std::string(core::kMaximumScoreJsonBytes+1U,'x'));
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "oversized manual parent is rejected before parsing");
    research::replace_checkpoint(parent_path,parent);
#ifndef _WIN32
    fs::rename(parent_path,directory/"real-parent");
    fs::create_symlink(directory/"real-parent",parent_path);
    rejects([&]{ (void)research::load_score_bundle(child_path,registry); }, "manual parent snapshot never follows a symlink");
    fs::remove(parent_path); fs::rename(directory/"real-parent",parent_path);
#endif
    auto duplicate = origin; duplicate.ordered_ancestors.push_back(origin.ordered_ancestors.front());
    expect(research::validate_manual_score_origin(child,duplicate,registry).has_value(), "duplicate manual ancestors rejected");
    auto cyclic = origin; cyclic.ordered_ancestors.push_back({child,std::nullopt});
    expect(research::validate_manual_score_origin(child,cyclic,registry).has_value(), "manual history cannot cycle back to its child");
    auto too_many = origin; too_many.ordered_ancestors.resize(9U,origin.ordered_ancestors.front());
    expect(research::validate_manual_score_origin(child,too_many,registry).has_value(), "ninth ancestor is rejected");
    auto changed_source_child = child; changed_source_child.sources[0U].identity = std::string(64U,'0');
    expect(research::validate_manual_score_origin(changed_source_child,origin,registry).has_value(), "manual fork cannot discard or relabel parent source identity");
    rejects([&]{research::save_score_bundle(directory/"invalid.fmscore",child,sources,registry,research::WriteMode::create,nullptr,&cyclic);}, "cyclic history cannot publish child");
    expect(!fs::exists(directory/"invalid.fmscore"), "invalid manual save leaves no discoverable child");
    rejects([&]{research::save_score_bundle(child_path,child,sources,registry,research::WriteMode::verify);}, "verification cannot silently omit existing manual lineage");
    fs::remove(child_path); fs::remove(receipt_path);
    research::save_score_bundle(child_path,child,sources,registry,research::WriteMode::resume,nullptr,&origin);
    expect(research::load_score_bundle(child_path,registry).manual_origin.has_value(), "interrupted parent-first publication resumes exactly");
    research::ManualScoreOrigin chain = origin;
    for(std::uint64_t value=1U;value<8U;++value) {
        auto ancestor = *derived.score; ancestor.keyframes.back().genome.operators[0U].parameters["amount_256"]=value;
        chain.ordered_ancestors.push_back({std::move(ancestor),std::nullopt});
    }
    auto eighth_child = *derived.score; eighth_child.keyframes.back().genome.operators[0U].parameters["amount_256"]=std::uint64_t{8U};
    const auto chain_path=directory/"eight.fmscore";
    research::save_score_bundle(chain_path,eighth_child,sources,registry,research::WriteMode::create,nullptr,&chain);
    expect(research::load_score_bundle(chain_path,registry).manual_origin->ordered_ancestors.size()==8U, "complete eight-ancestor chain reopens");
    research::write_file(research::manual_score_parent_path(chain_path,8U),parent,research::WriteMode::create);
    rejects([&]{(void)research::load_score_bundle(chain_path,registry);}, "extra ninth parent on disk is rejected");
    fs::remove(research::manual_score_parent_path(chain_path,8U));
    research::ScoreReviewRequest request; request.directory=directory/"review"; request.frame_begin=0U; request.frame_end_exclusive=3U; request.manual_origin=&origin;
    expect(research::export_score_review(child,sources,registry,request).ok(), "manual score exact sequence export includes origin");
    request.mode=research::WriteMode::verify;
    expect(research::export_score_review(child,sources,registry,request).ok(), "manual sequence verification rechecks parent receipts and canonical pixels");
    expect(research::load_score_bundle(request.directory/"piece.fmscore",registry).manual_origin.has_value(), "manual sequence is reopenable with durable ancestry");
    request.manual_origin=nullptr;
    expect(!research::export_score_review(child,sources,registry,request).ok(), "export verification rejects omitted manual history");
    const auto relocated=directory.parent_path()/fs::path{u8"relocated-色"};
    fs::copy(directory,relocated,fs::copy_options::recursive);
    expect(research::load_score_bundle(relocated/child_path.filename(),registry).manual_origin.has_value(), "manual history and exact sources survive relocation");
}
void physical_path_contract(const fs::path& directory) {
#ifdef _WIN32
    const auto logical = directory / fs::path{u8"long-path-λ-雪"} /
        std::string(96U, 'a') / std::string(96U, 'b') / std::string(64U, 'c') / "canonical.bmp";
    const auto native = research::filesystem_path(logical);
    expect(logical.native().size() > 320U, "long-path fixture exceeds MAX_PATH before its source filename");
    expect(native.native().starts_with(L"\\\\?\\"), "physical access uses explicit extended Unicode paths");
    expect(research::filesystem_path(native) == native, "extended physical paths are idempotent");
    const auto owned = research::filesystem_path(directory / fs::path{u8"long-path-λ-雪"});
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); }
    } cleanup{owned};
    fs::create_directories(native.parent_path());
    const auto image = fixture();
    const auto encoded = research::encode_bmp(image);
    research::write_file(logical, encoded, research::WriteMode::create);
    const auto before = fs::last_write_time(native);
    expect(research::read_file(logical, 1024U) == encoded, "unprefixed long logical input reads exact bytes");
    expect(research::load_bmp(logical) == image, "long Unicode source preserves every RGBA byte");
    research::write_file(logical, encoded, research::WriteMode::verify);
    expect(fs::last_write_time(native) == before, "long-path verification does not rewrite source");
    const auto foundry_path = native.parent_path() / fs::path{"macros/nested/reference.bmp"};
    const auto foundry_native = research::filesystem_path(foundry_path);
    expect(foundry_path.native().find(L'/') != std::wstring::npos &&
        foundry_native.native().find(L'/') == std::wstring::npos,
        "foundry regression appends non-native separators after an extended root");
    foundry::save(foundry_path, encoded, false, false);
    const auto foundry_before = fs::last_write_time(foundry_native);
    expect(foundry::read(foundry_path, 1024U) == encoded && foundry::load_own_bmp(foundry_path) == image,
        "foundry normalizes separators appended after an extended root before reading");
    foundry::save(foundry_path, encoded, true, false);
    foundry::save(foundry_path, encoded, false, true);
    expect(fs::last_write_time(foundry_native) == foundry_before,
        "foundry mixed-separator resume and verification preserve exact existing bytes");
    expect(research::filesystem_path(logical.parent_path() / "." / "unused" / ".." / logical.filename()) == native,
        "dot components are resolved before extended path access");
    expect(research::filesystem_path(fs::path{L"\\\\server\\share\\folder\\..\\file.bmp"}).native() ==
        L"\\\\?\\UNC\\server\\share\\file.bmp", "UNC extended syntax retains its server and share");
    rejects([] { (void)research::filesystem_path(fs::path{L"\\\\.\\PhysicalDrive0"}); },
        "device namespaces are not admitted as research files");
    rejects([] { (void)research::filesystem_path(fs::path{std::wstring{L"C:\\"} + std::wstring(32767U, L'x')}); },
        "extended-length limit is explicit rather than truncated");
#else
    const auto relative = fs::path{"unchanged"} / ".." / "logical";
    expect(research::filesystem_path(relative) == relative, "POSIX logical paths are unchanged");
    (void)directory;
#endif
}

}
int main() {
    const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory=fs::temp_directory_path()/("faultmine-research-io-"+std::to_string(nonce));
    try { fs::create_directory(directory); bmp_contract(); physical_path_contract(directory); files_and_bundle(directory); manual_origins(directory/"manual"); }
    catch (const std::exception& error) { ++failures; std::cerr<<error.what()<<'\n'; }
    std::error_code ignored; fs::remove_all(directory,ignored);
    if(failures==0) std::cout<<"Research bundle, collision, alpha and identity contracts passed\n";
    return failures==0 ? 0 : 1;
}
