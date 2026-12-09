#include "tools/research_cli_common.hpp"
#include "faultmine/source_provenance.hpp"
#include "faultmine/sha256.hpp"
#include "tools/exploration_navigator.hpp"
#include "faultmine/exploration_campaign.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/project.hpp"
#include "faultmine/renaissance.hpp"
#include "faultmine/research_recipes.hpp"
#include "faultmine/source_lab.hpp"
#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <set>

namespace {
using namespace faultmine;
using namespace faultmine::core;
using namespace faultmine::research;
using namespace faultmine::research::cli;
struct Options {
    std::string command,macro{"wavelet-tide"},pattern{"relay-garden"};
    fs::path out,source,genome;
    ExplorationCampaignRequest request;
    std::uint32_t workers{1U},stop_after{1024U},maximum_mib{256U},memory_mib{512U},work_mpix{2048U};
    Options() { request.candidate_budget=64U; request.epoch_size=8U; request.seed=RootSeed{0x6578636176617465ULL}; }
};
void usage() {
    std::cout<<"FAULTMINE-explore / inspectable CPU campaigns / Draft-HOLD\n"
      "  start --out DIRECTORY [--source IMAGE --genome FILE | --macro wavelet-tide]\n"
      "        [--count 64 --epoch 8 --family structure --radius low --seed DECIMAL]\n"
      "        [--frame 0 --reference-frame N --intent coverage|neighbour|directional]\n"
      "        [--direction-axis edge-energy --direction up|down --minimum-progress N]\n"
      "        [--constraint axis:min:max --maximum-distance N --weights a,b,c,d,e,f,g,h]\n"
      "        [--x-axis edge-energy --y-axis colour-separation --bins 8]\n"
      "        [--x-min 0 --x-max 65535 --y-min 0 --y-max 65535]\n"
      "        [--lock-operator ID --lock-parameter ID:PARAMETER --gene-direction up|down]\n"
      "  resume --out DIRECTORY [--workers 1 --stop-after N]\n"
      "  verify --out DIRECTORY\n"
      "Resource flags: --workers1..4 --max-output-mib256 --memory-mib512 --max-work-mpix2048\n"
      "Search descriptors measure difference and coverage; they do not score artistic quality.\n";
}
std::vector<std::string> split(const std::string& text,const char separator) {
    std::vector<std::string> result; std::size_t begin=0U;
    for(;;) { const auto end=text.find(separator,begin); result.push_back(text.substr(begin,end==std::string::npos?end:end-begin)); if(end==std::string::npos) return result; begin=end+1U; }
}
PhenotypeAxis axis(const std::string& text) {
    const auto value=parse_phenotype_axis(text); if(!value) throw std::runtime_error("unknown phenotype axis: "+text); return *value;
}
Options parse(const std::vector<fs::path>& args) {
    Options options;
    if(args.empty()) { usage(); return options; }
    options.command=path_utf8(args[0]);
    if(options.command=="--help"||options.command=="help") { usage(); options.command.clear(); return options; }
    if(options.command!="start"&&options.command!="resume"&&options.command!="verify") throw std::runtime_error("unknown exploration command");
    std::set<std::string> seen;
    for(std::size_t i=1U;i<args.size();++i) {
        const auto key=path_utf8(args[i]);
        if(key!="--constraint"&&key!="--lock-operator"&&key!="--lock-parameter"&&!seen.insert(key).second) throw std::runtime_error("duplicate option: "+key);
        if(key=="--fixed-radius") { options.request.adaptive_radius=false; continue; }
        if(++i>=args.size()) throw std::runtime_error("option needs a value: "+key);
        const auto text=path_utf8(args[i]);
        const bool runtime=key=="--out"||key=="--workers"||key=="--stop-after"||key=="--max-output-mib"||key=="--memory-mib"||key=="--max-work-mpix";
        if(options.command!="start"&&!runtime) throw std::runtime_error("resume/verify use the retained request; cannot override "+key);
        if(key=="--out") options.out=filesystem_path(args[i]);
        else if(key=="--source") options.source=filesystem_path(args[i]);
        else if(key=="--genome") options.genome=filesystem_path(args[i]);
        else if(key=="--macro") options.macro=text;
        else if(key=="--pattern") options.pattern=text;
        else if(key=="--workers") options.workers=static_cast<std::uint32_t>(number(text,4U));
        else if(key=="--stop-after") options.stop_after=static_cast<std::uint32_t>(number(text,1024U));
        else if(key=="--max-output-mib") options.maximum_mib=static_cast<std::uint32_t>(number(text,1024U));
        else if(key=="--memory-mib") options.memory_mib=static_cast<std::uint32_t>(number(text,2048U));
        else if(key=="--max-work-mpix") options.work_mpix=static_cast<std::uint32_t>(number(text,16384U));
        else if(key=="--count") options.request.candidate_budget=static_cast<std::uint32_t>(number(text,1024U));
        else if(key=="--epoch") options.request.epoch_size=static_cast<std::uint32_t>(number(text,64U));
        else if(key=="--frame") options.request.frame_index=number(text,4095U);
        else if(key=="--reference-frame") options.request.reference_frame=number(text,4095U);
        else if(key=="--seed") options.request.seed=RootSeed{number(text)};
        else if(key=="--first-ordinal") options.request.first_ordinal=number(text);
        else if(key=="--family") { const auto parsed=parse_gene_family(text); if(!parsed) throw std::runtime_error("unknown gene family"); options.request.family=*parsed; }
        else if(key=="--radius") {
            if(text=="low") options.request.initial_radius=MutationRadius::low;
            else if(text=="medium") options.request.initial_radius=MutationRadius::medium;
            else if(text=="high") options.request.initial_radius=MutationRadius::high;
            else throw std::runtime_error("unknown mutation radius");
        } else if(key=="--intent") { const auto parsed=parse_phenotype_search_mode(text); if(!parsed) throw std::runtime_error("unknown phenotype intent"); options.request.intent.mode=*parsed; }
        else if(key=="--direction-axis") options.request.intent.direction_axis=axis(text);
        else if(key=="--direction"||key=="--gene-direction") {
            if(text!="up"&&text!="down") throw std::runtime_error("direction must be up or down");
            if(key=="--direction") options.request.intent.direction=text=="up"?1:-1;
            else options.request.numeric_direction=text=="up"?1:-1;
        } else if(key=="--minimum-progress") options.request.intent.minimum_progress=static_cast<std::uint32_t>(number(text,65535U));
        else if(key=="--maximum-distance") options.request.intent.maximum_distance=number(text);
        else if(key=="--anchor-refresh") options.request.anchor_refresh_interval=static_cast<std::uint32_t>(number(text,1024U));
        else if(key=="--x-axis") options.request.grid.x_axis=axis(text);
        else if(key=="--y-axis") options.request.grid.y_axis=axis(text);
        else if(key=="--bins") options.request.grid.x_bins=options.request.grid.y_bins=static_cast<std::uint32_t>(number(text,32U));
        else if(key=="--x-min") options.request.grid.x_min=static_cast<std::uint32_t>(number(text,65535U));
        else if(key=="--x-max") options.request.grid.x_max=static_cast<std::uint32_t>(number(text,65535U));
        else if(key=="--y-min") options.request.grid.y_min=static_cast<std::uint32_t>(number(text,65535U));
        else if(key=="--y-max") options.request.grid.y_max=static_cast<std::uint32_t>(number(text,65535U));
        else if(key=="--constraint") {
            const auto fields=split(text,':'); if(fields.size()!=3U) throw std::runtime_error("constraint is axis:min:max");
            options.request.intent.constraints.push_back({axis(fields[0]),static_cast<std::uint32_t>(number(fields[1],65535U)),static_cast<std::uint32_t>(number(fields[2],65535U))});
        } else if(key=="--weights") {
            const auto fields=split(text,','); if(fields.size()!=8U) throw std::runtime_error("exactly eight distance weights are required");
            for(std::size_t n=0U;n<fields.size();++n) options.request.intent.weights.values[n]=static_cast<std::uint32_t>(number(fields[n],1024U));
        } else if(key=="--lock-operator") {
            const auto id=InstanceId::parse(text); if(!id) throw std::runtime_error("invalid lock instance ID"); options.request.locks.operators.push_back(*id);
        } else if(key=="--lock-parameter") {
            const auto colon=text.find(':'); if(colon==std::string::npos) throw std::runtime_error("parameter lock is ID:PARAMETER");
            const auto id=InstanceId::parse(text.substr(0U,colon)); if(!id) throw std::runtime_error("invalid lock instance ID");
            options.request.locks.parameters.push_back({*id,text.substr(colon+1U)});
        } else throw std::runtime_error("unknown option: "+key);
    }
    if(options.out.empty()) throw std::runtime_error("--out is required");
    if(options.workers==0U||options.stop_after==0U||options.maximum_mib==0U||options.memory_mib==0U||options.work_mpix==0U) throw std::runtime_error("resource counts must be positive");
    if(options.command=="verify"&&seen.contains("--stop-after")) throw std::runtime_error("verify replays every retained evaluation");
    if(options.command!="start"&&seen.contains("--fixed-radius")) throw std::runtime_error("resume cannot change radius policy");
    if(!options.genome.empty()&&seen.contains("--macro")) throw std::runtime_error("choose a genome or a macro");
    if(!options.source.empty()&&seen.contains("--pattern")) throw std::runtime_error("choose an image source or a generated pattern");
    return options;
}

struct Evaluated {
    CampaignEvaluation receipt;
    ImageBuffer image;
    std::optional<ImageBuffer> reference;
};
void admit(const ImageBuffer& source,const Genome& genome,const ExplorationCampaignRequest& request,const Options& options,const FaultRegistry& registry) {
    const auto pixels=source.bytes.size()/4U;
    const auto ticks=std::max(request.frame_index,request.reference_frame.value_or(0U))+1U;
    const auto visits=static_cast<std::uint64_t>(pixels)*ticks*std::max<std::size_t>(1U,genome.operators.size())*(request.candidate_budget+1ULL);
    if(visits>static_cast<std::uint64_t>(options.work_mpix)*1024U*1024U) throw std::runtime_error("campaign exceeds declared --max-work-mpix admission ceiling");
    const auto genome_bytes=serialize_canonical_genome(genome).size();
    const auto output=source.bytes.size()+16ULL*1024U*1024U+(request.candidate_budget+1ULL)*(source.bytes.size()*(request.reference_frame?2ULL:1ULL)+3ULL*genome_bytes+16384U);
    if(output>static_cast<std::uint64_t>(options.maximum_mib)*1024U*1024U) throw std::runtime_error("campaign exceeds --max-output-mib before writing");
    std::uint64_t history=0U;
    for(const auto& op:genome.operators) {
        if(!registry.find_temporal_executor(op.type_id)) continue;
        std::size_t estimate=source.bytes.size();
        if(const auto estimator=registry.find_history_estimator(op.type_id)) {
            if(const auto error=estimator(source,op,estimate)) throw std::runtime_error(*error);
        }
        history+=estimate;
    }
    // Conservative render admission estimate, separate from the core's hard
    // operator/history ceilings and the operating system's process accounting.
    const auto worker_bytes=128ULL*pixels+4ULL*source.bytes.size()+2ULL*history+16ULL*1024U*1024U;
    if(worker_bytes*options.workers+source.bytes.size()>static_cast<std::uint64_t>(options.memory_mib)*1024U*1024U) throw std::runtime_error("worker count exceeds --memory-mib working-set admission estimate");
}
Evaluated evaluate(const ImageBuffer& source,const Genome& genome,const ExplorationCampaignRequest& request,const std::uint64_t ordinal,const FaultRegistry& registry) {
    Evaluated result;
    const auto end=std::max(request.frame_index,request.reference_frame.value_or(0U))+1U;
    const auto rendered=render_pipeline_sequence(source,genome,registry,0U,end,[&](const std::uint64_t frame,const ImageBuffer& image) {
        if(frame==request.frame_index) result.image=image;
        if(request.reference_frame&&frame==*request.reference_frame) result.reference=image;
        return true;
    });
    if(!rendered.ok()) throw std::runtime_error("candidate render failed: "+rendered.error->message);
    const auto descriptor=describe_phenotype(result.image,result.reference?&*result.reference:nullptr);
    if(!descriptor.ok()) throw std::runtime_error(descriptor.error);
    result.receipt.ordinal=ordinal; result.receipt.genome_identity=genome_identity_hex(genome);
    result.receipt.pixel_identity=source_identity_hex(result.image); result.receipt.descriptor=*descriptor.descriptor;
    if(result.reference) result.receipt.reference_pixel_identity=source_identity_hex(*result.reference);
    return result;
}
template<class T> std::string array_json(const T& values) {
    std::string result="["; bool first=true;
    for(const auto value:values) { if(!first) result+=','; first=false; result+=std::to_string(value); }
    return result+"]";
}
std::string evaluation_json(const Evaluated& result,const ExplorationCampaign& campaign) {
    const auto& e=result.receipt; const auto& r=campaign.request();
    return "{\"campaign_evaluation_version\":1,\"campaign_identity\":"+quote(campaign.identity())+",\"source_identity\":"+quote(r.source_identity)+
      ",\"ordinal\":"+(e.ordinal==kCampaignAnchorOrdinal?std::string{"null"}:quote(std::to_string(e.ordinal)))+",\"frame\":"+std::to_string(r.frame_index)+
      ",\"reference_frame\":"+(r.reference_frame?std::to_string(*r.reference_frame):"null")+",\"genome_identity\":"+quote(e.genome_identity)+
      ",\"pixel_identity\":"+quote(e.pixel_identity)+",\"reference_pixel_identity\":"+(e.reference_pixel_identity?quote(*e.reference_pixel_identity):"null")+
      ",\"descriptor\":"+array_json(e.descriptor.values)+"}\n";
}
std::string specimen_stem(const std::uint64_t ordinal) {
    return ordinal==kCampaignAnchorOrdinal?"specimens/anchor":"specimens/"+padded(ordinal,8U);
}
void write_specimen(const fs::path& directory,const ExplorationCampaign& campaign,const Genome& genome,const Evaluated& result,const FaultRegistry& registry,const WriteMode mode) {
    const auto stem=specimen_stem(result.receipt.ordinal);
    write_file(directory/(stem+".bmp"),encode_bmp(result.image),mode);
    if(result.reference) write_file(directory/(stem+".reference.bmp"),encode_bmp(*result.reference),mode);
    write_file(directory/(stem+".genome.json"),serialize_canonical_genome(genome),mode);
    write_file(directory/(stem+".evaluation.json"),evaluation_json(result,campaign),mode);
    app::ProjectDocument project; project.source={"../source.bmp",campaign.request().source_identity,std::nullopt};
    project.genome=genome; project.session.proxy_enabled=false; app::LineageGraph lineage; std::string error;
    if(!lineage.reset_root(campaign.request().source_identity,genome,app::DerivationKind::imported_genome,registry.schema_registry(),&error)) throw std::runtime_error(error);
    project.lineage=lineage.state(); const auto serialized=app::serialize_project_canonical(project);
    if(!app::parse_project(serialized,registry.schema_registry()).ok()) throw std::logic_error("campaign project failed strict roundtrip");
    write_file(directory/(stem+".fmproj"),serialized,mode);
    if(result.receipt.ordinal!=kCampaignAnchorOrdinal) {
        const auto* candidate=campaign.candidate(result.receipt.ordinal);
        if(!candidate) throw std::logic_error("missing candidate derivation");
        write_file(directory/(stem+".exploration.json"),serialize_exploration_record(candidate->derivation.record),mode);
    }
}
const core::json::Value& member(const core::json::Value& object,const std::string_view key) {
    for(const auto& field:object.object) if(field.first==key) return field.second;
    throw std::runtime_error("missing checkpoint field: "+std::string{key});
}
std::string presentation_json(const core::json::Value& value) {
    using Type=core::json::ValueType;
    if(value.type==Type::string) return quote(value.text);
    if(value.type==Type::number) return value.text.size()>15U?quote(value.text):value.text;
    if(value.type==Type::boolean) return value.boolean?"true":"false";
    if(value.type==Type::null_value) return "null";
    std::string result=value.type==Type::array?"[":"{"; bool first=true;
    if(value.type==Type::array) for(const auto& child:value.array) { if(!first) result+=','; first=false; result+=presentation_json(child); }
    else for(const auto& field:value.object) { if(!first) result+=','; first=false; result+=quote(field.first)+":"+presentation_json(field.second); }
    return result+(value.type==Type::array?"]":"}");
}

std::string navigator_manifest(const ExplorationCampaign& campaign) {
    const auto checkpoint=core::json::parse(campaign.serialize_checkpoint());
    if(!checkpoint.value) throw std::logic_error("campaign emitted invalid checkpoint JSON");
    const auto& request=member(member(*checkpoint.value,"payload"),"request");
    std::string out="{\"navigator_version\":1,\"campaign_identity\":"+quote(campaign.identity())+",\"source_identity\":"+quote(campaign.request().source_identity)+
      ",\"intent\":"+presentation_json(request)+",\"grid\":"+presentation_json(member(request,"grid"))+",\"epochs\":[";
    bool first=true;
    for(const auto& epoch:campaign.epochs()) {
        if(!first) out+=',';
        first=false;
        out+="{\"epoch\":"+std::to_string(epoch.epoch)+",\"radius\":"+quote(mutation_radius_name(epoch.radius))+",\"next_radius\":"+quote(mutation_radius_name(epoch.next_radius))+
          ",\"occupied_before\":"+std::to_string(epoch.occupied_before)+",\"occupied_after\":"+std::to_string(epoch.occupied_after)+",\"admissible\":"+std::to_string(epoch.admissible)+
          ",\"rejected\":"+std::to_string(epoch.rejected)+",\"new_unique_pixels\":"+std::to_string(epoch.new_unique_pixels)+",\"intent_progress\":"+(epoch.intent_progress?"true":"false")+"}";
    }
    out+="],\"items\":[";
    std::map<std::uint64_t,const IlluminationCell*> cells;
    for(const auto& cell:campaign.archive().cells) for(const auto ordinal:cell.member_ordinals) cells.emplace(ordinal,&cell);
    const auto append=[&](const CampaignEvaluation& e,const CampaignCandidate* candidate) {
        if(candidate) out+=',';
        const auto assessment=assess_phenotype(e.descriptor,campaign.request().intent);
        if(!assessment.ok()) throw std::logic_error(assessment.error);
        out+="{\"ordinal\":"+(candidate?quote(std::to_string(e.ordinal)):"null")+",\"stem\":"+quote(specimen_stem(e.ordinal))+
          ",\"title\":"+quote(candidate?"Excavation "+std::to_string(e.ordinal):"Retained anchor")+",\"genome_identity\":"+quote(e.genome_identity)+",\"pixel_identity\":"+quote(e.pixel_identity)+
          ",\"frame\":"+std::to_string(campaign.request().frame_index)+",\"reference_frame\":"+(campaign.request().reference_frame?std::to_string(*campaign.request().reference_frame):"null")+
          ",\"descriptor\":"+array_json(e.descriptor.values)+",\"axes\":[";
        for(unsigned n=0U;n<7U;++n) {
            if(n) out+=',';
            const auto projected=project_phenotype(e.descriptor,static_cast<PhenotypeAxis>(n),PhenotypeAxis::brightness);
            out+=projected?std::to_string((*projected)[0]):"null";
        }
        out+="],\"parent_ordinal\":"+(candidate&&candidate->parent_ordinal?quote(std::to_string(*candidate->parent_ordinal)):"null")+
          ",\"parent_reason\":"+quote(candidate?campaign_parent_reason_name(candidate->parent_reason):"retained_anchor")+
          ",\"epoch\":"+(candidate?std::to_string(candidate->epoch):"null")+",\"radius\":"+(candidate?quote(mutation_radius_name(candidate->derivation.record.radius)):"null")+
          ",\"admissible\":"+(assessment.admissible?"true":"false")+",\"distance_components\":"+(assessment.distance?array_json(assessment.distance->components):"[]")+
          ",\"distance_total\":"+(assessment.distance?std::to_string(assessment.distance->weighted_total):"null")+
          ",\"directional_progress\":"+(assessment.directional_progress?std::to_string(*assessment.directional_progress):"null")+",\"failed_constraints\":[";
        for(std::size_t n=0U;n<assessment.failed_constraints.size();++n) { if(n) out+=','; out+=quote(phenotype_axis_name(assessment.failed_constraints[n])); }
        const auto cell=cells.find(e.ordinal);
        out+="],\"cell\":"+(cell==cells.end()?std::string{"null"}:"["+std::to_string(cell->second->x)+","+std::to_string(cell->second->y)+"]")+
          ",\"representative\":"+(cell!=cells.end()&&cell->second->representative_ordinal==e.ordinal?"true":"false")+"}";
    };
    CampaignEvaluation anchor; anchor.ordinal=kCampaignAnchorOrdinal; anchor.genome_identity=genome_identity_hex(campaign.anchor().genome);
    anchor.pixel_identity=campaign.anchor().pixel_identity; anchor.reference_pixel_identity=campaign.anchor().reference_pixel_identity; anchor.descriptor=campaign.anchor().descriptor;
    append(anchor,nullptr);
    for(const auto& evaluation:campaign.evaluations()) append(evaluation,campaign.candidate(evaluation.ordinal));
    return out+"],\"checkpoint\":\"campaign.checkpoint.json\",\"complete\":"+(campaign.progress().complete?"true":"false")+"}\n";
}
std::string campaign_source_provenance(const fs::path& directory,const ImageBuffer& source) {
    const auto recipe_path=directory/"source.recipe.json";
    std::string recipe_identity="null";
    if(fs::symlink_status(recipe_path).type()!=fs::file_type::not_found) {
        const auto recipe=read_file(recipe_path,16U*1024U);
        validate_generated_source_recipe(recipe,source);
        recipe_identity=quote(sha256_hex(recipe));
    }
    return "{\"campaign_source_version\":1,\"source_identity\":"+quote(source_identity_hex(source))+",\"generated_recipe_identity\":"+recipe_identity+"}\n";
}
void write_navigation(const fs::path& directory,const ExplorationCampaign& campaign,const WriteMode mode) {
    const auto manifest=navigator_manifest(campaign);
    const auto html=explore::navigator_html(manifest);
    if(mode==WriteMode::verify) {
        write_file(directory/"campaign.json",manifest,mode); write_file(directory/"OPEN-EXPLORATION.html",html,mode);
    } else {
        replace_checkpoint(directory/"campaign.json",manifest); replace_checkpoint(directory/"OPEN-EXPLORATION.html",html);
    }
}

void execute(const Options& options) {
    const auto registry=make_default_fault_registry();
    std::unique_ptr<OutputLease> lease;
    if(options.command!="start") {
        if(!fs::is_directory(options.out)) throw std::runtime_error("retained campaign directory is missing");
        if(options.command=="resume") lease=std::make_unique<OutputLease>(options.out);
    }
    ImageBuffer source; std::optional<ExplorationCampaign> held;
    const auto started=std::chrono::steady_clock::now();
    if(options.command=="start") {
        if(fs::exists(options.out)&&!fs::is_empty(options.out)) throw std::runtime_error("new campaign requires a new or empty output directory");
        std::optional<GeneratedSourceSpec> generated_spec;
        if(options.source.empty()) {
            generated_spec=GeneratedSourceSpec{}; generated_spec->pattern=options.pattern;
            auto generated=generate_source(*generated_spec); if(!generated.ok()) throw std::runtime_error(generated.error->message); source=std::move(*generated.image);
        } else source=load_source(options.source);
        Genome genome;
        if(!options.genome.empty()) genome=load_genome(options.genome,registry.schema_registry());
        else {
            auto expanded=expand_wave2_macro(options.macro,options.request.seed);
            if(!expanded) expanded=expand_fault_macro(options.macro,options.request.seed);
            if(!expanded) throw std::runtime_error("unknown anchor macro");
            genome=std::move(*expanded);
        }
        if(const auto error=validate_genome(genome,registry.schema_registry())) throw std::runtime_error(error->message);
        auto request=options.request; request.source_identity=source_identity_hex(source);
        admit(source,genome,request,options,registry);
        const auto evaluated=evaluate(source,genome,request,kCampaignAnchorOrdinal,registry);
        CampaignAnchor anchor{genome,evaluated.receipt.pixel_identity,evaluated.receipt.reference_pixel_identity,evaluated.receipt.descriptor};
        auto campaign=start_exploration_campaign(request,anchor,registry.schema_registry());
        if(!campaign.ok()) throw std::runtime_error(campaign.error);
        held=std::move(campaign.campaign);
        lease=std::make_unique<OutputLease>(options.out);
        write_file(options.out/"source.bmp",encode_bmp(source),WriteMode::create);
        if(generated_spec) write_file(options.out/"source.recipe.json",serialize_generated_source_spec(*generated_spec),WriteMode::create);
        write_file(options.out/"source.provenance.json",campaign_source_provenance(options.out,source),WriteMode::create);
        write_file(options.out/"campaign.plan.json",held->serialize_checkpoint(),WriteMode::create);
        write_specimen(options.out,*held,genome,evaluated,registry,WriteMode::create);
        write_file(options.out/"campaign.checkpoint.json",held->serialize_checkpoint(),WriteMode::create);
    } else {
        const auto source_path=options.out/"source.bmp";
        if(fs::symlink_status(source_path).type()==fs::file_type::not_found)
            throw std::runtime_error("retained campaign source.bmp is missing");
        source=load_bmp(source_path);
        auto resumed=resume_exploration_campaign(read_file(options.out/"campaign.checkpoint.json",kMaximumCampaignCheckpointBytes),registry.schema_registry());
        if(!resumed.ok()) throw std::runtime_error(resumed.error);
        held=std::move(resumed.campaign);
        // The immutable campaign request owns the source identity. Distinguish
        // changed normalized pixels from a damaged ancillary provenance record.
        // Both gates are mandatory and precede replay or persistent writes.
        if(source_identity_hex(source)!=held->request().source_identity) throw std::runtime_error("retained source identity changed");
        write_file(options.out/"source.provenance.json",campaign_source_provenance(options.out,source),WriteMode::verify);
        admit(source,held->anchor().genome,held->request(),options,registry);
        const auto initial=start_exploration_campaign(held->request(),held->anchor(),registry.schema_registry());
        if(!initial.ok()) throw std::runtime_error(initial.error);
        write_file(options.out/"campaign.plan.json",initial.campaign->serialize_checkpoint(),WriteMode::verify);
        const auto anchor=evaluate(source,held->anchor().genome,held->request(),kCampaignAnchorOrdinal,registry);
        if(anchor.receipt.pixel_identity!=held->anchor().pixel_identity||anchor.receipt.reference_pixel_identity!=held->anchor().reference_pixel_identity||anchor.receipt.descriptor!=held->anchor().descriptor) throw std::runtime_error("fresh CPU anchor disagrees with retained observation");
        write_specimen(options.out,*held,held->anchor().genome,anchor,registry,WriteMode::verify);
        for(const auto& receipt:held->evaluations()) {
            const auto* candidate=held->candidate(receipt.ordinal);
            if(!candidate||!candidate->derivation.genome) throw std::logic_error("checkpoint lost a candidate genome");
            admit(source,*candidate->derivation.genome,held->request(),options,registry);
            const auto fresh=evaluate(source,*candidate->derivation.genome,held->request(),receipt.ordinal,registry);
            if(fresh.receipt!=receipt) throw std::runtime_error("fresh CPU receipt disagrees at ordinal "+std::to_string(receipt.ordinal));
            write_specimen(options.out,*held,*candidate->derivation.genome,fresh,registry,WriteMode::verify);
        }
    }
    auto& campaign=*held;
    std::uint32_t newly_evaluated=0U;
    while(options.command!="verify"&&!campaign.progress().complete&&newly_evaluated<options.stop_after) {
        auto pending=campaign.pending_ordinals();
        pending.resize(std::min<std::size_t>({pending.size(),options.workers,options.stop_after-newly_evaluated}));
        if(pending.empty()) throw std::logic_error("incomplete campaign has no pending candidates");
        std::vector<std::future<Evaluated>> tasks;
        for(const auto ordinal:pending) {
            const auto* candidate=campaign.candidate(ordinal);
            if(!candidate||!candidate->derivation.genome) throw std::logic_error("planned candidate has no genome");
            admit(source,*candidate->derivation.genome,campaign.request(),options,registry);
            tasks.push_back(std::async(std::launch::async,[&source,&registry,genome=*candidate->derivation.genome,request=campaign.request(),ordinal] {
                return evaluate(source,genome,request,ordinal,registry);
            }));
        }
        std::vector<Evaluated> images; for(auto& task:tasks) images.push_back(task.get());
        std::vector<CampaignEvaluation> receipts;
        for(const auto& result:images) {
            const auto* candidate=campaign.candidate(result.receipt.ordinal);
            write_specimen(options.out,campaign,*candidate->derivation.genome,result,registry,WriteMode::resume);
            receipts.push_back(result.receipt);
        }
        if(const auto error=campaign.submit(receipts)) throw std::runtime_error(*error);
        replace_checkpoint(options.out/"campaign.checkpoint.json",campaign.serialize_checkpoint());
        newly_evaluated+=static_cast<std::uint32_t>(receipts.size());
    }
    write_navigation(options.out,campaign,options.command=="verify"?WriteMode::verify:WriteMode::resume);
    const auto progress=campaign.progress();
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
    std::cout<<(options.command=="verify"?"verified ":progress.complete?"completed ":"partial ")<<progress.evaluated<<" / "<<campaign.request().candidate_budget<<" candidates / "<<progress.occupied_cells<<" / "<<progress.total_cells<<" cells / "<<elapsed<<" ms\ncampaign "<<campaign.identity()<<"\n";
}
int run(const std::vector<fs::path>& args) {
    try { const auto options=parse(args); if(!options.command.empty()) execute(options); return 0; }
    catch(const std::exception& error) { std::cerr<<"FAULTMINE-explore: "<<error.what()<<'\n'; return 2; }
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv) { return run(faultmine::research::cli::arguments(argc,argv)); }
#else
int main(int argc,char** argv) { return run(faultmine::research::cli::arguments(argc,argv)); }
#endif
