#include "faultmine/renaissance.hpp"
#include "faultmine/renaissance_structural.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/renaissance_wave2_structural.hpp"
#include "faultmine/starter_operators.hpp"
#include "faultmine/temporal_corruption_structural.hpp"
#include "faultmine/temporal_corruption_temporal.hpp"
#include <stdexcept>
namespace faultmine::core {
std::optional<OperatorInstance> make_renaissance_operator(std::string_view type,InstanceId id) {
    if(auto op=make_renaissance_structural_operator(type,id)) return op;
    if(auto op=make_renaissance_temporal_operator(type,id)) return op;
    if(auto op=make_renaissance_wave2_structural_operator(type,id)) return op;
    if(auto op=make_temporal_corruption_structural_operator(type,id)) return op;
    return make_temporal_corruption_temporal_operator(type,id);
}
std::vector<std::string_view> fault_macro_names() {return {"v1-reference","broken-decoder","raster-collapse","memory-ghost","chroma-drift","block-fever","morton-orchard"};}
std::optional<Genome> expand_fault_macro(std::string_view name,RootSeed seed) {
    Genome g;g.root_seed=seed;
    const auto append=[&](std::string_view type) -> OperatorInstance& {
        const auto id=derive_instance_id(seed,{stable_tag_hash(name),1U},"renaissance-macro-v1",g.operators.size());
        auto op=make_renaissance_operator(type,id);
        if(!op) throw std::logic_error("macro references unknown operator");
        g.operators.push_back(std::move(*op));return g.operators.back();
    };
    using U=std::uint64_t;using I=std::int64_t;using S=std::string;
    if(name=="v1-reference") {
        OperatorInstance row;row.type_id=kFaultRowOffset;row.instance_id={1,1};row.parameters={{"amount",I{7}},{"boundary",S{"wrap"}}};g.operators.push_back(row);
        OperatorInstance jitter;jitter.type_id=kFaultScanlineJitter;jitter.instance_id={1,2};jitter.parameters={{"max_shift",U{4}},{"boundary",S{"wrap"}}};g.operators.push_back(jitter);
    } else if(name=="broken-decoder") {
        append(kFaultMotionLattice).parameters["history_delay"]=U{0};
        append(kFaultCodecPrediction);
        append(kFaultHadamardBlocks);
    } else if(name=="raster-collapse") {
        append(kFaultRasterSync);append(kFaultChannelTime);
    } else if(name=="memory-ghost") {
        auto& motion=append(kFaultMotionLattice);motion.parameters["history_delay"]=U{0};motion.parameters["amplitude_pixels"]=U{26};
        auto& history=append(kFaultHistoryCombine);history.parameters["mode"]=S{"max"};history.parameters["mix_256"]=U{216};
        append(kFaultChannelTime);
    } else if(name=="chroma-drift") {
        auto& motion=append(kFaultMotionLattice);motion.parameters["history_delay"]=U{0};motion.parameters["amplitude_pixels"]=U{12};
        auto& time=append(kFaultChannelTime);time.parameters["g_delay"]=U{3};time.parameters["b_delay"]=U{8};
    } else if(name=="block-fever") {
        append(kFaultTileGeometry);append(kFaultPredictiveResidual);append(kFaultHadamardBlocks);
    } else if(name=="morton-orchard") {
        auto& window=append(kFaultWindowAlias);window.parameters["origin_x"]=I{128};window.parameters["origin_y"]=I{80};window.parameters["window_width"]=U{128};window.parameters["window_height"]=U{96};
        append(kFaultMortonTiles);
    } else return std::nullopt;
    return g;
}
}
