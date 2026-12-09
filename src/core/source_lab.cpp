#include "faultmine/source_lab.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <locale>
#include <sstream>
namespace faultmine::core {
namespace {
using Pixel=std::array<std::uint8_t,4>;
ImageCreateResult failure(std::string message) {return {std::nullopt,ImageError{ImageErrorCode::invalid_dimensions,std::move(message)}};}
bool size_ok(std::uint32_t w,std::uint32_t h) {return w>0&&h>0&&w<=4096&&h<=4096;}
std::uint8_t luma(const std::uint8_t* p) {return static_cast<std::uint8_t>((54U*p[0]+183U*p[1]+19U*p[2]+128U)>>8U);}
Pixel pattern_pixel(const GeneratedSourceSpec& s,std::uint32_t x,std::uint32_t y) {
    // Fixed integer drafting plane: no libm, external assets or display state.
    const auto u=static_cast<std::int64_t>(static_cast<std::uint64_t>(x)*1024/s.width);
    const auto v=static_cast<std::int64_t>(static_cast<std::uint64_t>(y)*768/s.height);
    const auto dx=u-512,dy=v-384,r2=dx*dx+dy*dy;
    const auto key=mix64(s.seed.value^(static_cast<std::uint64_t>(x)<<32U)^y);
    if(s.pattern=="noise") return {static_cast<std::uint8_t>(key),static_cast<std::uint8_t>(key>>8U),static_cast<std::uint8_t>(key>>16U),255};
    if(s.pattern=="test-chart") {
        constexpr std::array<Pixel,8> bars{{{235,235,235,255},{230,210,40,255},{40,210,215,255},{40,195,80,255},{220,55,180,255},{215,55,40,255},{45,65,210,255},{16,20,27,255}}};
        if(v<384) return bars[std::min<std::size_t>(7,static_cast<std::size_t>(u/128))];
        if(v<576) {const auto c=static_cast<std::uint8_t>(u*255/1023);return {c,c,c,255};}
        const auto f=2+u/128;const auto c=static_cast<std::uint8_t>(((u/f+v/f)&1)?224:24);return {c,c,c,255};
    }
    if(s.pattern=="contour-field") {
        const auto band=static_cast<std::uint64_t>((dx*dx-dy*dy)/700+dx*dy/310+u*3+v*2+16384)%256;
        Pixel p{static_cast<std::uint8_t>(32+band*3/4),static_cast<std::uint8_t>(25+(255-band)/2),static_cast<std::uint8_t>(65+band/2),255};
        if(band<7) p={236,209,138,255};
        if(u%128<2||v%128<2) p={44,182,176,255};
        return p;
    }
    if(s.pattern=="glyph-grid") {
        const auto cx=static_cast<std::uint64_t>(u/128),cy=static_cast<std::uint64_t>(v/128);
        const auto glyph=mix64(s.seed.value^cx^(cy<<24U));const auto lx=u%128,ly=v%128;
        const auto bit=static_cast<unsigned>((lx/22+(ly/22)*5)%32);
        if(lx>16&&lx<112&&ly>16&&ly<112&&((glyph>>bit)&1U))
            return {(cx&1U)?std::uint8_t{240}:std::uint8_t{57},static_cast<std::uint8_t>(132+cy*15),(cx&1U)?std::uint8_t{102}:std::uint8_t{204},255};
        return lx<2||ly<2?Pixel{52,64,79,255}:Pixel{12,18,29,255};
    }
    Pixel p{12,18,28,255};
    if(u%64<2||v%64<2) p={25,38,49,255};
    if(r2>174*174&&r2<185*185) p={55,210,198,255};
    if(r2>232*232&&r2<238*238) p={219,160,71,255};
    if(r2>271*271&&r2<275*275&&(u+v)%51<34) p={112,136,170,255};
    if(v>344&&v<355&&u>72&&u<420) p={232,174,72,255};
    if(u>604&&u<614&&v>80&&v<330) p={208,93,137,255};
    if(u>620&&u<950&&v>465&&v<474) p={56,211,194,255};
    const auto cx=u/128,cy=v/128,lx=u%128,ly=v%128;
    if(r2>300*300&&lx>20&&lx<102&&ly>26&&ly<96) {
        if(lx<27||lx>95||ly<33||ly>89) p=(cx+cy)%2==0?Pixel{48,181,180,255}:Pixel{221,153,76,255};
        if(lx>35&&lx<87&&ly>45&&ly<76&&(cx+cy)%3==0) p={137,78,125,255};
    }
    if(r2<155*155) p={8,13,21,255};
    if(dx>-38&&dx<38&&dy>-84&&dy<84&&std::abs(dx)+std::abs(dy)<87) p={226,217,176,255};
    if(v<30&&u>30&&u<985&&(u/11)%3!=0) p={103,142,157,255};
    return p;
}
bool channels_ok(std::string_view c) {return c=="rgba"||c=="r"||c=="g"||c=="b"||c=="luminance";}
}
std::vector<std::string_view> generated_source_patterns() {return {"relay-garden","test-chart","contour-field","glyph-grid","noise"};}
ImageCreateResult generate_source(const GeneratedSourceSpec& s) {
    const auto patterns=generated_source_patterns();
    if(std::find(patterns.begin(),patterns.end(),s.pattern)==patterns.end()) return failure("unknown generated source pattern");
    if(!size_ok(s.width,s.height)) return failure("source laboratory dimensions must be 1..4096");
    auto r=make_rgba8_image(s.width,s.height);if(!r.ok()) return r;
    for(std::uint32_t y=0;y<s.height;++y) for(std::uint32_t x=0;x<s.width;++x) {
        const auto p=pattern_pixel(s,x,y);const auto o=(static_cast<std::size_t>(y)*s.width+x)*4;
        std::copy(p.begin(),p.end(),r.image->bytes.begin()+static_cast<std::ptrdiff_t>(o));
    }
    return r;
}
std::string serialize_generated_source_spec(const GeneratedSourceSpec& s) {
    const auto patterns=generated_source_patterns();
    if(std::find(patterns.begin(),patterns.end(),s.pattern)==patterns.end()||!size_ok(s.width,s.height)) return {};
    return "{\"source_lab_version\":1,\"pattern\":\""+s.pattern+"\",\"width\":"+std::to_string(s.width)+",\"height\":"+std::to_string(s.height)+",\"seed\":\""+s.seed.to_string()+"\"}\n";
}
ImageCreateResult transform_source(const ImageBuffer& source,const SourceTransformSpec& s) {
    if(const auto e=validate_canonical_image(source)) return {std::nullopt,e};
    if(!size_ok(s.output_width,s.output_height)||s.crop_x>=source.width||s.crop_y>=source.height) return failure("invalid source transform dimensions or crop origin");
    const auto cw=s.crop_width?s.crop_width:source.width-s.crop_x,ch=s.crop_height?s.crop_height:source.height-s.crop_y;
    if(cw>source.width-s.crop_x||ch>source.height-s.crop_y||!cw||!ch||!s.tiles_x||s.tiles_x>64||!s.tiles_y||s.tiles_y>64) return failure("crop must be contained; tile counts must be 1..64");
    if(!channels_ok(s.channels)) return failure("channel extraction must be rgba, r, g, b or luminance");
    auto r=make_rgba8_image(s.output_width,s.output_height);if(!r.ok()) return r;
    auto& out=*r.image;
    for(std::uint32_t y=0;y<out.height;++y) {
        const auto vy=static_cast<std::uint64_t>(y)*s.tiles_y*ch/out.height;auto sy=static_cast<std::uint32_t>(vy%ch);
        if(s.mirror_alternate&&(vy/ch)%2) sy=ch-1-sy;
        for(std::uint32_t x=0;x<out.width;++x) {
            const auto vx=static_cast<std::uint64_t>(x)*s.tiles_x*cw/out.width;auto sx=static_cast<std::uint32_t>(vx%cw);
            if(s.mirror_alternate&&(vx/cw)%2) sx=cw-1-sx;
            const auto from=(static_cast<std::size_t>(s.crop_y+sy)*source.width+s.crop_x+sx)*4,to=(static_cast<std::size_t>(y)*out.width+x)*4;
            if(s.channels=="rgba") std::copy_n(source.bytes.begin()+static_cast<std::ptrdiff_t>(from),4,out.bytes.begin()+static_cast<std::ptrdiff_t>(to));
            else {const auto c=s.channels=="luminance"?luma(&source.bytes[from]):source.bytes[from+(s.channels=="g"?1: s.channels=="b"?2:0)];out.bytes[to]=c;out.bytes[to+1]=c;out.bytes[to+2]=c;out.bytes[to+3]=source.bytes[from+3];}
        }
    }
    return r;
}
std::string serialize_source_transform(std::string_view original,std::string_view transformed,const SourceTransformSpec& s) {
    const auto id=[](std::string_view v){return v.size()==64&&std::all_of(v.begin(),v.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});};
    if(!id(original)||!id(transformed)||!channels_ok(s.channels)||!size_ok(s.output_width,s.output_height)||s.tiles_x<1||s.tiles_x>64||s.tiles_y<1||s.tiles_y>64) return {};
    std::ostringstream o;o.imbue(std::locale::classic());
    o<<"{\"source_transform_version\":1,\"original_identity\":\""<<original<<"\",\"transformed_identity\":\""<<transformed<<"\",\"crop_x\":"<<s.crop_x<<",\"crop_y\":"<<s.crop_y<<",\"crop_width\":"<<s.crop_width<<",\"crop_height\":"<<s.crop_height<<",\"output_width\":"<<s.output_width<<",\"output_height\":"<<s.output_height<<",\"tiles_x\":"<<s.tiles_x<<",\"tiles_y\":"<<s.tiles_y<<",\"mirror_alternate\":"<<(s.mirror_alternate?"true":"false")<<",\"channels\":\""<<s.channels<<"\"}\n";
    return o.str();
}
}
