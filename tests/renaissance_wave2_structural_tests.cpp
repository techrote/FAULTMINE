#include "faultmine/renaissance_wave2_structural.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
using U = std::uint64_t;
using I = std::int64_t;
using S = std::string;
int failures = 0;

void expect(const bool condition, const std::string_view message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
FaultRegistry registry() {
    FaultRegistry result;
    register_renaissance_wave2_structural(result);
    return result;
}
OperatorInstance op(const std::string_view type) {
    auto result = make_renaissance_wave2_structural_operator(type, {0x12345678U, 0x9abcdef0U});
    if (!result) throw std::runtime_error("missing wave2 default");
    return *result;
}
RenderResult try_render(const ImageBuffer& source, OperatorInstance instance, const RootSeed seed = {0x0123456789abcdefULL}) {
    Genome genome;
    genome.root_seed = seed;
    genome.operators.push_back(std::move(instance));
    return render_pipeline(source, genome, registry());
}
ImageBuffer render(const ImageBuffer& source, OperatorInstance instance, const RootSeed seed = {0x0123456789abcdefULL}) {
    auto result = try_render(source, std::move(instance), seed);
    if (!result.ok()) throw std::runtime_error(result.error->message);
    return std::move(*result.image);
}
ImageBuffer fixture(const std::uint32_t width, const std::uint32_t height) {
    auto created = make_rgba8_image(width, height);
    if (!created.ok()) throw std::runtime_error("fixture allocation failed");
    auto image = std::move(*created.image);
    for (std::size_t p = 0U; p < image.bytes.size() / 4U; ++p) {
        image.bytes[p * 4U] = static_cast<std::uint8_t>((p * 47U + 5U) % 256U);
        image.bytes[p * 4U + 1U] = static_cast<std::uint8_t>((p * 31U + 91U) % 256U);
        image.bytes[p * 4U + 2U] = static_cast<std::uint8_t>((p * 83U + 173U) % 256U);
        image.bytes[p * 4U + 3U] = std::array<std::uint8_t, 4U>{0U, 1U, 127U, 255U}[p % 4U];
    }
    return image;
}
ImageBuffer greys(const std::uint32_t width, const std::uint32_t height, const std::vector<std::uint8_t>& values) {
    auto image = fixture(width, height);
    if (values.size() * 4U != image.bytes.size()) throw std::runtime_error("bad grayscale fixture dimensions");
    for (std::size_t i = 0U; i < values.size(); ++i)
        for (std::size_t c = 0U; c < 3U; ++c) image.bytes[i * 4U + c] = values[i];
    return image;
}
std::vector<std::uint8_t> reds(const ImageBuffer& image) {
    std::vector<std::uint8_t> result;
    for (std::size_t p = 0U; p < image.bytes.size(); p += 4U) result.push_back(image.bytes[p]);
    return result;
}
bool alpha_equal(const ImageBuffer& left, const ImageBuffer& right) {
    for (std::size_t p = 3U; p < left.bytes.size(); p += 4U) if (left.bytes[p] != right.bytes[p]) return false;
    return true;
}

void wavelet_contract() {
    auto instance = op(kFaultWaveletBands);
    instance.parameters["routing"] = S{"identity"};
    instance.parameters["phase_x"] = I{0};
    instance.parameters["phase_y"] = I{0};
    instance.parameters["quant_step"] = U{1};
    instance.parameters["gain_256"] = I{256};
    for (std::uint32_t height = 1U; height <= 13U; ++height) for (std::uint32_t width = 1U; width <= 13U; ++width) {
        for (const U levels : {1U, 2U, 6U}) {
            instance.parameters["levels"] = levels;
            const auto source = fixture(width, height);
            expect(render(source, instance) == source, "neutral 5/3 lifting exactly reconstructs odd, singleton and narrow images");
        }
    }
    instance.parameters["levels"] = U{1};
    instance.parameters["gain_256"] = I{0};
    const auto odd_row = greys(5U, 1U, {5U, 10U, 25U, 80U, 90U});
    // Hand-derived odd-length 5/3 vector: low=[3,30,102], high=[-5,23].
    expect(reds(render(odd_row, instance)) == std::vector<std::uint8_t>({3U,16U,30U,66U,102U}), "odd 5/3 lowpass reconstruction matches independent lifting vector");
    expect(reds(render(greys(1U, 5U, {5U,10U,25U,80U,90U}), instance)) == std::vector<std::uint8_t>({3U,16U,30U,66U,102U}), "vertical odd 5/3 symmetric extension matches row contract");
    instance.parameters["levels"] = U{2};
    const auto nested = greys(5U,1U,{55U,60U,75U,130U,140U});
    // Two-level uncentered coefficients are [42,141,-22,-5,23]. These
    // separate vectors distinguish finest/coarsest damage from a roundtrip.
    expect(reds(render(nested,instance)) == std::vector<std::uint8_t>({42U,66U,91U,116U,141U}), "nested odd wavelet removes every selected detail level exactly");
    instance.parameters["active_levels"] = S{"coarsest"};
    expect(reds(render(nested,instance)) == std::vector<std::uint8_t>({44U,60U,86U,130U,129U}), "coarsest-only routing retains finer residuals under explicit inverse order");
    instance.parameters["active_levels"] = S{"finest"};
    expect(reds(render(nested,instance)) == std::vector<std::uint8_t>({53U,66U,80U,116U,152U}), "finest-only routing leaves deeper decomposition reversible");
    instance.parameters["active_levels"] = S{"all"}; instance.parameters["levels"] = U{1};
    instance.parameters["gain_256"] = I{256};
    instance.parameters["routing"] = S{"cycle"};
    const auto square = greys(2U, 2U, {10U,30U,50U,90U});
    // Independent coefficients are [LL=-83,H=30,V=50,D=20]. Cycling the
    // detail planes gives [-83,50,20,30] before the explicit inverse lifting.
    expect(reds(render(square, instance)) == std::vector<std::uint8_t>({17U,52U,22U,87U}), "2D detail cycling matches independent coefficient vector");
    instance.parameters["routing"] = S{"coarse"};
    expect(reds(render(square, instance)) == std::vector<std::uint8_t>({107U,65U,65U,0U}), "coarse-to-detail reconstruction uses centered lowpass coefficients");
    expect(alpha_equal(square, render(square, instance)), "wavelet reconstruction preserves straight alpha");
}

int reference_predictor(const std::string_view mode, const int a, const int b, const int c) {
    if (mode == "none") return 0;
    if (mode == "sub") return a;
    if (mode == "up") return b;
    if (mode == "average") return (a + b) / 2;
    const std::array<int, 3U> values{a,b,c};
    std::array<int, 3U> distances{};
    for (std::size_t i = 0U; i < values.size(); ++i) {
        const int difference = a + b - c - values[i];
        distances[i] = difference < 0 ? -difference : difference;
    }
    return values[static_cast<std::size_t>(std::min_element(distances.begin(), distances.end()) - distances.begin())];
}
// The oracle first materializes all residuals in physical RGB order, then
// reconstructs a separate RGB plane. Production fuses both operations directly
// into the RGBA output; this reference deliberately has different data flow.
ImageBuffer predictor_oracle(const ImageBuffer& input, const OperatorInstance& instance) {
    const auto encode = std::get<S>(instance.parameters.at("encode_filter"));
    const auto decode = std::get<S>(instance.parameters.at("decode_filter"));
    const auto bpp = static_cast<int>(std::get<U>(instance.parameters.at("decode_bpp")));
    const auto residual_xor = static_cast<unsigned>(std::get<U>(instance.parameters.at("residual_xor")));
    const auto restart = static_cast<int>(std::get<U>(instance.parameters.at("restart_rows")));
    const bool serpentine = std::get<S>(instance.parameters.at("scan_order")) == "serpentine";
    const auto width = static_cast<int>(input.width), height = static_cast<int>(input.height);
    std::vector<int> original(static_cast<std::size_t>(width * height * 3)), residual(original.size()), decoded(original.size());
    for (std::size_t p = 0U; p < original.size(); ++p) original[p] = input.bytes[p / 3U * 4U + p % 3U];
    const auto address = [width](const int x, const int y, const int channel) { return static_cast<std::size_t>((y * width + x) * 3 + channel); };
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) for (int c = 0; c < 3; ++c) {
        const bool reverse = serpentine && y % 2 != 0;
        const int left_x = reverse ? x + 1 : x - 1;
        const bool left = left_x >= 0 && left_x < width;
        const bool up = y != 0 && (restart == 0 || y % restart != 0);
        const int prediction = reference_predictor(encode, left ? original[address(left_x,y,c)] : 0,
                                                  up ? original[address(x,y-1,c)] : 0, left && up ? original[address(left_x,y-1,c)] : 0);
        const auto at = address(x,y,c);
        residual[at] = static_cast<int>((static_cast<unsigned>(original[at] - prediction + 256) & 255U) ^ residual_xor);
    }
    for (int y = 0; y < height; ++y) for (int j = 0; j < width * 3; ++j) {
        const bool reverse = serpentine && y % 2 != 0;
        const int x = reverse ? width - 1 - j / 3 : j / 3, c = j % 3;
        const int left_j = j - bpp;
        const int left_x = reverse ? width - 1 - std::max(left_j,0) / 3 : std::max(left_j,0) / 3;
        const int left_c = std::max(left_j,0) % 3;
        const bool left = left_j >= 0, up = y != 0 && (restart == 0 || y % restart != 0);
        const int prediction = reference_predictor(decode, left ? decoded[address(left_x,y,left_c)] : 0,
                                                   up ? decoded[address(x,y-1,c)] : 0, left && up ? decoded[address(left_x,y-1,left_c)] : 0);
        const auto at = address(x,y,c);
        decoded[at] = (residual[at] + prediction) % 256;
    }
    auto output = input;
    for (std::size_t p = 0U; p < decoded.size(); ++p) output.bytes[p / 3U * 4U + p % 3U] = static_cast<std::uint8_t>(decoded[p]);
    return output;
}
void predictor_contract() {
    const auto source = fixture(7U,5U);
    auto instance = op(kFaultScanPredictor);
    for (const S encoder : {"none","sub","up","average","paeth"}) for (const S decoder : {"none","sub","up","average","paeth"}) {
        for (const S scan : {"forward","serpentine"}) for (const U bpp : {1U,3U,4U,8U}) for (const U restart : {0U,2U}) {
            instance.parameters["encode_filter"] = encoder;
            instance.parameters["decode_filter"] = decoder;
            instance.parameters["scan_order"] = scan;
            instance.parameters["decode_bpp"] = bpp;
            instance.parameters["restart_rows"] = restart;
            instance.parameters["residual_xor"] = U{173};
            expect(render(source, instance) == predictor_oracle(source, instance), "scan predictor matches two-pass physical-plane oracle");
            if (encoder == decoder && bpp == 3U) {
                instance.parameters["residual_xor"] = U{0};
                expect(render(source, instance) == source, "matching scan predictors reconstruct exact RGBA under restart/serpentine policies");
            }
        }
    }
    instance.parameters["encode_filter"] = S{"sub"};
    instance.parameters["decode_filter"] = S{"none"};
    instance.parameters["residual_xor"] = U{0};
    instance.parameters["scan_order"] = S{"forward"};
    expect(reds(render(greys(3U,1U,{10U,30U,25U}),instance)) == std::vector<std::uint8_t>({10U,20U,251U}), "negative residual uses explicit modulo-256, not signed overflow");
}

void chroma_contract() {
    auto instance = op(kFaultChromaReconstruction);
    instance.parameters["block_width"] = U{1}; instance.parameters["block_height"] = U{1};
    instance.parameters["co_dx"] = I{0}; instance.parameters["co_dy"] = I{0};
    instance.parameters["cg_dx"] = I{0}; instance.parameters["cg_dy"] = I{0};
    instance.parameters["plane_order"] = S{"normal"};
    instance.parameters["chroma_quant"] = U{1}; instance.parameters["chroma_gain_256"] = I{256};
    auto cube = fixture(64U,64U);
    for (std::size_t p = 0U; p < cube.bytes.size() / 4U; ++p) {
        cube.bytes[p * 4U] = static_cast<std::uint8_t>((p % 16U) * 17U);
        cube.bytes[p * 4U + 1U] = static_cast<std::uint8_t>(((p / 16U) % 16U) * 17U);
        cube.bytes[p * 4U + 2U] = static_cast<std::uint8_t>((p / 256U) * 17U);
    }
    for (const S reconstruction : {"nearest","linear"}) {
        instance.parameters["reconstruction"] = reconstruction;
        expect(render(cube,instance) == cube, "YCoCg-R exactly inverts 4096 RGB cube samples including signed chroma and alpha extremes");
        for (const auto dimensions : {std::array<std::uint32_t,2U>{1U,1U},{1U,7U},{9U,1U},{5U,7U}}) {
            const auto input = fixture(dimensions[0],dimensions[1]);
            expect(render(input,instance) == input, "neutral chroma reconstruction handles singleton and odd dimensions");
        }
    }
    const auto input = *make_rgba8_image(2U,1U,std::array<std::uint8_t,8U>{100U,151U,200U,1U,20U,80U,141U,127U}).image;
    instance.parameters["block_width"] = U{2}; instance.parameters["reconstruction"] = S{"nearest"};
    expect(render(input,instance).bytes == std::vector<std::uint8_t>({95U,150U,205U,1U,25U,80U,135U,127U}), "signed chroma averages truncate toward zero and retain luma/alpha");
    const auto stripe = *make_rgba8_image(4U,1U,std::array<std::uint8_t,16U>{150U,100U,50U,0U,150U,100U,50U,1U,50U,100U,150U,127U,50U,100U,150U,255U}).image;
    instance.parameters["reconstruction"] = S{"linear"}; instance.parameters["boundary"] = S{"clamp"};
    expect(render(stripe,instance).bytes == std::vector<std::uint8_t>({150U,100U,50U,0U,125U,100U,75U,1U,75U,100U,125U,127U,50U,100U,150U,255U}), "Q8 block-centered chroma interpolation matches analytic quarter weights");
    instance.parameters["reconstruction"] = S{"nearest"}; instance.parameters["boundary"] = S{"fill"};
    instance.parameters["co_dx"] = I{256}; instance.parameters["cg_dx"] = I{-256};
    expect(render(stripe,instance).bytes == std::vector<std::uint8_t>({100U,100U,100U,0U,100U,100U,100U,1U,100U,100U,100U,127U,100U,100U,100U,255U}), "missing chroma fills neutral planes while retained luma and alpha remain explicit");
}

I reference_floor(const I value, const I divisor) {
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}
std::optional<I> reference_boundary(I value, const I extent, const S& boundary) {
    if (value >= 0 && value < extent) return value;
    if (boundary == "fill") return std::nullopt;
    if (boundary == "clamp") return std::clamp<I>(value,0,extent-1);
    value %= extent;
    return value < 0 ? value + extent : value;
}
// Independent on-demand chroma oracle: no precomputed grid or shared sampling
// coordinates. Every requested block average is reconstructed from source RGB.
ImageBuffer chroma_oracle(const ImageBuffer& input, const OperatorInstance& instance) {
    const auto bw = static_cast<I>(std::get<U>(instance.parameters.at("block_width")));
    const auto bh = static_cast<I>(std::get<U>(instance.parameters.at("block_height")));
    const auto columns = (static_cast<I>(input.width)+bw-1)/bw, rows = (static_cast<I>(input.height)+bh-1)/bh;
    const auto boundary = std::get<S>(instance.parameters.at("boundary"));
    const auto order = std::get<S>(instance.parameters.at("plane_order"));
    const auto quant = static_cast<I>(std::get<U>(instance.parameters.at("chroma_quant")));
    const auto gain = std::get<I>(instance.parameters.at("chroma_gain_256"));
    const bool linear = std::get<S>(instance.parameters.at("reconstruction")) == "linear";
    const auto transform = [&](const I x, const I y) {
        const auto p = static_cast<std::size_t>((y*input.width+x)*4);
        const I co = static_cast<I>(input.bytes[p])-input.bytes[p+2U];
        const I t = input.bytes[p+2U]+reference_floor(co,2);
        const I cg = input.bytes[p+1U]-t;
        return std::array<I,3U>{t+reference_floor(cg,2),co,cg};
    };
    const auto block = [&](const I column, const I row, const std::size_t lane) {
        const auto bx = reference_boundary(column,columns,boundary), by = reference_boundary(row,rows,boundary);
        if (!bx || !by) return I{0};
        I sum = 0, count = 0;
        for (I y = *by*bh; y < std::min((*by+1)*bh,static_cast<I>(input.height)); ++y) {
            for (I x = *bx*bw; x < std::min((*bx+1)*bw,static_cast<I>(input.width)); ++x) { sum += transform(x,y)[lane]; ++count; }
        }
        return sum/count;
    };
    const auto sample = [&](const I x, const I y, const std::size_t lane) {
        if (!linear) return block(reference_floor(x,bw),reference_floor(y,bh),lane);
        const I qx = reference_floor((2*x+1-bw)*128,bw), qy = reference_floor((2*y+1-bh)*128,bh);
        const I left = reference_floor(qx,256), top = reference_floor(qy,256), fx = qx-left*256, fy = qy-top*256;
        I total = 0;
        for (I dy = 0; dy <= 1; ++dy) for (I dx = 0; dx <= 1; ++dx)
            total += block(left+dx,top+dy,lane)*(dx==0?256-fx:fx)*(dy==0?256-fy:fy);
        return total/65536;
    };
    auto output = input;
    for (I y = 0; y < input.height; ++y) for (I x = 0; x < input.width; ++x) {
        auto value = transform(x,y);
        value[1] = sample(x+std::get<I>(instance.parameters.at("co_dx")),y+std::get<I>(instance.parameters.at("co_dy")),1U)/quant*quant*gain/256;
        value[2] = sample(x+std::get<I>(instance.parameters.at("cg_dx")),y+std::get<I>(instance.parameters.at("cg_dy")),2U)/quant*quant*gain/256;
        if (order == "swap") std::swap(value[1],value[2]);
        if (order == "co-as-y") std::swap(value[0],value[1]);
        if (order == "cg-as-y") std::swap(value[0],value[2]);
        const I t = value[0]-reference_floor(value[2],2), blue = t-reference_floor(value[1],2);
        const std::array<I,3U> rgb{blue+value[1],t+value[2],blue};
        const auto p = static_cast<std::size_t>((y*input.width+x)*4);
        for (std::size_t c = 0U; c < 3U; ++c) output.bytes[p+c] = static_cast<std::uint8_t>(std::clamp<I>(rgb[c],0,255));
    }
    return output;
}
void chroma_oracle_contract() {
    const auto source = fixture(7U,5U);
    auto instance = op(kFaultChromaReconstruction);
    for (const S boundary : {"wrap","clamp","fill"}) for (const S method : {"nearest","linear"}) {
        for (const S order : {"normal","swap","co-as-y","cg-as-y"}) for (const U size : {1U,3U,32U}) for (const I sign : {-1,1}) {
            instance.parameters["boundary"] = boundary; instance.parameters["reconstruction"] = method;
            instance.parameters["plane_order"] = order;
            instance.parameters["block_width"] = size; instance.parameters["block_height"] = U{2};
            instance.parameters["co_dx"] = -sign; instance.parameters["co_dy"] = 2*sign;
            instance.parameters["cg_dx"] = 3*sign; instance.parameters["cg_dy"] = -sign;
            instance.parameters["chroma_gain_256"] = 319*sign; instance.parameters["chroma_quant"] = U{9};
            expect(render(source,instance) == chroma_oracle(source,instance), "chroma reconstruction matches independent on-demand signed-grid oracle");
        }
    }
}
// Recompute a dense 3x3 Sobel convolution at every addressed field center.
// This has no cached field, and uses independent boundary/floor helpers.
ImageBuffer contour_oracle(const ImageBuffer& input, const OperatorInstance& instance) {
    const auto scale = static_cast<I>(std::get<U>(instance.parameters.at("field_scale")));
    const auto steps = std::get<U>(instance.parameters.at("steps"));
    const auto pixels = std::get<I>(instance.parameters.at("step_pixels"));
    const auto threshold = static_cast<I>(std::get<U>(instance.parameters.at("threshold")));
    const auto mode = std::get<S>(instance.parameters.at("mode"));
    const auto channel = std::get<S>(instance.parameters.at("field_channel"));
    const auto boundary = std::get<S>(instance.parameters.at("boundary"));
    const auto width = static_cast<I>(input.width), height = static_cast<I>(input.height);
    auto output = input;
    const auto sample = [&](const I x, const I y) -> I {
        const auto bx = reference_boundary(x,width,boundary), by = reference_boundary(y,height,boundary);
        if (!bx || !by) return 0;
        const auto p = static_cast<std::size_t>((*by * width + *bx) * 4);
        if (channel == "red") return input.bytes[p];
        if (channel == "green") return input.bytes[p+1U];
        if (channel == "blue") return input.bytes[p+2U];
        return (54 * input.bytes[p] + 183 * input.bytes[p+1U] + 19 * input.bytes[p+2U] + 128) / 256;
    };
    const std::array<I,9U> kernel_x{-1,0,1,-2,0,2,-1,0,1};
    const std::array<I,9U> kernel_y{-1,-2,-1,0,0,0,1,2,1};
    for (I y = 0; y < height; ++y) for (I x = 0; x < width; ++x) {
        I qx = x * 256, qy = y * 256;
        for (U step = 0U; step < steps; ++step) {
            const auto bx = reference_boundary(reference_floor(qx,256),width,boundary);
            const auto by = reference_boundary(reference_floor(qy,256),height,boundary);
            if (!bx || !by) break;
            const I cx = std::min((*bx/scale)*scale+scale/2,width-1), cy = std::min((*by/scale)*scale+scale/2,height-1);
            I dx = 0, dy = 0;
            for (std::size_t k = 0U; k < kernel_x.size(); ++k) {
                const I value = sample(cx+static_cast<I>(k%3U)-1,cy+static_cast<I>(k/3U)-1);
                dx += kernel_x[k]*value; dy += kernel_y[k]*value;
            }
            const I magnitude = std::max(dx<0?-dx:dx,dy<0?-dy:dy);
            if (magnitude < threshold*4) break;
            const I next_x = mode == "tangent" ? -dy : dx;
            const I next_y = mode == "tangent" ? dx : (mode == "saddle" ? -dy : dy);
            qx += next_x*pixels*256/1020; qy += next_y*pixels*256/1020;
        }
        const auto bx = reference_boundary(reference_floor(qx,256),width,boundary);
        const auto by = reference_boundary(reference_floor(qy,256),height,boundary);
        const auto p = static_cast<std::size_t>((y*width+x)*4);
        for (std::size_t c = 0U; c < 4U; ++c)
            output.bytes[p+c] = bx && by ? input.bytes[static_cast<std::size_t>((*by*width+*bx)*4)+c] : 0U;
    }
    return output;
}
void contour_contract() {
    auto instance = op(kFaultContourAdvection);
    instance.parameters["step_pixels"] = I{0};
    expect(render(fixture(11U,7U),instance) == fixture(11U,7U), "zero displacement is an exact neutral contour operation");
    instance.parameters["step_pixels"] = I{8}; instance.parameters["steps"] = U{1}; instance.parameters["field_scale"] = U{1};
    instance.parameters["mode"] = S{"normal"}; instance.parameters["threshold"] = U{0}; instance.parameters["boundary"] = S{"clamp"};
    expect(reds(render(greys(5U,1U,{0U,16U,32U,48U,64U}),instance)) == std::vector<std::uint8_t>({0U,32U,48U,64U,64U}), "contour ramp uses Sobel/1020 Q8 displacement and checked nearest samples");
    const auto source = fixture(7U,5U);
    for (const S mode : {"normal","tangent","saddle"}) for (const S boundary : {"wrap","clamp","fill"}) {
        for (const S channel : {"luma","red","green","blue"}) for (const U scale : {1U,3U,64U}) for (const I pixels : {-31,18}) {
            instance.parameters["mode"] = mode; instance.parameters["boundary"] = boundary;
            instance.parameters["field_channel"] = channel; instance.parameters["field_scale"] = scale;
            instance.parameters["step_pixels"] = pixels; instance.parameters["steps"] = U{16};
            expect(render(source,instance) == contour_oracle(source,instance), "bounded contour walk matches uncached dense-convolution oracle");
        }
    }
    instance.parameters["field_channel"] = S{"luma"}; instance.parameters["boundary"] = S{"wrap"};
    const auto flat = greys(5U,3U,std::vector<std::uint8_t>(15U,128U));
    expect(render(flat,instance) == flat, "a flat periodic source has no hidden vector motion");
}

const std::array<std::string_view,4U> types{kFaultWaveletBands,kFaultScanPredictor,kFaultChromaReconstruction,kFaultContourAdvection};
void default_golden_contract() {
    const auto source = fixture(17U,13U);
    expect(source_identity_hex(source) == "a43cd6551fe32ac18a6fa2de4619f516df788a7df89d1122103693afd4465990", "frozen odd RGBA source identity");
    const std::array<std::string_view,4U> genomes{
        "4c38b6a61eae2dd7af13f483a488b3c41a23268f7c847a3f0f0f3f9e0e779d5c",
        "cd959d686a18e68a7c2367642a4c445f13b832b701e6b4a8fff07e8850afe21c",
        "ac0fdc013cebf357cb534cff0fd473bd24a0ed47b7770f3f6b483e46ddcea635",
        "9f30adba1685eaf43da15fee435d5f1f17f515974d37bac18847375a10128c9d"};
    const std::array<std::string_view,4U> pixels{
        "7fe0f9eb793cc13030ab769357ddbc8dd80e074429c5af3c6d9798d688096ef0",
        "ad5e7c1c70846ebe31c6bdcbf5b77f946958650cd57c3027471cb8e6f4403f57",
        "cf2b203ca3e5df6727a2b4a8520fd11e418eae04d24a4ed7e0e6c28858440126",
        "3eeaeb8a6d50708c10fdafa45f9e06ba545e4ae157a9e24e11bbcb627749e492"};
    for (std::size_t i = 0U; i < types.size(); ++i) {
        const auto instance = op(types[i]);
        Genome genome;genome.root_seed={0x0123456789abcdefULL};genome.operators={instance};
        expect(genome_identity_hex(genome) == genomes[i], "frozen explicit starting recipe identity");
        expect(source_identity_hex(render(source,instance)) == pixels[i], "frozen version-1 wave2 output identity");
    }
}
void mask_contract() {
    const auto source = fixture(11U,7U);
    for (const auto type : types) {
        auto instance = op(type);
        const auto full = render(source,instance);
        instance.parameters["mask_mode"] = S{"none"};
        expect(render(source,instance) == source, "empty mask restores all four input channels");
        instance.parameters["mask_invert"] = true;
        expect(render(source,instance) == full, "inverted empty mask equals ordinary complete reconstruction");
        instance.parameters["mask_invert"] = false;
        instance.parameters["mask_mode"] = S{"left"};
        const auto left = render(source,instance);
        instance.parameters["mask_mode"] = S{"luma"}; instance.parameters["mask_threshold"] = U{100};
        const auto luminance = render(source,instance);
        for (std::size_t p = 0U; p < source.bytes.size(); p += 4U) {
            const U x = (p/4U)%source.width;
            const bool in_left = x*256U < static_cast<U>(source.width)*128U;
            const bool in_luma = (54U*source.bytes[p]+183U*source.bytes[p+1U]+19U*source.bytes[p+2U]+128U)/256U >= 100U;
            for (std::size_t c = 0U; c < 4U; ++c) {
                expect(left.bytes[p+c] == (in_left?full:source).bytes[p+c], "odd-width geometric mask preserves exact selected-region contract");
                expect(luminance.bytes[p+c] == (in_luma?full:source).bytes[p+c], "luma mask reads immutable input, including for recursive reconstruction");
            }
        }
        instance.parameters["mask_mode"] = S{"noise"};
        for (const U scale : {1U, 2U, 3U, 7U, 16U, 256U}) for (const U threshold : {0U, 127U, 255U}) for (const bool invert : {false, true}) {
            instance.parameters["mask_scale"] = scale;
            instance.parameters["mask_threshold"] = threshold;
            instance.parameters["mask_invert"] = invert;
            auto expected = source;
            for (std::size_t p = 0U; p < source.bytes.size(); p += 4U) {
                const U x = (p / 4U) % source.width, y = (p / 4U) / source.width;
                const std::array<U, 3U> words{x / scale, y / scale, scale};
                const auto entropy = derive_stream_seed({0x0123456789abcdefULL}, instance.instance_id,
                    "renaissance-spatial-mask-v1", words);
                if (((entropy & 255U) <= threshold) != invert) {
                    for (std::size_t c = 0U; c < 4U; ++c) expected.bytes[p + c] = full.bytes[p + c];
                }
            }
            expect(render(source,instance) == expected,
                "cell-batched noise masks equal independent per-pixel entropy with odd edges, inversion and full RGBA preservation");
        }
    }
}
void schema_and_bounds_contract() {
    const auto rules = registry();
    expect(rules.schema_registry().descriptors().size() == types.size(), "exact wave2 structural catalogue size");
    expect(!make_renaissance_wave2_structural_operator("fault.not-wave2",{}), "factory rejects unknown operator type");
    const auto source = fixture(5U,3U);
    for (const auto type : types) {
        const auto instance = op(type);
        const auto* descriptor = rules.schema_registry().find(type);
        expect(descriptor && descriptor->minimum_topology_mutation_policy == 2U, "new catalogue entries remain excluded from historical v1 topology draws");
        Genome genome;
        genome.root_seed = {0x0123456789abcdefULL}; genome.operators = {instance};
        const auto serialized = serialize_canonical_genome(genome);
        const auto parsed = parse_genome(serialized,rules.schema_registry());
        expect(parsed.ok() && *parsed.genome == genome, "ordinary strict genome roundtrip retains every wave2 parameter");
        auto disabled = instance; disabled.enabled = false;
        expect(render(source,disabled) == source, "disabled wave2 operator is an ordinary pipeline bypass");
        auto future = instance; future.type_version = 2U;
        expect(!try_render(source,future).ok(), "unsupported future operator version is rejected");
        for (const auto& parameter : descriptor->parameters) {
            auto missing = instance; missing.parameters.erase(parameter.name);
            expect(!try_render(source,missing).ok(), "all declared parameters are explicitly required");
            auto changed = instance;
            const auto& metadata = parameter.mutation;
            if (metadata.domain == MutationDomain::unsigned_range) {
                changed.parameters[parameter.name] = std::numeric_limits<U>::max();
                expect(!try_render(source,changed).ok(), "extreme unsigned parameter is rejected before shifts/allocations");
                if (metadata.unsigned_min != 0U) {
                    changed.parameters[parameter.name] = metadata.unsigned_min-1U;
                    expect(!try_render(source,changed).ok(), "zero/below-minimum divisor or extent is rejected");
                }
            } else if (metadata.domain == MutationDomain::signed_range) {
                for (const I bad : {std::numeric_limits<I>::min(),std::numeric_limits<I>::max()}) {
                    changed.parameters[parameter.name] = bad;
                    expect(!try_render(source,changed).ok(), "extreme signed parameter is rejected before arithmetic");
                }
            } else if (metadata.domain == MutationDomain::choice) {
                changed.parameters[parameter.name] = S{"not-a-declared-choice"};
                expect(!try_render(source,changed).ok(), "unknown enum never silently selects a fallback meaning");
                for (const auto& choice : metadata.choices) {
                    changed.parameters[parameter.name] = choice;
                    expect(try_render(source,changed).ok(), "every advertised enum choice has a bounded executable meaning");
                }
            }
            changed.parameters[parameter.name] = parameter.kind == ParameterKind::boolean ? ParameterValue{U{0}} : ParameterValue{false};
            expect(!try_render(source,changed).ok(), "parameter kind confusion is rejected by strict schema");
        }
        for (U n = 0U; n < 128U; ++n) {
            auto varied = instance;
            U ordinal = 0U;
            for (const auto& parameter : descriptor->parameters) {
                const auto& metadata = parameter.mutation;
                const U random = mix64((n<<32U)^ordinal++);
                if (metadata.domain == MutationDomain::unsigned_range)
                    varied.parameters[parameter.name] = metadata.unsigned_min + random%(metadata.unsigned_max-metadata.unsigned_min+1U);
                else if (metadata.domain == MutationDomain::signed_range)
                    varied.parameters[parameter.name] = metadata.signed_min + static_cast<I>(random%static_cast<U>(metadata.signed_max-metadata.signed_min+1));
                else if (metadata.domain == MutationDomain::choice)
                    varied.parameters[parameter.name] = metadata.choices[static_cast<std::size_t>(random%metadata.choices.size())];
                else if (metadata.domain == MutationDomain::toggle) varied.parameters[parameter.name] = (random&1U)!=0U;
            }
            const auto first = try_render(source,varied), second = try_render(source,varied);
            expect(first.ok() && second.ok() && *first.image == *second.image, "joint legal parameter extremes replay deterministically");
        }
        for (const auto dimensions : {std::array<std::uint32_t,2U>{1U,1U},{1U,9U},{9U,1U}})
            expect(try_render(fixture(dimensions[0],dimensions[1]),instance).ok(), "all default faults support 1x1 and narrow images");
    }
    auto large = make_rgba8_image(static_cast<std::uint32_t>(kMaximumWave2StructuralPixels+1U),1U);
    if (!large.ok()) throw std::runtime_error("resource-limit fixture allocation failed");
    for (const auto type : types) {
        ImageBuffer output;
        const auto error = rules.find_executor(type)(*large.image,output,op(type),{});
        expect(error.has_value() && output.bytes.empty(), "4 Mi-pixel guard fails before output or transform scratch allocation");
    }
}

}  // namespace

int main() {
    try {
        wavelet_contract();
        predictor_contract();
        chroma_contract();
        chroma_oracle_contract();
        contour_contract();
        default_golden_contract();
        mask_contract();
        schema_and_bounds_contract();
    } catch (const std::exception& error) {
        std::cerr << "unexpected exception: " << error.what() << '\n';
        return 2;
    }
    if (failures != 0) { std::cerr << failures << " wave2 structural checks failed\n"; return 1; }
    std::cout << "wave2 structural contracts passed\n";
    return 0;
}
