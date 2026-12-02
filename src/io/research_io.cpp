#include "faultmine/research_io.hpp"

#include <array>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace faultmine::research {
namespace {
namespace fs = std::filesystem;
void put32(std::string& out, const std::uint32_t value) {
    for (unsigned shift = 0; shift < 32U; shift += 8U) out.push_back(static_cast<char>((value >> shift) & 255U));
}
void put16(std::string& out, const std::uint16_t value) {
    out.push_back(static_cast<char>(value & 255U)); out.push_back(static_cast<char>(value >> 8U));
}
std::uint32_t get32(const std::string_view bytes, const std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4U) throw std::runtime_error("truncated research BMP");
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4U; ++i) value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + i])) << (8U * i);
    return value;
}
void reject_link(const fs::path& path) {
    if (fs::is_symlink(fs::symlink_status(path))) throw std::runtime_error("research bundle does not follow symbolic links: " + path_utf8(path));
}
fs::path write_temporary(const fs::path& temporary, const std::string_view bytes) {
    reject_link(temporary);
    if (!fs::create_directory(temporary)) throw std::runtime_error("active writer or incomplete temporary directory; inspect before retrying: " + path_utf8(temporary));
    const auto payload = temporary / "bytes";
    std::ofstream file(payload, std::ios::binary);
    if (!file) throw std::runtime_error("cannot create research output: " + path_utf8(payload));
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())); file.close();
    if (!file) throw std::runtime_error("research output write did not complete: " + path_utf8(temporary));
    return payload;
}
void parent_directory(const fs::path& path) {
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path());
}
}

std::string path_utf8(const fs::path& path) {
    const auto text = path.u8string(); return {text.begin(), text.end()};
}

std::string read_file(const fs::path& path, const std::size_t ceiling) {
    reject_link(path);
    const auto size = fs::file_size(path);
    if (size > ceiling || size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
        throw std::runtime_error("research input exceeds its byte ceiling: " + path_utf8(path));
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open research input: " + path_utf8(path));
    std::string bytes(static_cast<std::size_t>(size), '\0');
    file.read(bytes.data(), static_cast<std::streamsize>(size));
    if (!file || file.peek() != std::char_traits<char>::eof()) throw std::runtime_error("research input changed or was truncated while reading: " + path_utf8(path));
    return bytes;
}

std::string encode_bmp(const core::ImageBuffer& image) {
    if (core::validate_canonical_image(image) || image.bytes.size() > kMaximumBmpBytes) throw std::runtime_error("research BMP requires valid RGBA8 within 64 MiB");
    std::string out; out.reserve(image.bytes.size() + 122U); out += "BM";
    put32(out, static_cast<std::uint32_t>(image.bytes.size() + 122U)); put32(out, 0U); put32(out, 122U);
    put32(out, 108U); put32(out, image.width); put32(out, image.height); put16(out, 1U); put16(out, 32U);
    put32(out, 3U); put32(out, static_cast<std::uint32_t>(image.bytes.size())); put32(out, 2835U); put32(out, 2835U);
    put32(out, 0U); put32(out, 0U); put32(out, 0x00ff0000U); put32(out, 0x0000ff00U); put32(out, 0x000000ffU); put32(out, 0xff000000U); put32(out, 0x73524742U);
    out.resize(122U, '\0');
    for (std::uint32_t row = 0; row < image.height; ++row) for (std::uint32_t x = 0; x < image.width; ++x) {
        const auto at = (static_cast<std::size_t>(image.height - 1U - row) * image.width + x) * 4U;
        for (const auto channel : {2U, 1U, 0U, 3U}) out.push_back(static_cast<char>(image.bytes[at + channel]));
    }
    return out;
}

core::ImageBuffer decode_bmp(const std::string_view bytes) {
    if (bytes.size() < 122U || bytes.size() > kMaximumBmpBytes + 122U || bytes.substr(0U, 2U) != "BM" || get32(bytes, 10U) != 122U || get32(bytes, 14U) != 108U) {
        throw std::runtime_error("source is not a bounded research RGBA BITMAPV4 file");
    }
    const auto width = get32(bytes, 18U), height = get32(bytes, 22U);
    const auto count = core::canonical_rgba8_byte_size(width, height);
    if (!count || *count > kMaximumBmpBytes || bytes.size() != *count + 122U) throw std::runtime_error("research BMP dimensions or length are invalid");
    auto created = core::make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error("research BMP allocation rejected");
    auto& image = *created.image;
    for (std::uint32_t row = 0; row < height; ++row) for (std::uint32_t x = 0; x < width; ++x) {
        const auto from = 122U + (static_cast<std::size_t>(row) * width + x) * 4U;
        const auto to = (static_cast<std::size_t>(height - 1U - row) * width + x) * 4U;
        image.bytes[to] = static_cast<std::uint8_t>(bytes[from + 2U]); image.bytes[to + 1U] = static_cast<std::uint8_t>(bytes[from + 1U]);
        image.bytes[to + 2U] = static_cast<std::uint8_t>(bytes[from]); image.bytes[to + 3U] = static_cast<std::uint8_t>(bytes[from + 3U]);
    }
    if (encode_bmp(image) != bytes) throw std::runtime_error("research BMP header or encoding is noncanonical");
    return std::move(image);
}

core::ImageBuffer load_bmp(const fs::path& path) { return decode_bmp(read_file(path, kMaximumBmpBytes + 122U)); }

void write_file(const fs::path& path, const std::string_view bytes, const WriteMode mode) {
    reject_link(path);
    if (fs::exists(path)) {
        if (mode == WriteMode::create) throw std::runtime_error("refusing to overwrite research output: " + path_utf8(path));
        if (read_file(path, bytes.size()) != bytes) throw std::runtime_error("research output differs: " + path_utf8(path));
        return;
    }
    if (mode == WriteMode::verify) throw std::runtime_error("missing research verification file: " + path_utf8(path));
    parent_directory(path); auto temporary = path; temporary += ".part";
    const auto payload = write_temporary(temporary, bytes);
#ifdef _WIN32
    if (!MoveFileExW(payload.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("research output commit failed without overwrite: " + path_utf8(path));
#else
    // link() publishes a complete file atomically and refuses a racing writer.
    fs::create_hard_link(payload, path); fs::remove(payload);
#endif
    fs::remove(temporary);
}

void replace_checkpoint(const fs::path& path, const std::string_view bytes) {
    reject_link(path); parent_directory(path); auto temporary = path; temporary += ".part";
    const auto payload = write_temporary(temporary, bytes);
#ifdef _WIN32
    if (!MoveFileExW(payload.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("checkpoint replacement failed: " + path_utf8(path));
#else
    fs::rename(payload, path);
#endif
    fs::remove(temporary);
}

fs::path score_trajectory_path(const fs::path& score_path) {
    auto result=score_path;
    result.replace_extension(".trajectory.json");
    return result;
}

ScoreBundle load_score_bundle(const fs::path& score_path, const core::FaultRegistry& registry) {
    auto parsed = core::parse_score(read_file(score_path, core::kMaximumScoreJsonBytes), registry.schema_registry());
    if (!parsed.ok()) throw std::runtime_error("invalid score: " + (parsed.error ? parsed.error->path + ": " + parsed.error->message : "parse failed"));
    ScoreBundle bundle; bundle.score = std::move(*parsed.score); bundle.score_path = score_path;
    const auto derivation_path=score_trajectory_path(score_path);
    if(fs::symlink_status(derivation_path).type()!=fs::file_type::not_found) {
        auto derivation=core::parse_score_trajectory(read_file(derivation_path,core::kMaximumScoreTrajectoryJsonBytes),bundle.score,registry.schema_registry());
        if(!derivation.ok()) throw std::runtime_error("invalid score trajectory derivation: "+(derivation.error?derivation.error->path+": "+derivation.error->message:"parse failed"));
        bundle.trajectory=std::move(*derivation.derivation);
    }
    const auto directory = score_path.parent_path() / "sources"; reject_link(directory);
    std::size_t total = 0U;
    for (const auto& source : bundle.score.sources) {
        const auto required = core::canonical_rgba8_byte_size(source.width, source.height);
        if (!required || *required > kMaximumBmpBytes || *required > core::kMaximumScoreSourceBytes - total) throw std::runtime_error("score source bank exceeds research bundle memory ceiling");
        total += *required;
    }
    bundle.sources.reserve(bundle.score.sources.size());
    for (const auto& source : bundle.score.sources) bundle.sources.push_back(load_bmp(directory / (source.identity + ".bmp")));
    if (const auto error = core::validate_score_sources(bundle.score, bundle.sources)) throw std::runtime_error(error->path + ": " + error->message);
    return bundle;
}

void save_score_bundle(const fs::path& score_path, const core::Score& score,
    const std::span<const core::ImageBuffer> sources, const core::FaultRegistry& registry, const WriteMode mode,
    const core::ScoreTrajectoryDerivation* trajectory) {
    if (const auto error = core::validate_score(score, registry.schema_registry())) throw std::runtime_error(error->path + ": " + error->message);
    if (const auto error = core::validate_score_sources(score, sources)) throw std::runtime_error(error->path + ": " + error->message);
    for (const auto& source : sources) if (source.bytes.size() > kMaximumBmpBytes) throw std::runtime_error("score source exceeds 64 MiB bundle image ceiling");
    reject_link(score_path);
    if (mode == WriteMode::create && fs::exists(score_path)) throw std::runtime_error("refusing to overwrite score: " + path_utf8(score_path));
    const auto derivation_path=score_trajectory_path(score_path);
    std::string derivation_bytes;
    if(trajectory) {
        if(const auto error=core::validate_score_trajectory(score,*trajectory,registry.schema_registry())) throw std::runtime_error(error->path+": "+error->message);
        derivation_bytes=core::serialize_canonical_score_trajectory(*trajectory);
        if(fs::symlink_status(derivation_path).type()!=fs::file_type::not_found) {
            if(mode==WriteMode::create) throw std::runtime_error("refusing to overwrite score trajectory derivation");
            if(read_file(derivation_path,core::kMaximumScoreTrajectoryJsonBytes)!=derivation_bytes) throw std::runtime_error("retained trajectory derivation differs from the requested score");
        }
    } else if(fs::symlink_status(derivation_path).type()!=fs::file_type::not_found) throw std::runtime_error("score output contains an unrelated trajectory derivation");
    const auto source_directory = score_path.parent_path() / "sources";
    reject_link(source_directory);
    // Persist sources first, then the score that makes the bundle discoverable.
    std::set<std::string> written;
    for (std::size_t i = 0; i < sources.size(); ++i) {
        if (!written.insert(score.sources[i].identity).second) continue;
        write_file(source_directory / (score.sources[i].identity + ".bmp"), encode_bmp(sources[i]), mode == WriteMode::create ? WriteMode::resume : mode);
    }
    if(trajectory) write_file(derivation_path,derivation_bytes,mode);
    write_file(score_path, core::serialize_canonical_score(score), mode);
}

}  // namespace faultmine::research
