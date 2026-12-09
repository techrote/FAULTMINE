#include "faultmine/research_io.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <memory>
#include <cerrno>
#include <set>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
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
struct TemporaryIdentity {
    std::uint64_t device{}, file{};
    bool valid{};
    bool operator==(const TemporaryIdentity&) const = default;
};
#ifdef _WIN32
TemporaryIdentity temporary_identity(const HANDLE handle) noexcept {
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(handle,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)!=0U) return {};
    return {info.dwVolumeSerialNumber,(static_cast<std::uint64_t>(info.nFileIndexHigh)<<32U)|info.nFileIndexLow,true};
}
TemporaryIdentity temporary_identity(const fs::path& path) noexcept {
    const auto handle=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE) return {};
    const auto identity=temporary_identity(handle); CloseHandle(handle); return identity;
}
#else
TemporaryIdentity temporary_identity(const int descriptor) noexcept {
    struct stat status{};
    if(::fstat(descriptor,&status)!=0) return {};
    return {static_cast<std::uint64_t>(status.st_dev),static_cast<std::uint64_t>(status.st_ino),true};
}
TemporaryIdentity temporary_identity(const fs::path& path) noexcept {
    struct stat status{};
    if(::lstat(path.c_str(),&status)!=0||S_ISLNK(status.st_mode)) return {};
    return {static_cast<std::uint64_t>(status.st_dev),static_cast<std::uint64_t>(status.st_ino),true};
}
#endif
struct OwnedTemporary {
    fs::path directory,payload;
    TemporaryIdentity directory_identity,payload_identity;
    bool owns_directory{},owns_payload{};
    explicit OwnedTemporary(fs::path path):directory(std::move(path)),payload(directory/"bytes") {}
    ~OwnedTemporary() {
        // Never recurse into a reservation or remove an unrelated injected
        // entry. Identity checks protect a replaced path; remove(directory)
        // succeeds only when it is still our directory and now empty.
        if(!owns_directory||!directory_identity.valid||temporary_identity(directory)!=directory_identity) return;
        std::error_code ignored;
        if(owns_payload&&payload_identity.valid&&temporary_identity(payload)==payload_identity) fs::remove(payload,ignored);
        if(temporary_identity(directory)==directory_identity) fs::remove(directory,ignored);
    }
    OwnedTemporary(const OwnedTemporary&)=delete;
    OwnedTemporary& operator=(const OwnedTemporary&)=delete;
};
std::unique_ptr<OwnedTemporary> write_temporary(const fs::path& path,const std::string_view bytes) {
    auto temporary=std::make_unique<OwnedTemporary>(path);
    reject_link(path);
    if(!fs::create_directory(path)) throw std::runtime_error("active writer or incomplete temporary directory; inspect before retrying: "+path_utf8(path));
    temporary->owns_directory=true; temporary->directory_identity=temporary_identity(path);
    if(!temporary->directory_identity.valid) throw std::runtime_error("could not identify owned temporary directory");
#ifdef _WIN32
    auto handle=CreateFileW(temporary->payload.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0U,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot exclusively create research temporary payload");
    temporary->owns_payload=true; temporary->payload_identity=temporary_identity(handle);
    try {
        if(!temporary->payload_identity.valid) throw std::runtime_error("could not identify owned temporary payload");
        std::size_t offset{};
        while(offset<bytes.size()) {
            const auto amount=static_cast<DWORD>(std::min<std::size_t>(bytes.size()-offset,std::numeric_limits<DWORD>::max()));
            DWORD written{};
            if(!WriteFile(handle,bytes.data()+offset,amount,&written,nullptr)||written==0U) throw std::runtime_error("research output write did not complete: "+path_utf8(path));
            offset+=written;
        }
        const auto closed=CloseHandle(handle); handle=INVALID_HANDLE_VALUE;
        if(!closed) throw std::runtime_error("research temporary payload close failed");
    } catch(...) { if(handle!=INVALID_HANDLE_VALUE) CloseHandle(handle); throw; }
#else
    auto descriptor=::open(temporary->payload.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0666);
    if(descriptor<0) throw std::runtime_error("cannot exclusively create research temporary payload");
    temporary->owns_payload=true; temporary->payload_identity=temporary_identity(descriptor);
    try {
        if(!temporary->payload_identity.valid) throw std::runtime_error("could not identify owned temporary payload");
        std::size_t offset{};
        while(offset<bytes.size()) {
            const auto amount=std::min<std::size_t>(bytes.size()-offset,static_cast<std::size_t>(std::numeric_limits<ssize_t>::max()));
            const auto written=::write(descriptor,bytes.data()+offset,amount);
            if(written<0&&errno==EINTR) continue;
            if(written<=0) throw std::runtime_error("research output write did not complete: "+path_utf8(path));
            offset+=static_cast<std::size_t>(written);
        }
        const auto closed=::close(descriptor); descriptor=-1;
        if(closed!=0) throw std::runtime_error("research temporary payload close failed");
    } catch(...) { if(descriptor>=0) ::close(descriptor); throw; }
#endif
    return temporary;
}
void parent_directory(const fs::path& path) {
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path());
}
}

std::filesystem::path filesystem_path(const std::filesystem::path& path) {
#ifdef _WIN32
    if (path.empty()) return path;
    const auto plain = [](std::wstring text) {
        std::replace(text.begin(), text.end(), L'/', L'\\');
        if (text.find(L'\0') != std::wstring::npos) throw std::runtime_error("research filesystem path contains a null character");
        if (text.starts_with(L"\\\\.\\") || text.starts_with(L"\\??\\"))
            throw std::runtime_error("research filesystem paths do not admit device namespaces");
        if (text.starts_with(L"\\\\?\\")) {
            if (text.size() >= 8U && (text[4U] == L'U' || text[4U] == L'u') &&
                (text[5U] == L'N' || text[5U] == L'n') && (text[6U] == L'C' || text[6U] == L'c') && text[7U] == L'\\')
                return std::wstring{L"\\\\"} + text.substr(8U);
            if (text.size() >= 7U && ((text[4U] >= L'A' && text[4U] <= L'Z') ||
                (text[4U] >= L'a' && text[4U] <= L'z')) && text[5U] == L':' && text[6U] == L'\\')
                return text.substr(4U);
            throw std::runtime_error("research filesystem paths require an absolute drive or UNC share");
        }
        return text;
    };
    auto absolute = std::filesystem::path{plain(path.native())};
    if (!absolute.is_absolute()) {
        const auto current = std::filesystem::path{plain(std::filesystem::current_path().native())};
        if (absolute.has_root_name()) {
            // Resolve only the short drive-relative prefix, never a long raw path.
            const auto drive = std::filesystem::absolute(absolute.root_name() / std::filesystem::path{L"."});
            absolute = std::filesystem::path{plain(drive.native())} / absolute.relative_path();
        } else if (absolute.has_root_directory()) absolute = current.root_name() / absolute;
        else absolute = current / absolute;
    }
    absolute = absolute.lexically_normal();
    absolute.make_preferred();
    auto text = absolute.native();
    if (!absolute.is_absolute()) throw std::runtime_error("could not resolve research filesystem path to an absolute drive or UNC share");
    if (text.starts_with(L"\\\\")) text = std::wstring{L"\\\\?\\UNC\\"} + text.substr(2U);
    else text = std::wstring{L"\\\\?\\"} + text;
    if (text.size() >= 32767U) throw std::runtime_error("research filesystem path exceeds the Windows extended-length Unicode limit");
    return std::filesystem::path{std::move(text)};
#else
    return path;
#endif
}

std::string path_utf8(const fs::path& path) {
    const auto text = path.u8string(); return {text.begin(), text.end()};
}

std::string read_file(const fs::path& requested_path, const std::size_t ceiling) {
    const auto path = filesystem_path(requested_path);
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

void write_file(const fs::path& requested_path, const std::string_view bytes, const WriteMode mode) {
    const auto path = filesystem_path(requested_path);
    reject_link(path);
    if (fs::exists(path)) {
        if (mode == WriteMode::create) throw std::runtime_error("refusing to overwrite research output: " + path_utf8(path));
        if (read_file(path, bytes.size()) != bytes) throw std::runtime_error("research output differs: " + path_utf8(path));
        return;
    }
    if (mode == WriteMode::verify) throw std::runtime_error("missing research verification file: " + path_utf8(path));
    parent_directory(path); auto temporary = path; temporary += ".part";
    const auto owned = write_temporary(temporary, bytes);
#ifdef _WIN32
    if (!MoveFileExW(owned->payload.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("research output commit failed without overwrite: " + path_utf8(path));
#else
    // link() publishes a complete file atomically and refuses a racing writer.
    fs::create_hard_link(owned->payload, path);
#endif
}


void replace_checkpoint(const fs::path& requested_path, const std::string_view bytes) {
    const auto path = filesystem_path(requested_path);
    reject_link(path); parent_directory(path); auto temporary = path; temporary += ".part";
    const auto owned = write_temporary(temporary, bytes);
#ifdef _WIN32
    if (!MoveFileExW(owned->payload.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("checkpoint replacement failed: " + path_utf8(path));
#else
    fs::rename(owned->payload, path);
#endif
}


fs::path score_trajectory_path(const fs::path& score_path) {
    auto result=score_path;
    result.replace_extension(".trajectory.json");
    return result;
}

fs::path manual_score_origin_path(const fs::path& score_path) {
    auto result = score_path; result.replace_extension(".manual-origin.json"); return result;
}
fs::path manual_score_parent_path(const fs::path& score_path, const std::size_t index) {
    // Index8 is probed only to reject an oversized/orphan chain.
    if(index > kMaximumManualScoreAncestors) throw std::runtime_error("manual score ancestor index exceeds its fixed bound");
    auto result = score_path; result.replace_extension(".manual-parent-" + std::to_string(index) + ".fmscore"); return result;
}
std::optional<std::string> validate_manual_score_origin(const core::Score& child,
    const ManualScoreOrigin& origin, const core::FaultRegistry& registry) {
    if(const auto error = core::validate_score(child, registry.schema_registry())) return error->path + ": " + error->message;
    if(origin.ordered_ancestors.empty() || origin.ordered_ancestors.size() > kMaximumManualScoreAncestors) return "manual score history requires one through eight ordered ancestors";
    std::set<std::string> identities{core::score_identity_hex(child)};
    std::size_t bytes{};
    const core::Score* previous = nullptr;
    for(const auto& ancestor : origin.ordered_ancestors) {
        if(const auto error = core::validate_score(ancestor.score, registry.schema_registry())) return error->path + ": " + error->message;
        if(!identities.insert(core::score_identity_hex(ancestor.score)).second) return "manual score history repeats an identity or cycles back to its child";
        if(previous && (previous->sources.size() > ancestor.score.sources.size() ||
            !std::equal(previous->sources.begin(), previous->sources.end(), ancestor.score.sources.begin()))) return "manual continuation lost or reordered an ancestor's identified source bank";
        const auto score_bytes = core::serialize_canonical_score(ancestor.score).size();
        if(score_bytes > kMaximumManualScoreOriginBytes - bytes) return "manual score history exceeds its 16 MiB document/proof ceiling";
        bytes += score_bytes;
        if(ancestor.trajectory) {
            if(const auto error = core::validate_score_trajectory(ancestor.score, *ancestor.trajectory, registry.schema_registry())) return error->path + ": " + error->message;
            const auto proof_bytes = core::serialize_canonical_score_trajectory(*ancestor.trajectory).size();
            if(proof_bytes > kMaximumManualScoreOriginBytes - bytes) return "manual score history exceeds its 16 MiB document/proof ceiling";
            bytes += proof_bytes;
        }
        previous = &ancestor.score;
    }
    if(previous->sources.size() > child.sources.size() || !std::equal(previous->sources.begin(), previous->sources.end(), child.sources.begin())) return "manual child does not retain its parent's exact source bank";
    return std::nullopt;
}
std::string serialize_manual_score_origin(const core::Score& child, const ManualScoreOrigin& origin) {
    if(origin.ordered_ancestors.empty() || origin.ordered_ancestors.size() > kMaximumManualScoreAncestors) throw std::runtime_error("manual score history count is outside its bound");
    std::string text = "{\"format\":\"faultmine-manual-score-origin\",\"version\":1,\"child_score_identity\":\"" + core::score_identity_hex(child) + "\",\"ordered_ancestors\":[";
    for(std::size_t index = 0U; index < origin.ordered_ancestors.size(); ++index) {
        if(index) text += ',';
        const auto& ancestor = origin.ordered_ancestors[index];
        text += "{\"index\":" + std::to_string(index) + ",\"score_identity\":\"" + core::score_identity_hex(ancestor.score) + "\",\"trajectory_identity\":";
        text += ancestor.trajectory ? "\"" + core::score_trajectory_identity_hex(*ancestor.trajectory) + "\"}" : "null}";
    }
    text += "]}\n"; return text;
}
std::size_t manual_score_origin_payload_bytes(const core::Score& child, const ManualScoreOrigin& origin) {
    if(origin.ordered_ancestors.size() > kMaximumManualScoreAncestors) throw std::runtime_error("manual score history count is outside its bound");
    auto bytes = serialize_manual_score_origin(child, origin).size();
    for(const auto& ancestor : origin.ordered_ancestors) {
        bytes += core::serialize_canonical_score(ancestor.score).size();
        if(ancestor.trajectory) bytes += core::serialize_canonical_score_trajectory(*ancestor.trajectory).size();
    }
    return bytes;
}
namespace {
bool manual_entry_exists(const fs::path& path) { return fs::symlink_status(path).type() != fs::file_type::not_found; }
bool has_manual_companions(const fs::path& score_path) {
    if(manual_entry_exists(manual_score_origin_path(score_path))) return true;
    for(std::size_t index = 0U; index <= kMaximumManualScoreAncestors; ++index) {
        const auto parent = manual_score_parent_path(score_path, index);
        if(manual_entry_exists(parent) || manual_entry_exists(score_trajectory_path(parent))) return true;
    }
    return false;
}
std::optional<ManualScoreOrigin> load_manual_origin(const fs::path& score_path,
    const core::Score& child, const core::FaultRegistry& registry) {
    const auto receipt_path = manual_score_origin_path(score_path);
    if(!manual_entry_exists(receipt_path)) {
        if(has_manual_companions(score_path)) throw std::runtime_error("manual parent snapshot has no child-bound receipt");
        return std::nullopt;
    }
    const auto receipt = read_file(receipt_path, 16384U);
    ManualScoreOrigin origin; std::size_t bytes{}; bool gap = false;
    for(std::size_t index = 0U; index <= kMaximumManualScoreAncestors; ++index) {
        const auto path = manual_score_parent_path(score_path, index), proof_path = score_trajectory_path(path);
        const bool has_parent = manual_entry_exists(path), has_proof = manual_entry_exists(proof_path);
        if(!has_parent) {
            if(has_proof) throw std::runtime_error("manual parent proof has no parent score");
            gap = true; continue;
        }
        if(gap || index == kMaximumManualScoreAncestors) throw std::runtime_error("manual parent snapshots must be contiguous and at most eight");
        const auto parent_text = read_file(path, std::min(core::kMaximumScoreJsonBytes, kMaximumManualScoreOriginBytes - bytes));
        bytes += parent_text.size();
        auto parsed = core::parse_score(parent_text, registry.schema_registry());
        if(!parsed.ok() || core::serialize_canonical_score(*parsed.score) != parent_text) throw std::runtime_error("manual parent is not an exact canonical score snapshot");
        ManualScoreAncestor ancestor; ancestor.score = std::move(*parsed.score);
        if(has_proof) {
            const auto proof_text = read_file(proof_path, std::min(core::kMaximumScoreTrajectoryJsonBytes, kMaximumManualScoreOriginBytes - bytes));
            bytes += proof_text.size();
            auto proof = core::parse_score_trajectory(proof_text, ancestor.score, registry.schema_registry());
            if(!proof.ok() || core::serialize_canonical_score_trajectory(*proof.derivation) != proof_text) throw std::runtime_error("manual ancestor trajectory is not its exact retained proof");
            ancestor.trajectory = std::move(*proof.derivation);
        }
        origin.ordered_ancestors.push_back(std::move(ancestor));
    }
    if(const auto error = validate_manual_score_origin(child, origin, registry)) throw std::runtime_error(*error);
    if(receipt != serialize_manual_score_origin(child, origin)) throw std::runtime_error("manual origin receipt differs from child/ordered-parent/proof identities");
    return origin;
}
void preflight_manual_origin(const fs::path& score_path, const core::Score& child,
    const ManualScoreOrigin* origin, const core::FaultRegistry& registry, const WriteMode mode) {
    if(!origin) {
        if(has_manual_companions(score_path)) throw std::runtime_error("destination contains manual provenance absent from this score save");
        return;
    }
    if(const auto error = validate_manual_score_origin(child, *origin, registry)) throw std::runtime_error(*error);
    const auto compare = [&](const fs::path& path, const std::string& expected, const std::size_t limit) {
        if(manual_entry_exists(path)) {
            if(mode == WriteMode::create) throw std::runtime_error("refusing to overwrite manual score provenance");
            if(read_file(path, limit) != expected) throw std::runtime_error("retained manual score provenance differs");
        } else if(mode == WriteMode::verify) throw std::runtime_error("missing manual score provenance");
    };
    compare(manual_score_origin_path(score_path), serialize_manual_score_origin(child, *origin), 16384U);
    for(std::size_t index = 0U; index <= kMaximumManualScoreAncestors; ++index) {
        const auto path = manual_score_parent_path(score_path, index), proof_path = score_trajectory_path(path);
        if(index >= origin->ordered_ancestors.size()) {
            if(manual_entry_exists(path) || manual_entry_exists(proof_path)) throw std::runtime_error("unrelated or excess manual ancestor at destination");
            continue;
        }
        const auto& ancestor = origin->ordered_ancestors[index];
        compare(path, core::serialize_canonical_score(ancestor.score), core::kMaximumScoreJsonBytes);
        if(ancestor.trajectory) compare(proof_path, core::serialize_canonical_score_trajectory(*ancestor.trajectory), core::kMaximumScoreTrajectoryJsonBytes);
        else if(manual_entry_exists(proof_path)) throw std::runtime_error("unrelated typed proof attached to manual ancestor");
    }
}
void save_manual_origin(const fs::path& score_path, const core::Score& child,
    const ManualScoreOrigin& origin, const WriteMode mode) {
    for(std::size_t index = 0U; index < origin.ordered_ancestors.size(); ++index) {
        const auto& ancestor = origin.ordered_ancestors[index]; const auto path = manual_score_parent_path(score_path, index);
        if(ancestor.trajectory) write_file(score_trajectory_path(path), core::serialize_canonical_score_trajectory(*ancestor.trajectory), mode);
        write_file(path, core::serialize_canonical_score(ancestor.score), mode);
    }
    write_file(manual_score_origin_path(score_path), serialize_manual_score_origin(child, origin), mode);
}
} // namespace

ScoreBundle load_score_bundle(const fs::path& requested_score_path, const core::FaultRegistry& registry) {
    const auto score_path = filesystem_path(requested_score_path);
    auto parsed = core::parse_score(read_file(score_path, core::kMaximumScoreJsonBytes), registry.schema_registry());
    if (!parsed.ok()) throw std::runtime_error("invalid score: " + (parsed.error ? parsed.error->path + ": " + parsed.error->message : "parse failed"));
    ScoreBundle bundle; bundle.score = std::move(*parsed.score); bundle.score_path = requested_score_path;
    const auto derivation_path=score_trajectory_path(score_path);
    if(fs::symlink_status(derivation_path).type()!=fs::file_type::not_found) {
        auto derivation=core::parse_score_trajectory(read_file(derivation_path,core::kMaximumScoreTrajectoryJsonBytes),bundle.score,registry.schema_registry());
        if(!derivation.ok()) throw std::runtime_error("invalid score trajectory derivation: "+(derivation.error?derivation.error->path+": "+derivation.error->message:"parse failed"));
        bundle.trajectory=std::move(*derivation.derivation);
    }
    bundle.manual_origin = load_manual_origin(score_path, bundle.score, registry);
    if(bundle.manual_origin && bundle.trajectory) throw std::runtime_error("manual score child cannot claim an unchanged typed trajectory");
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

void save_score_bundle(const fs::path& requested_score_path, const core::Score& score,
    const std::span<const core::ImageBuffer> sources, const core::FaultRegistry& registry, const WriteMode mode,
    const core::ScoreTrajectoryDerivation* trajectory, const ManualScoreOrigin* manual_origin) {
    const auto score_path = filesystem_path(requested_score_path);
    if (const auto error = core::validate_score(score, registry.schema_registry())) throw std::runtime_error(error->path + ": " + error->message);
    if (const auto error = core::validate_score_sources(score, sources)) throw std::runtime_error(error->path + ": " + error->message);
    for (const auto& source : sources) if (source.bytes.size() > kMaximumBmpBytes) throw std::runtime_error("score source exceeds 64 MiB bundle image ceiling");
    reject_link(score_path);
    if (mode == WriteMode::create && fs::exists(score_path)) throw std::runtime_error("refusing to overwrite score: " + path_utf8(score_path));
    if(trajectory && manual_origin) throw std::runtime_error("manual score child cannot claim an unchanged typed trajectory");
    preflight_manual_origin(score_path, score, manual_origin, registry, mode);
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
    if(manual_origin) save_manual_origin(score_path, score, *manual_origin, mode);
    write_file(score_path, core::serialize_canonical_score(score), mode);
}

}  // namespace faultmine::research
