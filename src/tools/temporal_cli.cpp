#include "faultmine/fault_catalogue.hpp"
#include "faultmine/lineage.hpp"
#include "faultmine/project.hpp"
#include "faultmine/score_review.hpp"
#include "faultmine/temporal_analysis.hpp"
#include "faultmine/temporal_corruption_curation.hpp"
#include "faultmine/temporal_corruption_recipes.hpp"
#include "faultmine/temporal_corruption_sources.hpp"
#include "tools/research_cli_common.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace faultmine::core;
using namespace faultmine::research;
using namespace faultmine::research::cli;
namespace fs=std::filesystem;
using U=std::uint64_t;
using I=std::int64_t;
volatile std::sig_atomic_t interrupted=0;
void interrupt_handler(int) { interrupted=1; }
constexpr U kCampaignPixelVisits=512ULL*1024U*1024U;
constexpr U kCampaignOutputBytes=1024ULL*1024U*1024U;
constexpr U kMetadataReserveBytes=16ULL*1024U*1024U;
struct Options {
    fs::path out;
    U count{20U},frames{96U},stop_after{512U};
    std::uint32_t width{384U},height{256U};
    RootSeed seed{20261208U};
    U edition{1U};
    bool benchmark{};
    WriteMode mode{WriteMode::create};
};
Options options(const std::vector<fs::path>& arguments) {
    Options result; std::set<std::string> seen;
    for(std::size_t index=0U;index<arguments.size();++index) {
        const auto key=path_utf8(arguments[index]);
        if(key=="--help") {
            std::cout<<"FAULTMINE-temporal --out DIRECTORY [--count 1..20] [--frames 12..192]\n"
                <<"  [--width 16..1024 --height 16..1024 --seed UNSIGNED]\n"
                <<"  [--resume | --verify] [--stop-after 1..512]\n"
                <<"  [--edition 1|2] [--benchmark] (three read-only CPU replay trials)\n"
                <<"Deterministic temporal study campaign; CPU pixels, exact source custody.\n";
            return {};
        }
        if(!seen.insert(key).second) throw std::runtime_error("duplicate option: "+key);
        if(key=="--benchmark") { result.benchmark=true; continue; }
        if(key=="--resume"||key=="--verify") {
            if(result.mode!=WriteMode::create) throw std::runtime_error("choose resume or verify");
            result.mode=key=="--resume"?WriteMode::resume:WriteMode::verify;
            continue;
        }
        if(++index==arguments.size()) throw std::runtime_error("missing value: "+key);
        const auto value=path_utf8(arguments[index]);
        if(key=="--out") result.out=filesystem_path(arguments[index]);
        else if(key=="--count") result.count=number(value,20U);
        else if(key=="--frames") result.frames=number(value,192U);
        else if(key=="--width") result.width=static_cast<std::uint32_t>(number(value,1024U));
        else if(key=="--height") result.height=static_cast<std::uint32_t>(number(value,1024U));
        else if(key=="--seed") result.seed=RootSeed{number(value)};
        else if(key=="--edition") result.edition=number(value,2U);
        else if(key=="--stop-after") result.stop_after=number(value,512U);
        else throw std::runtime_error("unknown option: "+key);
    }
    if(result.out.empty()||result.count==0U||result.frames<12U||result.width<16U||result.height<16U||result.stop_after==0U||result.edition==0U)
        throw std::runtime_error("out required; count1..20, frames12..192, dimensions16..1024, stop-after positive");
    if(result.benchmark) {
        if(result.mode==WriteMode::resume||seen.contains("--stop-after")) throw std::runtime_error("benchmark is read-only and requires a complete campaign");
        result.mode=WriteMode::verify;
    }
    if(result.mode==WriteMode::verify&&seen.contains("--stop-after")) throw std::runtime_error("verify always replays the complete campaign");
    return result;
}
struct CatalogueEntry { const char* name; const char* family; const char* macro; unsigned kind; };
constexpr std::array<CatalogueEntry,20U> catalogue{{
    {"vault-ignition","vault","excitable-glass",0U},
    {"tidal-fracture","tidal-contours","excitable-glass",0U},
    {"terrace-fever","terraced-city","excitable-glass",0U},
    {"woven-refractory","woven-garden","refractory-orchard",0U},
    {"orchard-afterimage","vault","refractory-orchard",0U},
    {"spectral-lesion","spectral-ramp","refractory-orchard",0U},
    {"vault-attrition","vault","memory-erosion",0U},
    {"tidal-reconstruction","tidal-contours","reconstruction-front",0U},
    {"terrace-relapse","terraced-city","raster-relapse",0U},
    {"woven-bitplanes","woven-garden","bitplane-tide",0U},
    {"spectral-memory-cut","spectral-ramp","memory-erosion",0U},
    {"spectral-memory-reset","spectral-ramp","memory-erosion",0U},
    {"vault-fracture-morph","vault","excitable-glass",1U},
    {"city-repair-morph","terraced-city","reconstruction-front",1U},
    {"woven-bitplane-morph","woven-garden","bitplane-tide",1U},
    {"contour-relapse-morph","tidal-contours","raster-relapse",1U},
    {"vault-excavation","vault","excitable-glass",2U},
    {"city-excavation","terraced-city","memory-erosion",2U},
    {"woven-excavation","woven-garden","refractory-orchard",2U},
    {"contour-excavation","tidal-contours","reconstruction-front",2U}
}};
Genome envelope(Genome genome,const unsigned phase) {
    const std::array<U,4U> fracture{0U,72U,176U,0U};
    const std::array<U,4U> loss{0U,56U,144U,0U};
    const std::array<U,4U> xor_mask{0U,16U,64U,0U};
    const std::array<U,4U> recovery{256U,48U,12U,224U};
    const std::array<U,4U> decay{256U,250U,238U,256U};
    const std::array<U,4U> damage{0U,4U,9U,0U};
    const std::array<U,4U> repair{12U,8U,6U,64U};
    const std::array<I,4U> step{0,4,12,0};
    for(auto& op:genome.operators) {
        auto& p=op.parameters;
        if(op.type_id=="fault.address-fracture") {
            p["fracture_256"]=fracture[phase]; p["field_phase"]=U{phase*23U};
        } else if(op.type_id=="fault.erasure-reconstruction") {
            p["loss_256"]=loss[phase]; p["field_phase"]=U{phase*19U};
        } else if(op.type_id=="fault.bitplane-coupling") {
            p["plane_mask"]=std::array<U,4U>{0U,15U,63U,0U}[phase];
            p["step_x"]=std::array<I,4U>{0,1,3,0}[phase];
        } else if(op.type_id=="temporal.excitable-fracture") {
            p["clock_frames"]=std::array<U,4U>{4U,2U,1U,1U}[phase];
            p["address_step"]=step[phase]; p["xor_mask"]=xor_mask[phase];
            p["recovery_256"]=recovery[phase];
            p["trigger_threshold"]=std::array<U,4U>{128U,48U,64U,0U}[phase];
        } else if(op.type_id=="temporal.memory-reconstruction") {
            p["decay_256"]=decay[phase]; p["damage_rate"]=damage[phase];
            p["repair_rate"]=repair[phase]; p["age_period"]=U{4};
            p["failure_high"]=phase==3U?U{48}:U{128}; p["recovery_low"]=U{16};
            p["repair_mix_256"]=phase==3U?U{224}:U{80};
            p["memory_dx"]=std::array<I,4U>{0,1,2,0}[phase];
            p["memory_dy"]=std::array<I,4U>{0,-1,1,0}[phase];
            p["trigger_threshold"]=phase==3U?U{0}:U{48};
        } else if(op.type_id=="temporal.raster-sync") {
            p["hsync_pixels"]=std::array<U,4U>{0U,5U,24U,0U}[phase];
            p["line_pitch_delta"]=std::array<I,4U>{0,0,1,0}[phase];
            p["roll_pixels"]=std::array<I,4U>{0,1,3,0}[phase];
            p["field_offset"]=std::array<I,4U>{0,2,7,0}[phase];
        }
    }
    return genome;
}
struct Work {
    std::string name,family,macro,recipe;
    Score score;
    std::vector<ImageBuffer> sources;
    std::optional<ScoreTrajectoryDerivation> trajectory;
    PipelineMemoryEstimate memory;
    TemporalAnalysisMemory analysis_memory;
    U contact_payload_peak{},export_peak{},postprocess_peak{},owned_peak{};
};
Work make_work(const Options& o,const U ordinal,const FaultRegistry& registry) {
    const auto& entry=catalogue[static_cast<std::size_t>(ordinal)];
    Work work; work.name=padded(ordinal+1U,2U)+"-"+std::string{o.edition==2U?refined_temporal_study_name(ordinal,entry.name):std::string_view{entry.name}};
    work.family=o.edition==2U?std::string{refined_temporal_source_family(ordinal,entry.family)}:entry.family;
    work.macro=entry.macro;
    TemporalCorruptionSourceSpec spec;
    spec.family=work.family;spec.width=o.width;spec.height=o.height;spec.seed=o.seed;
    auto generated=generate_temporal_corruption_source(spec);
    if(!generated.ok()) throw std::runtime_error(generated.error->message);
    work.recipe="{\"source_recipe_version\":1,\"origins\":[";
    work.recipe+="{\"identity\":"+quote(source_identity_hex(*generated.image))+",\"recipe\":"+serialize_temporal_corruption_source(spec)+"}";
    work.sources.push_back(std::move(*generated.image));
    if(ordinal==10U||ordinal==11U) {
        spec.family="vault";
        generated=generate_temporal_corruption_source(spec);
        if(!generated.ok()) throw std::runtime_error(generated.error->message);
        work.recipe+=",{\"identity\":"+quote(source_identity_hex(*generated.image))+",\"recipe\":"+serialize_temporal_corruption_source(spec)+"}";
        work.sources.push_back(std::move(*generated.image));
    }
    work.recipe+="]}\n";
    ScoreTrajectoryScene scene;
    for(const auto& source:work.sources) scene.sources.push_back({source_identity_hex(source),source.width,source.height});
    if(work.sources.size()==2U) scene.source_cues.push_back({o.frames/2U,{1U},1U,ScoreSourceMode::hold,ordinal==11U});
    const auto base=expand_temporal_corruption_macro(entry.macro,o.seed);
    if(!base) throw std::runtime_error("unknown temporal composition");
    const auto shaped=[&](const unsigned phase) {
        auto genome=envelope(*base,phase);
        return o.edition==2U?refine_temporal_corruption_study(std::move(genome),ordinal,phase):genome;
    };
    ScoreTrajectoryLayout layout;layout.frame_count=o.frames;
    layout.keyframe_frames={0U,o.frames/3U,2U*o.frames/3U,o.frames-1U};
    if(entry.kind==0U) {
        work.score.frame_count=o.frames;work.score.sources=scene.sources;work.score.source_cues=scene.source_cues;
        const std::array<U,4U> frames{0U,o.frames/4U,o.frames*5U/8U,o.frames-1U};
        for(unsigned phase=0U;phase<4U;++phase)
            work.score.keyframes.push_back({frames[phase],shaped(phase),phase==3U?ScoreTransition::hold:ScoreTransition::morph});
    } else {
        ScoreTrajectoryResult result;
        if(entry.kind==1U) result=make_morph_score_trajectory(shaped(0U),shaped(2U),
            registry.schema_registry(),{},layout,scene);
        else {
            ExcavationRequest request;request.seed=o.seed;request.ordinal=ordinal*1024U;
            request.family=GeneFamily::temporal;request.radius=MutationRadius::low;request.direction=1;
            const auto anchor=shaped(1U);
            for(const auto& op:anchor.operators) for(const auto* name:{"failure_high","recovery_low","clock_frames","seed_mode","initial_stress","initial_variation"})
                if(op.parameters.contains(name)) request.locks.parameters.push_back({op.instance_id,name});
            result=make_excavation_score_trajectory(anchor,registry.schema_registry(),request,false,layout,scene);
        }
        if(!result.ok()) throw std::runtime_error(result.error?result.error->path+": "+result.error->message:"trajectory failed");
        work.score=std::move(*result.score);work.trajectory=std::move(*result.derivation);
    }
    auto cursor=create_score_cursor(work.score,work.sources,registry);
    if(!cursor.ok()) throw std::runtime_error(cursor.error?cursor.error->path+": "+cursor.error->message:"score preflight failed");
    work.memory=cursor.cursor->memory_estimate();
    TemporalAnalysisSpec analysis;analysis.frame_end_exclusive=o.frames;
    if(const auto invalid=estimate_temporal_analysis_memory(o.width,o.height,analysis,work.analysis_memory)) throw std::runtime_error(*invalid);
    const U frame_bytes=static_cast<U>(o.width)*o.height*4U;
    // A twelve-frame contact image, its encoded bytes, and an existing-file
    // comparison can coexist. Account for all three, including in verify mode.
    work.contact_payload_peak=36U*frame_bytes;
    work.export_peak=static_cast<U>(work.memory.peak_bytes)+2U*frame_bytes+kMetadataReserveBytes;
    work.postprocess_peak=static_cast<U>(work.analysis_memory.peak_bytes)+work.contact_payload_peak+kMetadataReserveBytes;
    work.owned_peak=std::max(work.export_peak,work.postprocess_peak);
    return work;
}
std::string plan_text(const Options& o,const std::vector<Work>& works) {
    std::string text="{\"temporal_campaign_version\":"+std::to_string(o.edition);
    if(o.edition==2U) text+=",\"edition\":2";
    text+=",\"source_contract_version\":1,\"macro_contract_version\":1,\"descriptor_version\":1,\"canonical_authority\":\"CPU\",\"width\":";
    text+=std::to_string(o.width)+",\"height\":"+std::to_string(o.height)+",\"frames\":"+std::to_string(o.frames);
    text+=",\"seed\":"+quote(o.seed.to_string())+",\"count\":"+std::to_string(o.count)+",\"works\":[";
    for(std::size_t i=0U;i<works.size();++i) {
        if(i) text+=',';
        const auto& w=works[i];text+="{\"directory\":"+quote(w.name)+",\"family\":"+quote(w.family)+",\"macro\":"+quote(w.macro);
        text+=",\"score_identity\":"+quote(score_identity_hex(w.score))+",\"ordered_source_identities\":[";
        for(std::size_t j=0U;j<w.score.sources.size();++j) {if(j)text+=',';text+=quote(w.score.sources[j].identity);}
        text+="],\"trajectory_identity\":"+(w.trajectory?quote(score_trajectory_identity_hex(*w.trajectory)):std::string{"null"})+"}";
    }
    return text+"]}\n";
}
void preflight_existing_sources(const fs::path& directory,const std::vector<Work>& works,const WriteMode mode) {
    for(const auto& w:works) for(const auto& source:w.score.sources) {
        const auto path=directory/w.name/"sources"/(source.identity+".bmp");
        if(fs::exists(path)) {
            if(source_identity_hex(load_bmp(path))!=source.identity) throw std::runtime_error("immutable campaign source identity changed: "+path_utf8(path));
        } else if(mode==WriteMode::verify) throw std::runtime_error("missing immutable campaign source: "+path_utf8(path));
    }
}
void save_editor_assets(const Work& w,const fs::path& directory,const FaultRegistry& registry,const WriteMode mode) {
    for(std::size_t key=0U;key<w.score.keyframes.size();++key)
        write_file(directory/("key-"+padded(key,2U)+".fmgenome"),serialize_canonical_genome(w.score.keyframes[key].genome),mode);
    faultmine::app::ProjectDocument project;project.genome=w.score.keyframes.front().genome;
    project.source={"sources/"+w.score.sources.front().identity+".bmp",w.score.sources.front().identity,std::nullopt};
    project.session.proxy_enabled=false;
    faultmine::app::LineageGraph graph;std::string error;
    if(!graph.reset_root(project.source.source_identity,project.genome,faultmine::app::DerivationKind::imported_genome,registry.schema_registry(),&error))
        throw std::runtime_error(error);
    project.lineage=graph.state();
    write_file(directory/"stack.fmproj",faultmine::app::serialize_project_canonical(project),mode);
    write_file(directory/"study-source-recipes.json",w.recipe,mode);
}
std::string analyze_work(const Work& w,const fs::path& directory,const WriteMode mode,const U edition) {
    TemporalAnalysisSpec spec;spec.frame_end_exclusive=w.score.frame_count;
    auto analyzer=create_temporal_analyzer(w.sources.front().width,w.sources.front().height,spec);
    if(!analyzer.ok()) throw std::runtime_error(*analyzer.error);
    const auto width=w.sources.front().width,height=w.sources.front().height;
    auto contact=make_rgba8_image(width*3U,height*4U);
    if(!contact.ok()) throw std::runtime_error(contact.error->message);
    std::set<std::string> identities;std::array<U,12U> key_frames{};
    for(U index=0U;index<12U;++index) key_frames[static_cast<std::size_t>(index)]=index*(w.score.frame_count-1U)/11U;
    for(U frame=0U;frame<w.score.frame_count;++frame) {
        auto image=load_bmp(directory/"frames"/("frame-"+padded(frame)+".bmp"));
        if(const auto invalid=analyzer.analyzer->observe(frame,image)) throw std::runtime_error(*invalid);
        identities.insert(source_identity_hex(image));
        for(std::size_t key=0U;key<key_frames.size();++key) if(frame==key_frames[key]) {
            const auto x=static_cast<std::uint32_t>(key%3U)*width,y=static_cast<std::uint32_t>(key/3U)*height;
            for(std::uint32_t row=0U;row<height;++row) {
                const auto src=image.bytes.begin()+static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row)*width*4U);
                const auto dst=contact.image->bytes.begin()+static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y+row)*width*3U+x)*4U);
                std::copy_n(src,static_cast<std::size_t>(width)*4U,dst);
            }
        }
        if(frame==w.score.frame_count*5U/8U) write_file(directory/"cover.bmp",encode_bmp(image),mode);
    }
    const auto& report=analyzer.analyzer->report();
    const auto analysis="{\"format\":\"faultmine-score-temporal-analysis\",\"version\":1,\"score_identity\":"+quote(score_identity_hex(w.score))+",\"analysis\":"+serialize_temporal_analysis(report)+"}\n";
    write_file(directory/"temporal-analysis.json",analysis,mode);
    write_file(directory/"contact-sheet.bmp",encode_bmp(*contact.image),mode);
    std::string keys="{\"contact_sheet_version\":1,\"columns\":3,\"rows\":4,\"frames\":[";
    for(std::size_t i=0U;i<key_frames.size();++i) {if(i)keys+=',';keys+=std::to_string(key_frames[i]);}
    write_file(directory/"contact-sheet.json",keys+"]}\n",mode);
    auto result="{\"directory\":"+quote(w.name)+",\"score_identity\":"+quote(score_identity_hex(w.score))
        +",\"distinct_pixel_identities\":"+std::to_string(identities.size())
        +",\"frames\":"+std::to_string(w.score.frame_count)
        +",\"phase_events\":"+std::to_string(report.phase_events)
        +",\"source_bytes\":"+std::to_string(w.memory.source_bytes)
        +",\"retained_bytes\":"+std::to_string(w.memory.retained_history_bytes)
        +",\"private_field_bytes\":"+std::to_string(w.memory.private_field_bytes)
        +",\"working_bytes\":"+std::to_string(w.memory.working_bytes)
        +",\"cursor_peak_bytes\":"+std::to_string(w.memory.peak_bytes);
    if(edition==2U) result+=",\"analysis_peak_bytes\":"+std::to_string(w.analysis_memory.peak_bytes)
        +",\"contact_payload_peak_bytes\":"+std::to_string(w.contact_payload_peak)
        +",\"export_peak_bytes\":"+std::to_string(w.export_peak)
        +",\"postprocess_peak_bytes\":"+std::to_string(w.postprocess_peak)
        +",\"owned_peak_bytes\":"+std::to_string(w.owned_peak);
    return result+"}";
}
int benchmark(const Options& o,const std::vector<Work>& works,const FaultRegistry& registry,const U visit_bound,const U peak_bound) {
    std::string report="{\"format\":\"faultmine-temporal-cpu-benchmark\",\"version\":1,\"edition\":"+std::to_string(o.edition)
        +",\"canonical_authority\":\"CPU\",\"presentation_timing\":false,\"includes\":\"source validation, plan evaluation, operators, state transitions, canonical hashes and receipts; excludes file IO and descriptor analysis\",\"trials\":3,\"pixel_operator_visit_bound_per_sweep\":"
        +std::to_string(visit_bound)+",\"total_pixel_operator_visit_bound\":"+std::to_string(visit_bound*3U)
        +",\"untimed_verification_pixel_operator_visit_bound\":"+std::to_string(visit_bound)
        +",\"command_pixel_operator_visit_bound\":"+std::to_string(visit_bound*4U)
        +",\"peak_working_set_bound\":"+std::to_string(peak_bound)+",\"works\":[";
    for(std::size_t index=0U;index<works.size();++index) {
        const auto& w=works[index];std::array<U,3U> times{};std::string expected_sequence;
        for(std::size_t trial=0U;trial<times.size();++trial) {
            std::string sequence;sequence.reserve(static_cast<std::size_t>(o.frames)*130U);
            const auto begin=std::chrono::steady_clock::now();
            const auto rendered=render_score_sequence(w.score,w.sources,registry,0U,o.frames,
                [&](const ScoreFrameReceipt& receipt,const ImageBuffer&) {
                    sequence+=receipt.output_identity;sequence+='\n';sequence+=receipt.frame_identity;sequence+='\n';
                    return interrupted==0;
                });
            times[trial]=static_cast<U>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count());
            if(!rendered.ok()||rendered.cancelled||rendered.delivered_frames!=o.frames) throw std::runtime_error("CPU benchmark replay failed or was interrupted");
            if(trial==0U) expected_sequence=sequence;
            else if(sequence!=expected_sequence) throw std::runtime_error("CPU benchmark canonical sequence changed between trials");
        }
        auto ordered=times;std::sort(ordered.begin(),ordered.end());
        if(index) report+=',';
        report+="{\"directory\":"+quote(w.name)+",\"score_identity\":"+quote(score_identity_hex(w.score))
            +",\"output_and_receipt_sequence_sha256\":"+quote(sha256_hex(expected_sequence))
            +",\"frames\":"+std::to_string(o.frames)+",\"canonical_replay_us\":["+std::to_string(times[0])+','+std::to_string(times[1])+','+std::to_string(times[2])
            +"],\"median_ns_per_tick\":"+std::to_string(ordered[1]*1000U/o.frames)
            +",\"retained_bytes\":"+std::to_string(w.memory.retained_history_bytes)
            +",\"cursor_peak_bytes\":"+std::to_string(w.memory.peak_bytes)+"}";
    }
    std::cout<<report+"]}\n";return 0;
}
std::string gallery(const std::vector<Work>& works) {
    std::string html=R"HTML(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>FAULTMINE / Temporal studies 002</title><style>body{margin:0;background:#0c1720;color:#ece7d7;font:16px/1.5 system-ui}header,main{max-width:1320px;margin:auto;padding:32px}h1{font-size:42px;letter-spacing:-1px}p{max-width:80ch}a{color:#8fd5cb}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(320px,1fr));gap:24px}article{border-top:1px solid #46545b;padding-top:16px}img{width:100%;height:auto;image-rendering:auto}small{color:#afc0c7}code{font-size:13px}footer{padding:32px}</style>
<header><small>FAULTMINE — EXPERIMENTAL / DRAFT / HOLD</small><h1>Artificial memory / temporal studies</h1>
<p>Original procedural sources, deterministic digital faults and explicit tick histories. Each study opens a canonical CPU frame player with editable score and retained provenance. These are candidates for artistic review; measured diversity does not certify aesthetic quality.</p>
<p>Contact sheets read left to right, top to bottom across twelve exact ticks. A saved stack project opens the initial editable composition; the score preserves evolving state and is the authority for sequence replay. Playback speed changes presentation only.</p></header><main class="grid">)HTML";
    for(const auto& w:works) {
        html+="<article><a href=\""+w.name+"/OPEN-SCORE.html\"><img loading=\"lazy\" src=\""+w.name+"/cover.bmp\" alt=\""+w.name+"\"></a><h2>"+w.name+"</h2><small>"+w.family+" / "+w.macro+"</small><p><a href=\""+w.name+"/OPEN-SCORE.html\">Play sequence</a> · <a href=\""+w.name+"/contact-sheet.bmp\">Twelve ticks</a> · <a href=\""+w.name+"/piece.fmscore\">Editable score</a> · <a href=\""+w.name+"/stack.fmproj\">Stack project</a> · <a href=\""+w.name+"/temporal-analysis.json\">Measurements</a></p></article>";
    }
    return html+"</main><footer>All sources are original integer procedural constructions in the FAULTMINE source tree. See study-source-recipes.json and immutable source identities. No external decoder is invoked.</footer></html>\n";
}
int run(const std::vector<fs::path>& args) {
    try {
        const auto o=options(args);if(o.out.empty())return 0;
        std::signal(SIGINT,interrupt_handler);
        const auto registry=make_default_fault_registry();
        std::vector<Work> works;U output_bytes=0U,pixel_visits=0U,source_bytes=0U,maximum_peak=0U;
        for(U ordinal=0U;ordinal<o.count;++ordinal) {
            auto work=make_work(o,ordinal,registry);
            U maximum_operators=1U;
            for(const auto& key:work.score.keyframes) maximum_operators=std::max(maximum_operators,static_cast<U>(key.genome.operators.size()));
            pixel_visits+=static_cast<U>(o.width)*o.height*o.frames*maximum_operators;
            output_bytes+=(o.frames+18U)*(static_cast<U>(o.width)*o.height*4U+4096U)+1024U*1024U;
            for(const auto& source:work.sources)source_bytes+=source.bytes.size();
            maximum_peak=std::max(maximum_peak,work.owned_peak);
            if(pixel_visits>kCampaignPixelVisits||output_bytes>kCampaignOutputBytes||source_bytes+maximum_peak>512U*1024U*1024U)
                throw std::runtime_error("campaign exceeds explicit 512 Mi pixel-operator visits, 1 GiB output or 512 MiB peak pixel/storage reserve; reduce declared workload");
            works.push_back(std::move(work));
        }
        const auto plan=plan_text(o,works);
        if(o.mode==WriteMode::create&&fs::exists(o.out)&&!fs::is_empty(o.out)) throw std::runtime_error("create requires a new or empty campaign directory");
        if(o.mode!=WriteMode::create) {
            if(read_file(o.out/"campaign.plan.json",8U*1024U*1024U)!=plan) throw std::runtime_error("immutable campaign request changed");
            preflight_existing_sources(o.out,works,o.mode);
        }
        std::unique_ptr<OutputLease> lease;
        if(o.mode!=WriteMode::verify)lease=std::make_unique<OutputLease>(o.out);
        write_file(o.out/"campaign.plan.json",plan,o.mode);
        std::string report="{\"temporal_campaign_version\":"+std::to_string(o.edition);
        if(o.edition==2U) report+=",\"edition\":2,\"source_bank_bytes\":"+std::to_string(source_bytes)
            +",\"peak_working_set_bound\":"+std::to_string(source_bytes+maximum_peak)
            +",\"metadata_reserve_bytes\":"+std::to_string(kMetadataReserveBytes);
        report+=",\"complete\":true,\"pixel_operator_visit_bound\":"+std::to_string(pixel_visits)+",\"output_byte_bound\":"+std::to_string(output_bytes)+",\"works\":[";
        const auto started=std::chrono::steady_clock::now();
        for(std::size_t index=0U;index<works.size();++index) {
            const auto& w=works[index];const auto directory=o.out/w.name;
            ScoreReviewRequest request;request.directory=directory;request.frame_end_exclusive=o.frames;
            request.mode=o.mode;request.stop_after=o.stop_after;request.maximum_output_bytes=kCampaignOutputBytes;
            request.trajectory=w.trajectory?&*w.trajectory:nullptr;
            const auto begin=std::chrono::steady_clock::now();
            const auto exported=export_score_review(w.score,w.sources,registry,request,
                [](U,const ScoreFrameReceipt&){return interrupted==0;});
            if(!exported.ok())throw std::runtime_error(w.name+": "+*exported.error);
            if(!exported.complete) {
                std::cout<<"partial "<<w.name<<" / "<<exported.delivered_frames<<" exact frames; resume with identical options plus --resume\n";
                return interrupted?130:0;
            }
            save_editor_assets(w,directory,registry,o.mode);
            if(index)report+=',';
            report+=analyze_work(w,directory,o.mode,o.edition);
            const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count();
            if(!o.benchmark) std::cout<<w.name<<" / "<<o.frames<<" frames / "<<elapsed<<" us including export+analysis / "<<w.memory.peak_bytes<<" peak cursor pixel bytes / "<<w.owned_peak<<" peak admitted work bytes / "<<score_identity_hex(w.score)<<'\n';
        }
        write_file(o.out/"campaign.json",report+"]}\n",o.mode);
        write_file(o.out/"OPEN-TEMPORAL-STUDIES.html",gallery(works),o.mode);
        // Benchmark admission verifies every retained byte and completion record before
        // timing fresh CPU trials. Its forced verify mode cannot repair partial output.
        if(o.benchmark)return benchmark(o,works,registry,pixel_visits,source_bytes+maximum_peak);
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
        std::cout<<(o.mode==WriteMode::verify?"verified ":"completed ")<<works.size()<<" studies / "<<o.frames*works.size()<<" canonical frames / "<<elapsed<<" ms\n";
        return 0;
    } catch(const std::exception& error) { std::cerr<<"FAULTMINE-temporal: "<<error.what()<<'\n';return 2; }
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv) {return run(faultmine::research::cli::arguments(argc,argv));}
#else
int main(int argc,char** argv) {return run(faultmine::research::cli::arguments(argc,argv));}
#endif
