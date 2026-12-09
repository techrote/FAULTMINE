#include "faultmine/score_review.hpp"
#include "tools/research_cli_common.hpp"
#include "tools/score_player_html.hpp"
#include "faultmine/sha256.hpp"
#include <set>
#include <memory>
#include <stdexcept>
namespace faultmine::research {
ScoreReviewResult export_score_review(const core::Score& score,const std::span<const core::ImageBuffer> sources,
    const core::FaultRegistry& registry,const ScoreReviewRequest& request,
    const std::function<bool(std::uint64_t,const core::ScoreFrameReceipt&)>& on_frame) {
    ScoreReviewResult result;
    try {
        if(const auto error=core::validate_score(score,registry.schema_registry())) throw std::runtime_error(error->path+": "+error->message);
        if(const auto error=core::validate_score_sources(score,sources)) throw std::runtime_error(error->path+": "+error->message);
        const auto begin=request.frame_begin,end=request.frame_end_exclusive;
        if(request.directory.empty()||begin>=end||end>score.frame_count||end-begin>512U||request.stop_after==0U) throw std::runtime_error("score review requires a directory and an in-range nonempty selection of at most512 frames");
        if(request.maximum_output_bytes==0U||request.maximum_output_bytes>1024ULL*1024U*1024U) throw std::runtime_error("score review output ceiling must be1 byte..1 GiB");
        if(request.mode==WriteMode::verify&&request.stop_after<end-begin) throw std::runtime_error("verification must replay the entire selected range");
        const auto canonical=core::serialize_canonical_score(score);
        std::uint64_t required=(end-begin)*(sources.front().bytes.size()+122U+4096U)+2ULL*canonical.size()+65536U;
        std::string trajectory_identity="null";
        if(request.trajectory) {
            if(const auto error=core::validate_score_trajectory(score,*request.trajectory,registry.schema_registry())) throw std::runtime_error(error->path+": "+error->message);
            required+=core::serialize_canonical_score_trajectory(*request.trajectory).size();
            trajectory_identity=cli::quote(core::score_trajectory_identity_hex(*request.trajectory));
        } else if(std::filesystem::symlink_status(request.directory/"piece.trajectory.json").type()!=std::filesystem::file_type::not_found) throw std::runtime_error("destination contains trajectory provenance absent from the requested score export");
        std::string manual_identity;
        if(request.manual_origin) {
            if(request.trajectory) throw std::runtime_error("manual score export cannot relabel a typed trajectory");
            if(const auto error=validate_manual_score_origin(score,*request.manual_origin,registry)) throw std::runtime_error(*error);
            required+=manual_score_origin_payload_bytes(score,*request.manual_origin);
            manual_identity=core::sha256_hex(serialize_manual_score_origin(score,*request.manual_origin));
        } else if(std::filesystem::symlink_status(manual_score_origin_path(request.directory/"piece.fmscore")).type()!=std::filesystem::file_type::not_found) throw std::runtime_error("destination contains manual provenance absent from this score export");
        for(const auto& source:sources) required+=source.bytes.size()+122U;
        if(request.source_provenance) {
            std::set<std::string> bound,actual;
            for(const auto& identity:request.source_provenance->bank_identities()) bound.insert(identity);
            for(const auto& source:score.sources) actual.insert(source.identity);
            if(bound!=actual) throw std::runtime_error("source provenance belongs to a different normalized source bank");
            required+=request.source_provenance->encoded_bytes();
        } else if(std::filesystem::symlink_status(request.directory/"source-provenance.json").type()!=std::filesystem::file_type::not_found||std::filesystem::symlink_status(request.directory/"origins").type()!=std::filesystem::file_type::not_found) {
            throw std::runtime_error("destination contains source provenance absent from the requested score export");
        }
        if(required>request.maximum_output_bytes) throw std::runtime_error("declared score export exceeds its output byte ceiling before any output is written");
        const auto identity=core::score_identity_hex(score);
        const auto provenance_identity=request.source_provenance?cli::quote(core::sha256_hex(request.source_provenance->ledger_bytes())):std::string{"null"};
        std::string plan="{\"score_export_version\":1,\"score_identity\":"+cli::quote(identity)+",\"begin\":"+std::to_string(begin)+",\"end\":"+std::to_string(end)+",\"format\":\"rgba-bitmap-v4\",\"canonical_authority\":\"CPU\",\"source_provenance_identity\":"+provenance_identity+",\"trajectory_identity\":"+trajectory_identity+"}\n";
        if(request.manual_origin) { plan.resize(plan.size()-2U); plan+=",\"manual_origin_identity\":"+cli::quote(manual_identity)+"}\n"; }
        std::unique_ptr<cli::OutputLease> lease;
        if(request.mode!=WriteMode::verify) lease=std::make_unique<cli::OutputLease>(request.directory);
        write_file(request.directory/"render.plan.json",plan,request.mode);
        save_score_bundle(request.directory/"piece.fmscore",score,sources,registry,request.mode==WriteMode::create?WriteMode::resume:request.mode,request.trajectory,request.manual_origin);
        if(request.source_provenance) save_generated_source_provenance(request.directory,*request.source_provenance,request.mode==WriteMode::create?WriteMode::resume:request.mode);
        std::string provenance_manifest="null";
        if(request.source_provenance) {
            provenance_manifest="{\"identity\":"+provenance_identity+",\"ledger_file\":\"source-provenance.json\",\"origins\":[";
            bool first=true;
            for(const auto& origin:request.source_provenance->origins()) {
                if(!first) provenance_manifest+=',';
                first=false;
                provenance_manifest+="{\"identity\":"+cli::quote(origin.identity)+",\"file\":"+cli::quote("origins/"+origin.identity+".bmp")+"}";
            }
            provenance_manifest+="]}";
        }
        const auto trajectory_manifest=request.trajectory?"{\"identity\":"+trajectory_identity+",\"file\":\"piece.trajectory.json\"}":std::string{"null"};
        std::string manifest="{\"score_export_version\":1,\"score_identity\":"+cli::quote(identity)+",\"begin\":"+std::to_string(begin)+",\"end\":"+std::to_string(end)+",\"source_provenance\":"+provenance_manifest+",\"trajectory\":"+trajectory_manifest+",\"frames\":[";
        if(request.manual_origin) {
            const auto frames_marker=manifest.rfind(",\"frames\":[");
            manifest.insert(frames_marker,",\"manual_origin\":{\"identity\":"+cli::quote(manual_identity)+",\"file\":\"piece.manual-origin.json\"}");
        }
        const auto rendered=core::render_score_sequence(score,sources,registry,begin,end,[&](const core::ScoreFrameReceipt& receipt,const core::ImageBuffer& image) {
            const auto stem="frames/frame-"+cli::padded(receipt.frame_index);
            const auto text=core::serialize_score_frame_receipt(receipt);
            write_file(request.directory/(stem+".bmp"),encode_bmp(image),request.mode);
            write_file(request.directory/(stem+".receipt.json"),text,request.mode);
            if(result.delivered_frames) manifest+=',';
            manifest+="{\"file\":"+cli::quote(stem+".bmp")+",\"receipt\":"+text+"}";
            ++result.delivered_frames;
            const bool proceed=!on_frame||on_frame(result.delivered_frames,receipt);
            return proceed&&result.delivered_frames<request.stop_after;
        });
        if(!rendered.ok()) throw std::runtime_error(rendered.error->path+": "+rendered.error->message);
        const bool all_frames=result.delivered_frames==end-begin;
        result.cancelled=!all_frames&&rendered.cancelled;
        if(all_frames) {
            manifest+="]}\n";
            write_file(request.directory/"frames.json",manifest,request.mode);
            write_file(request.directory/"OPEN-SCORE.html",score_player_html(manifest,canonical),request.mode);
            result.complete=true;
        }
    } catch(const std::exception& error) { result.error=error.what(); }
    return result;
}
}
