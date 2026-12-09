#pragma once
#include "faultmine/research_io.hpp"
#include "faultmine/genome.hpp"
#include "core/json.hpp"
#ifdef FAULTMINE_NATIVE_WIC
#include "faultmine/wic_io.hpp"
#endif
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace faultmine::research::cli {
namespace fs=std::filesystem;
inline std::uint64_t number(const std::string_view text,const std::uint64_t maximum=std::numeric_limits<std::uint64_t>::max()) {
    std::uint64_t value{}; const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(text.empty()||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||value>maximum) throw std::runtime_error("invalid or excessive unsigned integer: "+std::string{text});
    return value;
}
inline std::string quote(const std::string_view text) { return "\""+core::json::escape_string(text)+"\""; }
inline std::string script_json(const std::string_view text) {
    std::string result; result.reserve(text.size());
    for(char c:text) { if(c=='<') result+="\\u003c"; else if(c=='>') result+="\\u003e"; else if(c=='&') result+="\\u0026"; else result.push_back(c); }
    return result;
}
inline core::Genome load_genome(const fs::path& path,const core::OperatorRegistry& registry) {
    const auto result=core::parse_genome(read_file(path,4U*1024U*1024U),registry);
    if(!result.ok()) throw std::runtime_error("invalid genome: "+path_utf8(path));
    return *result.genome;
}
inline core::ImageBuffer load_source(const fs::path& path) {
#ifdef FAULTMINE_NATIVE_WIC
    auto loaded=io::load_wic_image(filesystem_path(path));
    if(!loaded.ok()) throw std::runtime_error("source normalization failed: "+path_utf8(path));
    if(loaded.source->image.bytes.size()>kMaximumBmpBytes) throw std::runtime_error("normalized source exceeds 64 MiB research ceiling");
    return std::move(loaded.source->image);
#else
    return load_bmp(path);
#endif
}
inline std::string padded(const std::uint64_t value,const std::size_t width=6U) {
    auto result=std::to_string(value); if(result.size()<width) result.insert(0U,width-result.size(),'0'); return result;
}
// Atomic directory reservation serializes writers of an output campaign.
class OutputLease {
public:
    explicit OutputLease(const fs::path& directory) : path_(filesystem_path(directory)/".faultmine-writing") {
        fs::create_directories(path_.parent_path());
        if(!fs::create_directory(path_)) throw std::runtime_error("output has an active writer or interrupted lease: "+path_utf8(path_));
    }
    ~OutputLease() { std::error_code ignored; fs::remove(path_,ignored); }
    OutputLease(const OutputLease&)=delete;
    OutputLease& operator=(const OutputLease&)=delete;
private: fs::path path_;
};
template<class Character> std::vector<fs::path> arguments(int count,Character** values) {
    std::vector<fs::path> result; for(int i=1;i<count;++i) result.emplace_back(values[i]); return result;
}
}
