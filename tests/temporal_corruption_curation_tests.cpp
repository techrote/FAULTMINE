#include "faultmine/temporal_corruption_curation.hpp"
#include "faultmine/temporal_corruption_recipes.hpp"
#include "faultmine/fault_catalogue.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
using namespace faultmine::core;
constexpr std::array<std::string_view,20U> macros{
    "excitable-glass","excitable-glass","excitable-glass",
    "refractory-orchard","refractory-orchard","refractory-orchard",
    "memory-erosion","reconstruction-front","raster-relapse","bitplane-tide",
    "memory-erosion","memory-erosion","excitable-glass","reconstruction-front",
    "bitplane-tide","raster-relapse","excitable-glass","memory-erosion",
    "refractory-orchard","reconstruction-front"};
constexpr std::array<std::uint64_t,8U> targets{3U,7U,9U,14U,15U,16U,18U,19U};
std::size_t checks{}, failures{};
void expect(const bool condition, const std::string_view message) {
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
bool targeted(const std::uint64_t ordinal) {
    for (const auto value : targets) if (value == ordinal) return true;
    return false;
}
ImageBuffer fixture() {
    auto created = make_rgba8_image(17U,13U);
    if (!created.ok()) throw std::runtime_error("fixture allocation failed");
    auto image = std::move(*created.image);
    for (std::size_t p=0U;p<image.bytes.size()/4U;++p) {
        image.bytes[p*4U]=static_cast<std::uint8_t>((p*19U+27U)%256U);
        image.bytes[p*4U+1U]=static_cast<std::uint8_t>((p*43U+76U)%256U);
        image.bytes[p*4U+2U]=static_cast<std::uint8_t>((p*67U+125U)%256U);
        image.bytes[p*4U+3U]=static_cast<std::uint8_t>(p%256U);
    }
    return image;
}
void contracts() {
    const auto registry=make_default_fault_registry();
    const auto input=fixture();
    for(std::uint64_t ordinal=0U;ordinal<macros.size();++ordinal) {
        const auto made=expand_temporal_corruption_macro(macros[static_cast<std::size_t>(ordinal)],RootSeed{20261208U});
        if(!made) throw std::runtime_error("missing study macro");
        const auto original=*made;
        for(unsigned phase=0U;phase<4U;++phase) {
            const auto refined=refine_temporal_corruption_study(original,ordinal,phase);
            expect(*made==original,"refinement never mutates borrowed original");
            expect(refined.root_seed==original.root_seed && refined.schema_version==original.schema_version
                && refined.engine_contract_version==original.engine_contract_version
                && refined.operators.size()==original.operators.size(),"edition preserves root and topology contracts");
            for(std::size_t n=0U;n<original.operators.size();++n) {
                const auto& before=original.operators[n];const auto& after=refined.operators[n];
                expect(after.instance_id==before.instance_id && after.type_id==before.type_id
                    && after.type_version==before.type_version && after.enabled==before.enabled
                    && after.parameters.size()==before.parameters.size(),"edition changes existing parameter values only");
            }
            expect(!validate_genome(refined,registry.schema_registry()),"curated genome remains valid ordinary genome");
            const auto rendered=render_pipeline_at_frame(input,refined,registry,7U);
            expect(rendered.ok(),"every curated phase renders with existing operator contracts");
            if(!targeted(ordinal)) expect(refined==original,"all unselected studies remain byte-semantic unchanged");
            if(targeted(ordinal)&&phase==0U) {
                const auto initial=render_pipeline(input,refined,registry);
                expect(initial.ok()&&*initial.image==input,"curated initial state exposes exact original order");
            }
            if((ordinal==7U||ordinal==15U||ordinal==19U)&&phase==3U) {
                for(const auto& op:refined.operators) if(op.type_id=="temporal.memory-reconstruction") {
                    OperatorTemporalState previous,next;
                    previous.previous_output=input;
                    auto field=input;
                    for(std::size_t p=0U;p<input.bytes.size()/4U;++p) {
                        for(std::size_t c=0U;c<3U;++c) previous.previous_output->bytes[p*4U+c]=0U;
                        field.bytes[p*4U]=255U;
                        field.bytes[p*4U+1U]=static_cast<std::uint8_t>(p%256U);
                        field.bytes[p*4U+2U]=static_cast<std::uint8_t>(p%2U);
                    }
                    previous.private_field=std::make_shared<const ImageBuffer>(std::move(field));
                    ImageBuffer recovered;
                    const auto execute=registry.find_temporal_executor(op.type_id);
                    if(!execute) throw std::runtime_error("missing memory executor");
                    expect(!execute(input,recovered,op,refined.root_seed,95U,&previous,next),
                        "authored recovery phase executes from arbitrary bounded age and damage");
                    expect(recovered==input,"recovery reconstructs current stage input exactly without state reset");
                    expect(next.private_field!=nullptr && next.previous_output.has_value(),
                        "recovery retains explicit temporal state");
                }
            }
        }
    }
    const auto base=*expand_temporal_corruption_macro("bitplane-tide",RootSeed{20261208U});
    const auto detuned=refine_temporal_corruption_study(base,9U,2U);
    for(const auto& op:detuned.operators) if(op.type_id=="fault.bitplane-coupling") {
        expect(std::get<std::string>(op.parameters.at("spacing"))=="linear"
            && std::get<std::uint64_t>(op.parameters.at("plane_mask"))==224U
            && std::get<std::int64_t>(op.parameters.at("step_x"))==5
            && std::get<std::int64_t>(op.parameters.at("step_y"))==3,
            "frozen high-plane neighbourhood breaks exact woven-cell donor alignment");
    }
    expect(refined_temporal_source_family(7U,"tidal-contours")=="spectral-ramp"
        && refined_temporal_source_family(14U,"woven-garden")=="spectral-ramp"
        && refined_temporal_source_family(18U,"woven-garden")=="spectral-ramp",
        "source restaging is explicit for three recorded studies");
    expect(refined_temporal_source_family(19U,"tidal-contours")=="tidal-contours"
        && refined_temporal_study_name(19U,"contour-excavation")=="contour-excavation",
        "unrestaged sources and names pass through exactly");
    expect(refine_temporal_corruption_study(base,200U,2U)==base,"out-of-catalogue ordinal is a pure no-op");
    bool rejected=false;
    try { static_cast<void>(refine_temporal_corruption_study(base,9U,4U)); }
    catch(const std::invalid_argument&) { rejected=true; }
    expect(rejected,"invalid phase rejects before indexing four-point curves");
}
}
int main() {
    try {contracts();}
    catch(const std::exception& error) {std::cerr<<"ERROR: "<<error.what()<<'\n';return 2;}
    if(failures!=0U) {std::cerr<<failures<<" failed of "<<checks<<" curation checks\n";return 1;}
    std::cout<<checks<<" temporal curation checks passed\n";return 0;
}

