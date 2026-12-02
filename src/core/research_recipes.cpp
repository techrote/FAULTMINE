#include "faultmine/research_recipes.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/renaissance_wave2_structural.hpp"
#include <stdexcept>
namespace faultmine::core {
std::vector<std::string_view> wave2_macro_names() {
    return {"wavelet-tide", "predictor-bloom", "chroma-rift", "contour-river"};
}
std::optional<Genome> expand_wave2_macro(const std::string_view name, const RootSeed seed) {
    Genome result; result.root_seed=seed;
    const auto append=[&](std::string_view type)->OperatorInstance& {
        const auto id=derive_instance_id(seed,{stable_tag_hash(name),2U},"renaissance-wave2-macro-v1",result.operators.size());
        auto instance=make_renaissance_operator(type,id);
        if(!instance) throw std::logic_error("wave2 macro references an unavailable operator");
        result.operators.push_back(std::move(*instance)); return result.operators.back();
    };
    using U=std::uint64_t; using I=std::int64_t; using S=std::string;
    if(name=="wavelet-tide") {
        append(kFaultWaveletBands);
        auto& chroma=append(kFaultChromaReconstruction);
        chroma.parameters["chroma_gain_256"]=I{288};
        chroma.parameters["co_dx"]=I{9}; chroma.parameters["cg_dx"]=I{-12};
    } else if(name=="predictor-bloom") {
        append(kFaultScanPredictor);
        auto& chroma=append(kFaultChromaReconstruction);
        chroma.parameters["plane_order"]=S{"normal"};
        chroma.parameters["block_width"]=U{4}; chroma.parameters["chroma_gain_256"]=I{256};
    } else if(name=="chroma-rift") {
        auto& motion=append(kFaultMotionLattice);
        motion.parameters["history_delay"]=U{0}; motion.parameters["amplitude_pixels"]=U{24};
        append(kFaultChromaReconstruction);
        auto& channels=append(kFaultChannelTime);
        channels.parameters["g_delay"]=U{3}; channels.parameters["b_delay"]=U{7};
    } else if(name=="contour-river") {
        auto& contour=append(kFaultContourAdvection);
        contour.parameters["field_scale"]=U{16}; contour.parameters["mode"]=S{"normal"};
        contour.parameters["steps"]=U{12}; contour.parameters["step_pixels"]=I{96}; contour.parameters["threshold"]=U{0};
        auto& wavelet=append(kFaultWaveletBands);
        wavelet.parameters["levels"]=U{3}; wavelet.parameters["routing"]=S{"identity"};
        wavelet.parameters["phase_x"]=I{0}; wavelet.parameters["phase_y"]=I{0};
        wavelet.parameters["quant_step"]=U{1}; wavelet.parameters["gain_256"]=I{128};
    } else return std::nullopt;
    return result;
}
}
