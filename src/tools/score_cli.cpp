#include "tools/research_cli_common.hpp"
#include "faultmine/score_review.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/renaissance_wave2_structural.hpp"
#include "faultmine/research_recipes.hpp"
#include "faultmine/source_lab.hpp"
#include <algorithm>
#include <chrono>
#include <memory>
#include <map>
#include <set>

namespace {
using namespace faultmine;
using namespace research;
using namespace research::cli;
using namespace core;
struct Options {
    std::string command,recipe{"wavelet-tide"},pattern{"relay-garden"};
    fs::path out,score,genome,toward;
    std::vector<fs::path> sources;
    std::uint64_t frames{48U},begin{},end{},stop_after{512U},maximum_mib{256U};
    std::uint32_t width{384U},height{256U},source_every{2U};
    RootSeed seed{0x72656e6169737332ULL};
    ScoreSourceMode source_mode{ScoreSourceMode::loop};
    WriteMode mode{WriteMode::create};
};
void usage() {
    std::cout<<"FAULTMINE-score / canonical CPU authored sequences / Draft-HOLD\n"
      "  demo --out DIRECTORY [--recipe wavelet-tide|chroma-rift|ghost-cut|ghost-reset|raster-score]\n"
      "       [--frames 48 --width 384 --height 256 --pattern relay-garden --seed DECIMAL]\n"
      "  create --out FILE.fmscore --source IMAGE [--source IMAGE...] --genome FILE\n"
      "         [--toward FILE --frames 48 --source-mode hold|loop|ping-pong --source-every 2]\n"
      "  render --score FILE.fmscore --out DIRECTORY [--begin 0 --end EXCLUSIVE]\n"
      "         [--resume|--verify --stop-after N --max-output-mib 256]\n"
      "  inspect --score FILE.fmscore\n"
      "Windows normalizes input images with WIC. Portable builds accept exact research BMPs.\n"
      "Scores carry history across changing genomes; frame receipts bind the whole score.\n";
}
Options parse(const std::vector<fs::path>& args) {
    Options result;
    if(args.empty()) { usage(); return result; }
    result.command=path_utf8(args.front());
    if(result.command=="--help"||result.command=="help") { usage(); result.command.clear(); return result; }
    if(result.command!="demo"&&result.command!="create"&&result.command!="render"&&result.command!="inspect") throw std::runtime_error("unknown score command");
    std::set<std::string> seen;
    for(std::size_t i=1U;i<args.size();++i) {
        const auto key=path_utf8(args[i]);
        if(key!="--source"&&!seen.insert(key).second) throw std::runtime_error("duplicate option: "+key);
        if(key=="--resume"||key=="--verify") {
            if(result.mode!=WriteMode::create) throw std::runtime_error("choose one of resume or verify");
            result.mode=key=="--resume"?WriteMode::resume:WriteMode::verify; continue;
        }
        if(++i>=args.size()) throw std::runtime_error("option needs a value: "+key);
        const auto& value=args[i]; const auto text=path_utf8(value);
        if(key=="--out") result.out=value;
        else if(key=="--score") result.score=value;
        else if(key=="--genome") result.genome=value;
        else if(key=="--toward") result.toward=value;
        else if(key=="--source") { if(result.sources.size()>=kMaximumScoreSources) throw std::runtime_error("at most64 source inputs"); result.sources.push_back(value); }
        else if(key=="--recipe") result.recipe=text;
        else if(key=="--pattern") result.pattern=text;
        else if(key=="--frames") result.frames=number(text,4096U);
        else if(key=="--begin") result.begin=number(text,4095U);
        else if(key=="--end") result.end=number(text,4096U);
        else if(key=="--stop-after") result.stop_after=number(text,512U);
        else if(key=="--max-output-mib") result.maximum_mib=number(text,1024U);
        else if(key=="--width") result.width=static_cast<std::uint32_t>(number(text,1024U));
        else if(key=="--height") result.height=static_cast<std::uint32_t>(number(text,768U));
        else if(key=="--source-every") result.source_every=static_cast<std::uint32_t>(number(text,4096U));
        else if(key=="--seed") result.seed=RootSeed{number(text)};
        else if(key=="--source-mode") {
            if(text=="hold") result.source_mode=ScoreSourceMode::hold;
            else if(text=="loop") result.source_mode=ScoreSourceMode::loop;
            else if(text=="ping-pong") result.source_mode=ScoreSourceMode::ping_pong;
            else throw std::runtime_error("unknown source mode");
        } else throw std::runtime_error("unknown option: "+key);
    }
    if(result.frames==0U||result.width==0U||result.height==0U||result.source_every==0U||result.maximum_mib==0U||result.stop_after==0U) throw std::runtime_error("frame, dimension and resource counts must be positive");
    if(result.command!="inspect"&&result.out.empty()) throw std::runtime_error("--out is required");
    if((result.command=="render"||result.command=="inspect")&&result.score.empty()) throw std::runtime_error("--score is required");
    if(result.command=="create"&&(result.genome.empty()||result.sources.empty())) throw std::runtime_error("create requires --genome and ordered --source inputs");
    if(result.command!="render"&&result.mode!=WriteMode::create) throw std::runtime_error("resume/verify apply only to render");
    if(result.mode==WriteMode::verify&&seen.contains("--stop-after")) throw std::runtime_error("verify must inspect its complete declared range");
    const auto allowed=[&](const std::string& key) {
        if(key=="--out") return result.command!="inspect";
        if(key=="--score") return result.command=="render"||result.command=="inspect";
        if(result.command=="render") return key=="--begin"||key=="--end"||key=="--stop-after"||key=="--max-output-mib"||key=="--resume"||key=="--verify";
        if(result.command=="demo") return key=="--recipe"||key=="--pattern"||key=="--frames"||key=="--width"||key=="--height"||key=="--seed";
        if(result.command=="create") return key=="--genome"||key=="--toward"||key=="--frames"||key=="--source-mode"||key=="--source-every";
        return false;
    };
    for(const auto& key:seen) if(!allowed(key)) throw std::runtime_error("option does not apply to this command: "+key);
    if(result.command!="create"&&!result.sources.empty()) throw std::runtime_error("--source applies only to create");
    return result;
}
std::vector<std::uint32_t> bind_sources(Score& score,std::vector<ImageBuffer>& sources) {
    std::map<std::string,std::uint32_t> indices; std::vector<ImageBuffer> unique;
    std::vector<std::uint32_t> order;
    for(auto& source:sources) {
        const auto identity=source_identity_hex(source);
        const auto [entry,inserted]=indices.emplace(identity,static_cast<std::uint32_t>(unique.size()));
        order.push_back(entry->second);
        if(inserted) { score.sources.push_back({identity,source.width,source.height}); unique.push_back(std::move(source)); }
    }
    sources=std::move(unique); return order;
}
void create(const Options& options,const FaultRegistry& registry) {
    std::vector<ImageBuffer> sources; std::size_t bytes=0U;
    for(const auto& path:options.sources) {
        auto image=load_source(path);
        if(image.bytes.size()>kMaximumScoreSourceBytes-bytes) throw std::runtime_error("source bank exceeds256 MiB");
        bytes+=image.bytes.size(); sources.push_back(std::move(image));
    }
    Score score; score.frame_count=options.frames; const auto source_order=bind_sources(score,sources);
    score.keyframes.push_back({0U,load_genome(options.genome,registry.schema_registry()),ScoreTransition::hold});
    if(!options.toward.empty()) {
        if(options.frames<2U) throw std::runtime_error("a morph needs at least two frames");
        score.keyframes.front().transition=ScoreTransition::morph;
        score.keyframes.push_back({options.frames-1U,load_genome(options.toward,registry.schema_registry()),ScoreTransition::hold});
    }
    auto& cue=score.source_cues.front(); cue.source_indices=source_order;
    cue.frames_per_source=options.source_every; cue.mode=options.source_mode;
    save_score_bundle(options.out,score,sources,registry);
    std::cout<<"score "<<score_identity_hex(score)<<" / "<<score.frame_count<<" frames / "<<sources.size()<<" normalized sources\n";
}

void demo(const Options& options,const FaultRegistry& registry) {
    if(options.frames<8U||options.frames>256U) throw std::runtime_error("demo duration must be8..256 frames");
    if(options.recipe!="wavelet-tide"&&options.recipe!="chroma-rift"&&options.recipe!="ghost-cut"&&options.recipe!="ghost-reset"&&options.recipe!="raster-score") throw std::runtime_error("unknown score demonstration recipe");
    if(fs::exists(options.out)&&!fs::is_empty(options.out)) throw std::runtime_error("demo output directory must be new or empty");
    OutputLease lease(options.out);
    std::vector<ImageBuffer> sources;
    std::string provenance="{\"source_provenance_version\":1,\"origins\":[";
    for(std::uint32_t chapter=0U;chapter<2U;++chapter) {
        GeneratedSourceSpec spec; spec.pattern=chapter==0U?options.pattern:"glyph-grid";
        spec.width=options.width+64U; spec.height=options.height+32U; spec.seed=options.seed;
        const auto generated=generate_source(spec); if(!generated.ok()) throw std::runtime_error(generated.error->message);
        const auto& origin=*generated.image; const auto identity=source_identity_hex(origin);
        write_file(options.out/"origins"/(identity+".bmp"),encode_bmp(origin),WriteMode::resume);
        if(chapter!=0U) provenance+=',';
        provenance+="{\"identity\":"+quote(identity)+",\"recipe\":"+serialize_generated_source_spec(spec)+",\"transforms\":[";
        for(std::uint32_t phase=0U;phase<8U;++phase) {
            SourceTransformSpec transform; transform.crop_x=phase*8U; transform.crop_y=phase*4U;
            transform.crop_width=options.width; transform.crop_height=options.height;
            transform.output_width=options.width; transform.output_height=options.height;
            auto transformed=transform_source(origin,transform); if(!transformed.ok()) throw std::runtime_error(transformed.error->message);
            const auto transformed_identity=source_identity_hex(*transformed.image);
            if(phase!=0U) provenance+=',';
            provenance+=serialize_source_transform(identity,transformed_identity,transform);
            sources.push_back(std::move(*transformed.image));
        }
        provenance+="]}";
    }
    provenance+="]}";
    const bool ghost=options.recipe=="ghost-cut"||options.recipe=="ghost-reset";
    auto base=ghost?expand_fault_macro("memory-ghost",options.seed):options.recipe=="raster-score"?expand_fault_macro("raster-collapse",options.seed):expand_wave2_macro(options.recipe,options.seed);
    if(!base) throw std::logic_error("demo macro unavailable");
    if(options.recipe=="wavelet-tide") {
        const auto id=derive_instance_id(options.seed,{stable_tag_hash("score-channel-memory"),2U},"score-demo-v1",0U);
        base->operators.push_back(*make_renaissance_operator(kFaultChannelTime,id));
    }
    auto start=*base,middle=*base,finish=*base;
    using U=std::uint64_t; using I=std::int64_t;
    for(std::size_t i=0U;i<start.operators.size();++i) {
        auto& a=start.operators[i]; auto& b=middle.operators[i]; auto& c=finish.operators[i];
        if(a.type_id==kFaultWaveletBands) {
            a.parameters["phase_x"]=I{-2}; b.parameters["phase_x"]=I{5}; c.parameters["phase_x"]=I{-4};
            a.parameters["gain_256"]=I{256}; b.parameters["gain_256"]=I{640}; c.parameters["gain_256"]=I{192};
        } else if(a.type_id==kFaultChromaReconstruction) {
            a.parameters["co_dx"]=I{-12}; b.parameters["co_dx"]=I{28}; c.parameters["co_dx"]=I{4};
            a.parameters["cg_dy"]=I{0}; b.parameters["cg_dy"]=I{10}; c.parameters["cg_dy"]=I{-6};
        } else if(a.type_id==kFaultMotionLattice) {
            a.parameters["amplitude_pixels"]=U{6}; b.parameters["amplitude_pixels"]=U{28}; c.parameters["amplitude_pixels"]=U{10};
            if(ghost) { a.parameters["history_delay"]=U{1}; b.parameters["history_delay"]=U{1}; c.parameters["history_delay"]=U{1}; }
        } else if(a.type_id==kFaultRasterSync) {
            a.parameters["hsync_pixels"]=U{3}; b.parameters["hsync_pixels"]=U{36}; c.parameters["hsync_pixels"]=U{8};
            a.parameters["line_pitch_delta"]=I{0}; b.parameters["line_pitch_delta"]=I{2}; c.parameters["line_pitch_delta"]=I{-1};
        }
    }
    Score score; score.frame_count=options.frames; const auto source_order=bind_sources(score,sources);
    score.keyframes={{0U,start,ScoreTransition::morph},{options.frames/2U,middle,ScoreTransition::morph},{options.frames-1U,finish,ScoreTransition::hold}};
    score.source_cues.clear();
    for(std::uint32_t chapter=0U;chapter<2U;++chapter) {
        ScoreSourceCue cue; cue.frame=chapter==0U?0U:options.frames/2U; cue.source_indices.clear();
        for(std::uint32_t i=0U;i<8U;++i) cue.source_indices.push_back(source_order[chapter*8U+i]);
        cue.frames_per_source=2U; cue.mode=ScoreSourceMode::ping_pong;
        cue.reset_history=chapter==0U||options.recipe=="ghost-reset";
        score.source_cues.push_back(cue);
    }
    // The ghost-cut/reset pair differs only in the explicit cut history flag.
    if(!ghost) score.reset_cues.push_back({options.frames*3U/4U,{score.keyframes.front().genome.operators.back().instance_id}});
    save_score_bundle(options.out/"piece.fmscore",score,sources,registry);
    write_file(options.out/"source-provenance.json",provenance,WriteMode::create);
    std::cout<<"demo "<<options.recipe<<" / score "<<score_identity_hex(score)<<" / "<<options.frames<<" frames\n";
}

void inspect(const Options& options,const FaultRegistry& registry) {
    const auto bundle=load_score_bundle(options.score,registry);
    std::cout<<"score "<<score_identity_hex(bundle.score)<<"\nframes "<<bundle.score.frame_count
      <<"\nsources "<<bundle.sources.size()<<"\nkeyframes "<<bundle.score.keyframes.size()
      <<"\nsource cues "<<bundle.score.source_cues.size()<<"\nreset cues "<<bundle.score.reset_cues.size()<<"\n";
}
void render(const Options& options,const FaultRegistry& registry) {
    const auto bundle=load_score_bundle(options.score,registry);
    const auto provenance=load_generated_source_provenance(options.score.parent_path(),bundle.sources);
    ScoreReviewRequest request; request.directory=options.out;
    request.frame_begin=options.begin; request.frame_end_exclusive=options.end==0U?bundle.score.frame_count:options.end;
    request.mode=options.mode; request.stop_after=options.stop_after;
    request.maximum_output_bytes=options.maximum_mib*1024U*1024U;
    request.source_provenance=provenance?&*provenance:nullptr;
    const auto started=std::chrono::steady_clock::now();
    const auto result=export_score_review(bundle.score,bundle.sources,registry,request);
    if(!result.ok()) throw std::runtime_error(*result.error);
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
    std::cout<<(options.mode==WriteMode::verify?"verified ":result.complete?"rendered ":"partial ")<<result.delivered_frames<<" canonical score frames / "<<elapsed<<" ms / "<<score_identity_hex(bundle.score)<<"\n";
    if(!result.complete) std::cout<<"Resume with the identical score, output and range plus --resume. Partial frames retain exact receipts.\n";
}
int run(const std::vector<fs::path>& args) {
    try {
        const auto options=parse(args); if(options.command.empty()) return 0;
        const auto registry=make_default_fault_registry();
        if(options.command=="create") create(options,registry);
        else if(options.command=="demo") demo(options,registry);
        else if(options.command=="render") render(options,registry);
        else inspect(options,registry);
        return 0;
    } catch(const std::exception& error) { std::cerr<<"FAULTMINE-score: "<<error.what()<<'\n'; return 2; }
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv) { return run(faultmine::research::cli::arguments(argc,argv)); }
#else
int main(int argc,char** argv) { return run(faultmine::research::cli::arguments(argc,argv)); }
#endif
