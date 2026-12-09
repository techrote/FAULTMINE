#pragma once
#include "faultmine/image.hpp"
#include "faultmine/research_io.hpp"
#include "faultmine/sha256.hpp"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
namespace faultmine::foundry {
namespace fs=std::filesystem;
inline std::string display_path(const fs::path& path) {
    const auto utf8=path.u8string();return std::string(utf8.begin(),utf8.end());
}
inline std::string read(const fs::path& requested_path,std::size_t maximum=32U*1024U*1024U) {
    const auto path=research::filesystem_path(requested_path);
    const auto size=fs::file_size(path);if(size>maximum) throw std::runtime_error("foundry input exceeds byte ceiling: "+display_path(path));
    std::ifstream f(path,std::ios::binary);if(!f) throw std::runtime_error("cannot read "+display_path(path));
    std::string bytes(static_cast<std::size_t>(size),'\0');f.read(bytes.data(),static_cast<std::streamsize>(size));
    if(!f) throw std::runtime_error("short read: "+display_path(path));
    return bytes;
}
inline void save(const fs::path& requested_path,const std::string& bytes,bool resume,bool verify) {
    // Nested specimen stems can append '/' after an already extended Windows
    // root. Normalize the complete path immediately before filesystem access.
    const auto path=research::filesystem_path(requested_path);
    if(fs::exists(path)) {
        if(!resume&&!verify) throw std::runtime_error("refusing to overwrite "+display_path(path));
        if(read(path)!=bytes) throw std::runtime_error("existing output differs: "+display_path(path));
        return;
    }
    if(verify) throw std::runtime_error("missing verification file: "+display_path(path));
    fs::create_directories(path.parent_path());fs::path temporary=path;temporary+=fs::path{".tmp"};
    if(fs::exists(temporary)) throw std::runtime_error("incomplete temporary file; inspect before removing: "+display_path(temporary));
    std::ofstream f(temporary,std::ios::binary);f.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));f.close();
    if(!f) throw std::runtime_error("write failed: "+display_path(temporary));
    fs::rename(temporary,path);
}
inline void u32(std::string& out,std::uint32_t v) {for(unsigned i=0;i<4;++i) out.push_back(static_cast<char>((v>>(i*8))&255U));}
inline void u16(std::string& out,std::uint16_t v) {out.push_back(static_cast<char>(v&255U));out.push_back(static_cast<char>(v>>8U));}
inline std::uint32_t get32(const std::string& bytes,std::size_t at) {
    if(at>bytes.size()||bytes.size()-at<4) throw std::runtime_error("truncated BMP");
    std::uint32_t v=0;for(unsigned i=0;i<4;++i) v|=static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at+i]))<<(8U*i);return v;
}
inline std::string bmp(const core::ImageBuffer& image) {
    if(core::validate_canonical_image(image)||image.bytes.size()>16U*1024U*1024U) throw std::runtime_error("foundry image exceeds 4MP review ceiling");
    std::string out;out.reserve(image.bytes.size()+122);out+="BM";u32(out,static_cast<std::uint32_t>(image.bytes.size()+122));u32(out,0);u32(out,122);
    u32(out,108);u32(out,image.width);u32(out,image.height);u16(out,1);u16(out,32);u32(out,3);u32(out,static_cast<std::uint32_t>(image.bytes.size()));
    u32(out,2835);u32(out,2835);u32(out,0);u32(out,0);u32(out,0x00ff0000);u32(out,0x0000ff00);u32(out,0x000000ff);u32(out,0xff000000);u32(out,0x73524742);
    out.resize(122,'\0');
    for(std::uint32_t row=0;row<image.height;++row) for(std::uint32_t x=0;x<image.width;++x) {
        const auto offset=(static_cast<std::size_t>(image.height-1-row)*image.width+x)*4;
        out.push_back(static_cast<char>(image.bytes[offset+2]));out.push_back(static_cast<char>(image.bytes[offset+1]));out.push_back(static_cast<char>(image.bytes[offset]));out.push_back(static_cast<char>(image.bytes[offset+3]));
    }
    return out;
}
inline core::ImageBuffer load_own_bmp(const fs::path& path) {
    const auto bytes=read(path,16U*1024U*1024U+122);
    if(bytes.size()<122||bytes.substr(0,2)!="BM"||get32(bytes,10)!=122||get32(bytes,14)!=108||get32(bytes,30)!=3) throw std::runtime_error("cache is not a foundry RGBA BMP");
    const auto w=get32(bytes,18),h=get32(bytes,22);const auto count=core::canonical_rgba8_byte_size(w,h);
    if(!count||*count>16U*1024U*1024U||bytes.size()!=*count+122) throw std::runtime_error("invalid cache dimensions or length");
    auto result=core::make_rgba8_image(w,h);if(!result.ok()) throw std::runtime_error("cache allocation rejected");
    auto& image=*result.image;
    for(std::uint32_t row=0;row<h;++row) for(std::uint32_t x=0;x<w;++x) {
        const auto from=122+(static_cast<std::size_t>(row)*w+x)*4,to=(static_cast<std::size_t>(h-1-row)*w+x)*4;
        image.bytes[to]=static_cast<std::uint8_t>(bytes[from+2]);image.bytes[to+1]=static_cast<std::uint8_t>(bytes[from+1]);image.bytes[to+2]=static_cast<std::uint8_t>(bytes[from]);image.bytes[to+3]=static_cast<std::uint8_t>(bytes[from+3]);
    }
    if(bmp(image)!=bytes) throw std::runtime_error("noncanonical foundry BMP header or pixels");
    return image;
}
}
