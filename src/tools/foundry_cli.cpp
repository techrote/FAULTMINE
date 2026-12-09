#include "faultmine/exploration.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/project.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/research_io.hpp"
#include "faultmine/renaissance_structural.hpp"
#include "faultmine/renaissance_temporal.hpp"
#include "faultmine/source_lab.hpp"
#include "faultmine/temporal.hpp"
#include "core/json.hpp"
#include "foundry_io.hpp"
#include <charconv>
#include <chrono>
#include <iostream>
#include <locale>
#include <sstream>
#include <string_view>
#include <vector>
namespace {
using namespace faultmine;using namespace core;namespace fs=std::filesystem;
#ifdef _WIN32
using ArgumentChar = wchar_t;
#else
using ArgumentChar = char;
#endif
// Option names and non-path values have an ASCII grammar. Paths retain the
// platform-native argument representation, including Windows UTF-16.
std::string ascii_argument(std::basic_string_view<ArgumentChar> value) {
    std::string result;result.reserve(value.size());
    for(const auto character:value) {
        if(static_cast<std::uint32_t>(character)>127U) throw std::runtime_error("option names and non-path values must be ASCII");
        result.push_back(static_cast<char>(character));
    }
    return result;
}
std::string quote(std::string_view text) {return "\""+json::escape_string(text)+"\"";}
std::string number(std::size_t n) {auto s=std::to_string(n);return std::string(s.size()<4?4-s.size():0,'0')+s;}
struct Options {fs::path out;std::string pattern{"relay-garden"},macro{"broken-decoder"};RootSeed seed{0xf001cafe12345678ULL};std::uint32_t count{48},frames{16};GeneFamily family{GeneFamily::structure};bool resume{},verify{};};
std::uint32_t integer(std::string_view text) {std::uint32_t n{};const auto r=std::from_chars(text.data(),text.data()+text.size(),n);if(r.ec!=std::errc{}||r.ptr!=text.data()+text.size())throw std::runtime_error("invalid unsigned decimal argument");return n;}
Options options(int argc,ArgumentChar** argv) {
    Options o;
    for(int i=1;i<argc;++i) {
        const std::string arg=ascii_argument(argv[i]);
        if(arg=="--resume") {o.resume=true;continue;}
        if(arg=="--verify") {o.verify=true;continue;}
        if(i+1==argc) throw std::runtime_error("missing value for "+arg);
        ++i;
        if(arg=="--out") {o.out=research::filesystem_path(fs::path(argv[i]));continue;}
        const std::string value=ascii_argument(argv[i]);
        if(arg=="--pattern") o.pattern=value;
        else if(arg=="--macro") o.macro=value;
        else if(arg=="--count") o.count=integer(value);
        else if(arg=="--frames") o.frames=integer(value);
        else if(arg=="--seed") {const auto s=RootSeed::parse(value);if(!s)throw std::runtime_error("seed must be 16 hex digits");o.seed=*s;}
        else if(arg=="--family") {const auto f=parse_gene_family(value);if(!f)throw std::runtime_error("unknown excavation family");o.family=*f;}
        else throw std::runtime_error("unknown argument: "+arg);
    }
    if(o.out.empty()||o.count<1||o.count>256||o.frames<2||o.frames>32) throw std::runtime_error("--out is required; --count 1..256; --frames 2..32");
    if(!expand_fault_macro(o.macro,o.seed)) throw std::runtime_error("unknown macro");
    return o;
}
struct Item {
    std::string stem,title,group,genome_id,pixel_id,frame_id;
    std::uint64_t frame{};PhenotypeDescriptor descriptor;bool selected{};
};
struct Foundry {
    Options opt;FaultRegistry registry{make_default_fault_registry()};ImageBuffer source;std::string source_id;
    std::vector<Item> items;std::uint64_t rendered{},reused{};
    explicit Foundry(Options value):opt(std::move(value)) {}
    void save(std::string_view name,const std::string& bytes) {foundry::save(opt.out/fs::path(name),bytes,opt.resume,opt.verify);}
    void project(const std::string& stem,const Genome& genome) {
        app::ProjectDocument p;p.source={"../source.bmp",source_id,std::nullopt};p.genome=genome;p.session.proxy_enabled=false;
        app::LineageGraph graph;std::string error;
        if(!graph.reset_root(source_id,genome,app::DerivationKind::imported_genome,registry.schema_registry(),&error)) throw std::runtime_error(error);
        p.lineage=graph.state();const auto text=app::serialize_project_canonical(p);
        const auto parsed=app::parse_project(text,registry.schema_registry());if(!parsed.ok()) throw std::runtime_error("foundry project failed strict roundtrip");
        save(stem+".fmproj",text);
    }
    ImageBuffer render(const std::string& stem,const Genome& genome,std::uint64_t frame) {
        const auto key=sha256_hex("FAULTMINE-FOUNDRY-RENDER-v1:"+source_id+":"+genome_identity_hex(genome)+":"+std::to_string(frame));
        const auto path=research::filesystem_path(opt.out/(stem+".bmp")),receipt=research::filesystem_path(opt.out/(stem+".receipt"));
        if(opt.resume&&!opt.verify&&fs::exists(path)&&fs::exists(receipt)) {
            auto image=foundry::load_own_bmp(path);
            if(image.width!=source.width||image.height!=source.height||foundry::read(receipt,256)!=key+"\n"+source_identity_hex(image)+"\n") throw std::runtime_error("cache identity mismatch; use a new output directory");
            ++reused;return image;
        }
        auto r=render_pipeline_at_frame(source,genome,registry,frame);
        if(!r.ok()) throw std::runtime_error(stem+": "+(r.error?r.error->message:"CPU render failed"));
        save(stem+".bmp",foundry::bmp(*r.image));save(stem+".receipt",key+"\n"+source_identity_hex(*r.image)+"\n");++rendered;return std::move(*r.image);
    }
    std::size_t specimen(const std::string& stem,const std::string& title,const std::string& group,const Genome& genome,std::uint64_t frame,const ExplorationRecord* provenance=nullptr,const ImageBuffer* ready=nullptr,const ImageBuffer* prior=nullptr) {
        save(stem+".genome.json",serialize_canonical_genome(genome));project(stem,genome);
        if(provenance)save(stem+".exploration.json",serialize_exploration_record(*provenance));
        auto image=ready?*ready:render(stem,genome,frame);
        if(ready) {
            const auto key=sha256_hex("FAULTMINE-FOUNDRY-RENDER-v1:"+source_id+":"+genome_identity_hex(genome)+":"+std::to_string(frame));
            save(stem+".bmp",foundry::bmp(image));save(stem+".receipt",key+"\n"+source_identity_hex(image)+"\n");++rendered;
        }
        std::optional<ImageBuffer> previous;
        if(prior) previous=*prior;
        else if(frame>0) {auto r=render_pipeline_at_frame(source,genome,registry,frame-1);if(!r.ok())throw std::runtime_error("descriptor previous-frame replay failed");previous=std::move(*r.image);}
        const auto d=describe_phenotype(image,previous?&*previous:nullptr);if(!d.ok())throw std::runtime_error(d.error);
        items.push_back({stem,title,group,genome_identity_hex(genome),source_identity_hex(image),temporal_frame_identity_hex(source_id,genome,frame,image),frame,*d.descriptor,false});
        return items.size()-1;
    }
    std::string manifest() const {
        std::ostringstream o;o.imbue(std::locale::classic());o<<"{\"foundry_version\":1,\"complete\":true,\"canonical_cpu\":true,\"source_identity\":"<<quote(source_id)<<",\"items\":[";
        for(std::size_t i=0;i<items.size();++i) {const auto& v=items[i];if(i)o<<',';
            o<<"{\"stem\":"<<quote(v.stem)<<",\"title\":"<<quote(v.title)<<",\"group\":"<<quote(v.group)<<",\"genome_identity\":"<<quote(v.genome_id)<<",\"pixel_identity\":"<<quote(v.pixel_id)<<",\"frame_identity\":"<<quote(v.frame_id)<<",\"frame\":"<<v.frame<<",\"selected_for_diversity\":"<<(v.selected?"true":"false")<<",\"descriptor\":[";
            for(std::size_t j=0;j<v.descriptor.values.size();++j){if(j)o<<',';o<<v.descriptor.values[j];}
            o<<"],\"axes\":[";for(unsigned j=0;j<7;++j){if(j)o<<',';const auto axis=static_cast<PhenotypeAxis>(j);const auto p=project_phenotype(v.descriptor,axis,axis);if(p)o<<(*p)[0];else o<<"null";}o<<"]}";
        }
        o<<"]}\n";return o.str();
    }
    void run();
};
}
#include "foundry_html.hpp"
namespace {
void Foundry::run() {
    const auto started=std::chrono::steady_clock::now();
    GeneratedSourceSpec spec;spec.pattern=opt.pattern;spec.seed=opt.seed;
    auto generated=generate_source(spec);if(!generated.ok())throw std::runtime_error(generated.error->message);
    source=std::move(*generated.image);source_id=source_identity_hex(source);
    std::ostringstream plan;plan.imbue(std::locale::classic());
    plan<<"{\"foundry_version\":1,\"source_recipe\":"<<serialize_generated_source_spec(spec)<<",\"source_identity\":"<<quote(source_id)<<",\"macro\":"<<quote(opt.macro)<<",\"count\":"<<opt.count<<",\"frames\":"<<opt.frames<<",\"family\":"<<quote(gene_family_name(opt.family))<<"}\n";
    if(!opt.resume&&!opt.verify&&fs::exists(opt.out)&&!fs::is_empty(opt.out)) throw std::runtime_error("output directory is not empty; choose another or use --resume with identical arguments");
    save("plan.json",plan.str());save("source.bmp",foundry::bmp(source));save("source-recipe.json",serialize_generated_source_spec(spec));
    const auto frame=static_cast<std::uint64_t>(opt.frames-1);
    for(const auto name:fault_macro_names()) {
        const auto g=expand_fault_macro(name,opt.seed);
        specimen("macros/"+std::string{name},std::string{name},"macro",*g,name=="v1-reference"||name=="block-fever"||name=="morton-orchard"?0:frame);
    }
    const std::vector<std::string_view> types{kFaultMortonTiles,kFaultTileGeometry,kFaultWindowAlias,kFaultPixelWidth,kFaultFixedPointLanes,kFaultHadamardBlocks,kFaultPredictiveResidual,kFaultChannelTime,kFaultHistoryCombine,kFaultCodecPrediction,kFaultRasterSync,kFaultMotionLattice};
    for(const auto type:types) {
        Genome g;g.root_seed=opt.seed;const bool temporal=type.starts_with("temporal.");
        if(temporal&&type!=kFaultMotionLattice&&type!=kFaultRasterSync) {
            auto motion=make_renaissance_operator(kFaultMotionLattice,{0xfeed,1});motion->parameters["history_delay"]=std::uint64_t{0};g.operators.push_back(*motion);
        }
        g.operators.push_back(*make_renaissance_operator(type,{0xfeed,2}));
        specimen("plates/"+std::string{type},std::string{type},"plate",g,temporal?frame:0);
    }
    const auto parent=*expand_fault_macro(opt.macro,opt.seed);save("parents/excavation.genome.json",serialize_canonical_genome(parent));
    std::vector<PhenotypeSpecimen> population;std::vector<std::size_t> mapped;
    for(std::uint32_t n=0;n<opt.count;++n) {
        ExcavationRequest r;r.seed={mix64(opt.seed.value)};r.ordinal=n;r.family=opt.family;r.radius=n<opt.count/3?MutationRadius::low:n<2*opt.count/3?MutationRadius::medium:MutationRadius::high;
        const auto child=excavate_genome(parent,registry.schema_registry(),r);if(!child.ok())throw std::runtime_error(child.error);
        const auto at=specimen("mine/"+number(n),"Excavation "+std::to_string(n),"mine",*child.genome,frame,&child.record);const auto& item=items[at];
        population.push_back({n,item.genome_id,item.pixel_id,item.descriptor});mapped.push_back(at);
    }
    const auto selected=select_phenotype_novelty(population,std::min<std::size_t>(12,population.size()));if(!selected.ok())throw std::runtime_error(selected.error);
    for(const auto at:selected.indices)items[mapped[at]].selected=true;
    ExcavationRequest tr;tr.seed={mix64(opt.seed.value)};tr.ordinal=701;tr.family=GeneFamily::all;tr.direction=1;tr.radius=MutationRadius::high;
    const auto target=excavate_genome(parent,registry.schema_registry(),tr);if(!target.ok())throw std::runtime_error(target.error);
    save("parents/morph-target.genome.json",serialize_canonical_genome(*target.genome));save("parents/morph-target.exploration.json",serialize_exploration_record(target.record));
    const auto morph=morph_trajectory(parent,*target.genome,registry.schema_registry(),opt.frames);if(!morph.ok())throw std::runtime_error(morph.error);
    for(std::size_t i=0;i<morph.points.size();++i)specimen("morph/"+number(i),"Genome morph "+std::to_string(i),"morph",*morph.points[i].genome,i,&morph.points[i].record);
    FamilyCrossoverRequest cross_request;cross_request.family=GeneFamily::structure;
    const auto cross=crossover_gene_family(parent,*target.genome,registry.schema_registry(),cross_request);if(!cross.ok())throw std::runtime_error(cross.error);
    specimen("breeding/structure","Structure from parent B","breeding",*cross.genome,frame,&cross.record);
    for(const std::string name:{"broken-decoder","raster-collapse","memory-ghost","chroma-drift"}) {
        const auto genome=*expand_fault_macro(name,opt.seed);
        std::optional<ImageBuffer> prior;
        const auto sequence=render_pipeline_sequence(source,genome,registry,0,opt.frames,[&](std::uint64_t i,const ImageBuffer& image) {
            specimen("sequence-"+name+"/"+number(static_cast<std::size_t>(i)),name+" / "+std::to_string(i),"sequence:"+name,genome,i,nullptr,&image,prior?&*prior:nullptr);
            prior=image;return true;
        });
        if(!sequence.ok()) throw std::runtime_error(sequence.error->message);
    }
    const auto data=manifest();save("foundry.json",data);save("OPEN-REVIEW.html",foundry::review_html(data));
    save("OWNER-REVIEW.txt","FAULTMINE / FAULT-RENAISSANCE-001 / DRAFT-HOLD\n\nOpen OPEN-REVIEW.html offline. Start with macros, then time sequences, phenotype map and operator plates. Nothing here is owner-approved art.\n\nBMP files contain complete CPU RGBA8 pixels, not GPU proxies. The browser scales them for presentation. Every specimen includes an ordinary genome and .fmproj; open with Ctrl+Shift+O. Keep source.bmp beside the specimen directories. Morph points reset history per genome.\n\nExploration sidecars describe new operations and ordered parents. Project v2 imports results as imported-genome roots, without invented old-policy ancestry. Parent genomes are in parents/. Keep the whole directory.\n\n--resume checks the plan and cached identities; --verify performs fresh read-only CPU replay and exact comparison of every file. Reuse identical arguments. Browser favourites are presentation state only.\n\nPhysical Windows UI/display and artistic acceptance require owner review. No automatic merge.\n");
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
    std::cout<<"foundry_complete=true\nsource_identity="<<source_id<<"\nitems="<<items.size()<<"\nrendered="<<rendered<<"\nreused="<<reused<<"\nelapsed_ms="<<ms<<"\n";
}
}
namespace {
int run_foundry(int argc,ArgumentChar** argv) {
    try {
    if(argc==1||(argc==2&&ascii_argument(argv[1])=="--help")) {
        std::cout<<"FAULTMINE research foundry (CPU canonical, Draft/HOLD)\n--out DIR [--pattern relay-garden|test-chart|contour-field|glyph-grid|noise] [--macro NAME] [--seed HEX16] [--count 1..256] [--frames 2..32] [--family all|structure|representation|colour|temporal|mask] [--resume|--verify]\n";return argc==1?2:0;
    }
    Foundry f(options(argc,argv));f.run();return 0;
    }catch(const std::exception& e){std::cerr<<"foundry_error="<<e.what()<<"\n";return 1;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv) {return run_foundry(argc,argv);}
#else
int main(int argc,char** argv) {return run_foundry(argc,argv);}
#endif
