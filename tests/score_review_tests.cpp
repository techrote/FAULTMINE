#include "faultmine/score_review.hpp"
#include "faultmine/fault_catalogue.hpp"
#include "faultmine/temporal.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using namespace faultmine;
namespace fs=std::filesystem;
int failures{};
void expect(const bool value,const char* message) {
    if(!value) { ++failures; std::cerr<<"FAIL: "<<message<<'\n'; }
}
template<class F> void rejects(F action,const char* message) {
    bool failed=false; try { action(); } catch(const std::exception&) { failed=true; }
    expect(failed,message);
}
core::ImageBuffer source(const std::uint8_t value) {
    auto result=core::make_rgba8_image(2U,1U);
    result.image->bytes={value,value,value,255U,value,value,value,127U};
    return std::move(*result.image);
}
core::Genome genome(const std::uint64_t weight) {
    core::Genome result; result.root_seed={42U};
    core::OperatorInstance feedback; feedback.instance_id={7U,8U}; feedback.type_id=core::kFaultFeedbackBlend;
    feedback.parameters["amount_256"]=weight; result.operators.push_back(feedback); return result;
}
void review_callbacks(const fs::path& directory) {
    const auto registry=core::make_default_fault_registry();
    const std::array bank{source(0U),source(80U),source(160U)};
    core::Score score; score.frame_count=6U;
    for(const auto& image:bank) score.sources.push_back({core::source_identity_hex(image),image.width,image.height});
    score.keyframes={{0U,genome(128U),core::ScoreTransition::hold}};
    score.source_cues={{0U,{0U},1U,core::ScoreSourceMode::hold,true},{1U,{1U},1U,core::ScoreSourceMode::hold,false},
      {2U,{2U},1U,core::ScoreSourceMode::hold,false},{3U,{1U},1U,core::ScoreSourceMode::hold,true}};
    research::ScoreReviewRequest request; request.directory=directory/"callback"; request.frame_end_exclusive=6U;
    const auto partial=research::export_score_review(score,bank,registry,request,
      [](std::uint64_t delivered,const core::ScoreFrameReceipt&) { return delivered<2U; });
    expect(partial.ok()&&partial.cancelled&&!partial.complete&&partial.delivered_frames==2U,"callback cancellation retains exactly two completed CPU frames");
    expect(!fs::exists(request.directory/"OPEN-SCORE.html")&&!fs::exists(request.directory/"frames.json"),"partial review does not claim a complete playback manifest");
    expect(research::load_bmp(request.directory/"frames/frame-000001.bmp").bytes[0U]==40U,"independent scalar feedback survives partial export");
    request.mode=research::WriteMode::resume;
    const auto resumed=research::export_score_review(score,bank,registry,request);
    expect(resumed.ok()&&resumed.complete&&resumed.delivered_frames==6U,"resume fresh-replays earlier callback frames before completing");
    const std::array<std::uint8_t,6U> expected{0U,40U,100U,80U,80U,80U};
    for(std::size_t frame=0U;frame<expected.size();++frame) {
        const auto path=request.directory/("frames/frame-00000"+std::to_string(frame)+".bmp");
        expect(research::load_bmp(path).bytes[0U]==expected[frame],"exported pixels follow independent source-cut/history answer");
    }
    request.mode=research::WriteMode::verify;
    expect(research::export_score_review(score,bank,registry,request).ok(),"completed review verifies through the same canonical service");
    request.directory=directory/"subrange"; request.mode=research::WriteMode::create; request.frame_begin=2U; request.frame_end_exclusive=3U;
    const auto range=research::export_score_review(score,bank,registry,request);
    expect(range.ok()&&research::load_bmp(request.directory/"frames/frame-000002.bmp").bytes[0U]==100U,"subrange reconstructs preceding ticks instead of resetting");
    request.directory=directory/"error-callback"; request.frame_begin=0U; request.frame_end_exclusive=3U;
    const auto error=research::export_score_review(score,bank,registry,request,
      [](std::uint64_t,const core::ScoreFrameReceipt&)->bool { throw std::runtime_error("deliberate callback failure"); });
    expect(!error.ok()&&error.delivered_frames==1U&&!error.complete&&fs::exists(request.directory/"frames/frame-000000.receipt.json"),"callback exception retains completed receipt and reports failure");
    request.directory=directory/"unrelated"; fs::create_directories(request.directory);
    research::write_file(request.directory/"piece.trajectory.json","unrelated",research::WriteMode::create);
    expect(!research::export_score_review(score,bank,registry,request).ok()&&!fs::exists(request.directory/"render.plan.json"),"unrelated trajectory provenance rejected before plan publication");
    request.directory=directory/"dangling-provenance"; fs::create_directories(request.directory);
    std::error_code symlink_error; fs::create_symlink(request.directory/"absent-ledger",request.directory/"source-provenance.json",symlink_error);
    if(!symlink_error) expect(!research::export_score_review(score,bank,registry,request).ok()&&!fs::exists(request.directory/"render.plan.json"),"dangling source ledger is not absent provenance");
    request.directory=directory/"terminal-collision"; request.frame_begin=0U; request.frame_end_exclusive=1U;
    research::write_file(request.directory/"OPEN-SCORE.html","an existing unrelated player",research::WriteMode::create);
    const auto collision=research::export_score_review(score,bank,registry,request);
    expect(!collision.ok()&&!collision.complete&&collision.delivered_frames==1U,"terminal publication failure reports incomplete despite delivering every selected frame");
}
void trajectories(const fs::path& directory) {
    const auto registry=core::make_default_fault_registry(); const std::array bank{source(80U)};
    core::ScoreTrajectoryScene scene; scene.sources={{core::source_identity_hex(bank[0U]),2U,1U}};
    core::ScoreTrajectoryLayout layout; layout.frame_count=7U; layout.keyframe_frames={0U,2U,6U};
    const auto built=core::make_morph_score_trajectory(genome(0U),genome(256U),registry.schema_registry(),{},layout,scene);
    expect(built.ok(),"two-parent trajectory fixture derives ordinary score"); if(!built.ok()) return;
    const auto path=directory/"trajectory/piece.fmscore";
    research::save_score_bundle(path,*built.score,bank,registry,research::WriteMode::create,&*built.derivation);
    const auto loaded=research::load_score_bundle(path,registry);
    expect(loaded.trajectory&&core::serialize_canonical_score_trajectory(*loaded.trajectory)==core::serialize_canonical_score_trajectory(*built.derivation),"bundle retains exact canonical ordered-parent trajectory recipe");
    research::ScoreReviewRequest request; request.directory=directory/"trajectory-review"; request.frame_end_exclusive=7U; request.trajectory=&*built.derivation;
    expect(research::export_score_review(*built.score,bank,registry,request).ok(),"trajectory review exports derived score and proof together");
    expect(research::read_file(request.directory/"piece.trajectory.json",core::kMaximumScoreTrajectoryJsonBytes)==core::serialize_canonical_score_trajectory(*built.derivation),"export proof is byte-identical canonical derivation");
    request.mode=research::WriteMode::verify;
    expect(research::export_score_review(*built.score,bank,registry,request).ok(),"trajectory review replay verifies exact proof");
    request.trajectory=nullptr;
    expect(!research::export_score_review(*built.score,bank,registry,request).ok(),"removing lineage metadata cannot reuse a trajectory export");
    auto wrong=*built.derivation; wrong.ordered_parents[1U].root_seed.value^=1U; request.trajectory=&wrong;
    request.directory=directory/"false-trajectory"; request.mode=research::WriteMode::create;
    expect(!research::export_score_review(*built.score,bank,registry,request).ok()&&!fs::exists(request.directory),"false ordered-parent proof rejected before output directory creation");
    request.trajectory=&*built.derivation; request.maximum_output_bytes=1U;
    expect(!research::export_score_review(*built.score,bank,registry,request).ok()&&!fs::exists(request.directory),"output budget includes complete derivation before writes");
    research::replace_checkpoint(research::score_trajectory_path(path),core::serialize_canonical_score_trajectory(wrong));
    rejects([&] { (void)research::load_score_bundle(path,registry); },"altered trajectory parent cannot load as valid provenance");
}
} // namespace
int main() {
    const auto directory=fs::temp_directory_path()/("faultmine-score-review-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try { review_callbacks(directory); trajectories(directory); }
    catch(const std::exception& error) { ++failures; std::cerr<<"FAIL: "<<error.what()<<'\n'; }
    std::error_code ignored; fs::remove_all(directory,ignored);
    if(!failures) std::cout<<"Score review callback, history, proof and admission contracts passed\n";
    return failures?1:0;
}
