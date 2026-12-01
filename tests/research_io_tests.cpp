#include "faultmine/research_io.hpp"
#include "faultmine/fault_catalogue.hpp"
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
}
int main() {
    const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory=fs::temp_directory_path()/("faultmine-research-io-"+std::to_string(nonce));
    try { fs::create_directory(directory); bmp_contract(); files_and_bundle(directory); }
    catch (const std::exception& error) { ++failures; std::cerr<<error.what()<<'\n'; }
    std::error_code ignored; fs::remove_all(directory,ignored);
    if(failures==0) std::cout<<"Research bundle, collision, alpha and identity contracts passed\n";
    return failures==0 ? 0 : 1;
}
