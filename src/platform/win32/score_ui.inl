// Thin native presentation and authoring controls; all pixels remain CPU-owned.
#include "faultmine/temporal_analysis.hpp"
#include "faultmine/temporal_corruption_recipes.hpp"

namespace faultmine::platform::win32 {
namespace {
constexpr UINT kScoreOpen=2301U,kScoreClose=2302U,kScoreExportStill=2303U,kScoreExportSequence=2304U;
constexpr UINT kScoreDraftBegin=2310U,kScoreDraftMorph=2311U,kScoreDraftHold=2312U,kScoreDraftSourceCarry=2313U,kScoreDraftSourceReset=2314U;
constexpr UINT kScoreDraftResetAll=2315U,kScoreDraftResetSelected=2316U,kScoreDraftSave=2317U,kScoreDraftPreview=2318U,kScoreDraftDuration=2319U;
constexpr UINT kScoreTrajectoryFirst=2320U;
constexpr UINT kScoreDraftAdopt=2324U,kScoreDraftReplace=2325U;
constexpr UINT kWave2MacroFirst=2340U,kGeneratedSourceFirst=2350U,kScoreScroll=2370U;
constexpr UINT kScoreAnalyze=2380U,kScoreAnalysisStop=2381U,kScoreAnalysisClear=2382U,kScoreAnalysisSave=2383U;
constexpr UINT kScorePinA=2384U,kScoreCompare=2385U,kScoreContact=2386U,kScoreLagFirst=2390U,kScoreThresholdFirst=2395U;
constexpr UINT kTemporalCorruptionMacroFirst=2410U;
constexpr std::size_t kScoreStudioMemoryLimit=512U*1024U*1024U;
constexpr std::size_t kScoreStudioPreviewReserve=16U*1024U*1024U;
struct ScoreStripSample { std::uint64_t frame{}; core::ImageBuffer thumbnail; std::string frame_identity; };
struct ScoreAnalysisUi {
    std::unique_ptr<core::ScoreCursor> cursor;
    std::unique_ptr<core::TemporalAnalyzer> analyzer;
    std::vector<ScoreStripSample> strip;
    std::optional<core::ImageBuffer> contact;
    UINT_PTR timer_id{};
    bool running{},failed{};
    std::size_t replay_peak_bytes{},combined_peak_bytes{};
};
struct SavedScoreControl { HWND window{}; bool enabled{},visible{}; };
struct ScoreUiState {
    std::unique_ptr<core::ScoreCursor> cursor;
    std::optional<core::ScoreRenderResult> rendered;
    std::optional<app::SessionModel> saved_session;
    std::optional<research::GeneratedSourceProvenance> source_provenance;
    const research::GeneratedSourceProvenance* borrowed_source_provenance{};
    std::optional<core::ScoreTrajectoryDerivation> trajectory;
    std::optional<research::ManualScoreOrigin> manual_origin;
    std::filesystem::path saved_project_path,score_path;
    std::uint64_t frame{};
    bool show_source{},show_contact{},show_comparison{};
    core::TemporalAnalysisSpec analysis_spec;
    ScoreAnalysisUi analysis;
    std::optional<ScoreStripSample> comparison_a;
    std::vector<SavedScoreControl> controls;
    std::vector<UINT> disabled_menu_items;
    HWND inspector{},band{},scroll{};
    std::array<HWND,13U> buttons{};
};
ScoreUiState g_score_ui;
app::ScoreAuthoringModel g_score_draft;
std::optional<research::ManualScoreOrigin> g_score_draft_origin;
std::optional<research::GeneratedSourceProvenance> g_score_draft_source_provenance;
const research::GeneratedSourceProvenance* score_source_provenance() noexcept {
    return g_score_ui.source_provenance?&*g_score_ui.source_provenance:g_score_ui.borrowed_source_provenance;
}
std::wstring score_analysis_inspector();
std::wstring score_analysis_cues();
core::ImageBuffer score_comparison_image();
void score_analysis_stop(MainWindow& owner);

void score_status(MainWindow& owner,const std::wstring& extra={}) {
    if(!g_score_ui.cursor) return;
    const auto& score=g_score_ui.cursor->score();
    std::wstring title=L"FAULTMINE | SCORE "+g_score_ui.score_path.filename().wstring()+L" | frame "+std::to_wstring(g_score_ui.frame)+L" / "+std::to_wstring(score.frame_count-1U);
    title+=g_temporal_ui.playing?L" | PLAY":L" | PAUSE";
    title+=(g_score_ui.show_contact||g_score_ui.show_comparison)?L" | presentation comparison | Draft/HOLD":L" | CPU canonical | Draft/HOLD";
    SetWindowTextW(owner.hwnd_,title.c_str());
    std::wstring status=L"Authored score | "+std::to_wstring(score.frame_count)+L" frames | "+std::to_wstring(score.keyframes.size())+L" keys | "+std::to_wstring(score.sources.size())+L" identified sources";
    status+=extra.empty()?L" | Space plays, arrows seek, B shows source, Close restores the editor":L" | "+extra;
    if(g_score_ui.analysis.running&&g_score_ui.analysis.analyzer) status+=L" | Analysis "+std::to_wstring(g_score_ui.analysis.analyzer->report().frames.size())+L"/"+std::to_wstring(score.frame_count)+L"; Stop or Esc pauses";
    SetWindowTextW(owner.status_,status.c_str());
}
int score_button_width(const std::size_t index) noexcept {
    return (index==5U||index==7U||index==12U)?110:70;
}
POINT score_minimum_outer_size(MainWindow& owner) {
    // Next-fit packing uses the actual created button widths and the same
    // fixed gaps as score_layout. Three rows fit wholly inside the tray.
    std::array<int,13U> widths{};
    int largest=0,total=20;
    for(std::size_t index=0U;index<widths.size();++index) {
        RECT button{};
        widths[index]=GetWindowRect(g_score_ui.buttons[index],&button)?
            static_cast<int>(std::max<LONG>(1L,button.right-button.left)):score_button_width(index);
        largest=std::max(largest,widths[index]); total+=widths[index]+8;
    }
    int canvas=largest+20;
    for(;canvas<total;++canvas) {
        int x=12,rows=1;
        for(const auto width:widths) {
            if(x>12&&x+width>canvas-8) { x=12; ++rows; }
            x+=width+8;
        }
        if(rows<=3) break;
    }
    RECT inspector{};
    const auto inspector_width=GetWindowRect(g_score_ui.inspector,&inspector)?
        std::max<LONG>(1L,inspector.right-inspector.left)+24L:static_cast<LONG>(kEditorWidth);
    RECT bounds{0L,0L,static_cast<LONG>(canvas)+inspector_width,
        static_cast<LONG>(kTrayHeight+kStatusHeight+128)};
    if(!AdjustWindowRectEx(&bounds,static_cast<DWORD>(GetWindowLongPtrW(owner.hwnd_,GWL_STYLE)),
        GetMenu(owner.hwnd_)!=nullptr,static_cast<DWORD>(GetWindowLongPtrW(owner.hwnd_,GWL_EXSTYLE)))) {
        throw std::runtime_error("could not compute native score minimum window bounds");
    }
    return {bounds.right-bounds.left,bounds.bottom-bounds.top};
}
void score_layout(MainWindow& owner) {
    if(!g_score_ui.cursor) return;
    owner.renderer_.set_presentation_insets(static_cast<std::uint32_t>(kEditorWidth),static_cast<std::uint32_t>(kTrayHeight+kStatusHeight));
    RECT client{}; GetClientRect(owner.hwnd_,&client);
    const int width=std::max<LONG>(1L,client.right),height=std::max<LONG>(1L,client.bottom);
    const int canvas=std::max(1,width-kEditorWidth),top=std::max(0,height-kTrayHeight-kStatusHeight);
    MoveWindow(g_score_ui.inspector,canvas+12,12,kEditorWidth-24,std::max(1,height-kStatusHeight-24),TRUE);
    MoveWindow(g_score_ui.band,12,top+8,std::max(1,canvas-24),80,TRUE);
    MoveWindow(g_score_ui.scroll,12,top+96,std::max(1,canvas-24),22,TRUE);
    int x=12,y=top+128;
    for(std::size_t i=0U;i<g_score_ui.buttons.size();++i) {
        const int button_width=score_button_width(i);
        if(x>12&&x+button_width>canvas-8) { x=12; y+=34; }
        MoveWindow(g_score_ui.buttons[i],x,y,button_width,28,TRUE); x+=button_width+8;
    }
}
void score_update_inspector(MainWindow& owner) {
    if(!g_score_ui.cursor||!g_score_ui.rendered) return;
    const auto& receipt=*g_score_ui.rendered->receipt;
    const auto& score=g_score_ui.cursor->score();
    const auto* plan=g_score_ui.cursor->frame_plan(receipt.frame_index);
    std::wstring text=L"AUTHORED SCORE\r\n\r\nFrame "+std::to_wstring(receipt.frame_index)+L" / "+std::to_wstring(score.frame_count-1U)+L"\r\nSource index "+std::to_wstring(receipt.source_index);
    const auto replay=g_score_ui.cursor->stats();
    text+=L"\r\nReplay ticks "+std::to_wstring(replay.executed_ticks)+L"; history restarts "+std::to_wstring(replay.history_restarts)+L"\r\n"+score_analysis_inspector();
    const auto digest=[](const std::string& value) { return utf8_to_wide(value.substr(0U,32U))+L"\r\n"+utf8_to_wide(value.substr(32U)); };
    text+=L"\r\nSource cue at "+std::to_wstring(receipt.source_cue_frame)+L"\r\n\r\nScore\r\n"+digest(receipt.score_identity);
    text+=L"\r\n\r\nCurrent genome\r\n"+digest(receipt.genome_identity)+L"\r\n\r\nFrame identity\r\n"+digest(receipt.frame_identity);
    text+=L"\r\n\r\nNormalized source\r\n"+digest(receipt.source_identity);
    if(g_score_ui.manual_origin) text+=L"\r\n\r\nMANUAL CONTINUATION\r\n"+std::to_wstring(g_score_ui.manual_origin->ordered_ancestors.size())+L" ordered parent score snapshots retained. Typed proofs belong to their original parents.\r\n";
    text+=L"\r\n\r\nThe complete score reconstructs history. Its current genome alone does not.\r\n\r\n";
    if(plan) for(const auto& op:plan->genome.operators) text+=utf8_to_wide(op.type_id)+(op.enabled?L"\r\n":L" (bypassed)\r\n");
    SetWindowTextW(g_score_ui.inspector,text.c_str());
    std::wstring cues=L"GENOME KEYS  ";
    for(const auto& key:score.keyframes) cues+=std::to_wstring(key.frame)+(key.transition==core::ScoreTransition::morph?L" morph   ":L" hold   ");
    cues+=L"\r\nSOURCE CUTS  ";
    for(const auto& cue:score.source_cues) cues+=std::to_wstring(cue.frame)+(cue.reset_history?L" RESET   ":L" CARRY   ");
    cues+=L"\r\nHISTORY RESETS  ";
    if(score.reset_cues.empty()) cues+=L"none";
    for(const auto& cue:score.reset_cues) cues+=std::to_wstring(cue.frame)+(cue.operators.empty()?L" all   ":L" selected   ");
    cues+=L"\r\n\r\n";
    if(!g_score_ui.show_contact&&!g_score_ui.show_comparison) cues+=g_score_ui.show_source?L"Showing the exact current normalized source.":L"Showing the authoritative CPU frame. D3D11 only presents it.";
    cues+=score_analysis_cues();
    SetWindowTextW(g_score_ui.band,cues.c_str());
    SCROLLINFO scroll{sizeof(SCROLLINFO),SIF_RANGE|SIF_PAGE|SIF_POS,0,static_cast<int>(score.frame_count-1U),1U,static_cast<int>(g_score_ui.frame),0};
    SetScrollInfo(g_score_ui.scroll,SB_CTL,&scroll,TRUE);
    SetWindowTextW(g_score_ui.buttons[3],g_temporal_ui.playing?L"Pause":L"Play");
    SetWindowTextW(g_score_ui.buttons[4],g_score_ui.show_source?L"Result":L"Source");
    SetWindowTextW(g_score_ui.buttons[7],g_score_ui.analysis.running?L"Analyzing...":L"Analyze/resume");
    EnableWindow(g_score_ui.buttons[7],g_score_ui.analysis.running?FALSE:TRUE);
    EnableWindow(g_score_ui.buttons[8],g_score_ui.analysis.running?TRUE:FALSE);
    EnableWindow(g_score_ui.buttons[10],g_score_ui.comparison_a?TRUE:FALSE);
    EnableWindow(g_score_ui.buttons[11],g_score_ui.analysis.contact?TRUE:FALSE);
    score_status(owner);
}
void score_upload(MainWindow& owner) {
    if(!g_score_ui.cursor||!g_score_ui.rendered) return;
    const auto& result=*g_score_ui.rendered;
    if(g_score_ui.show_contact&&g_score_ui.analysis.contact) {
        if(const auto error=owner.renderer_.upload_image(*g_score_ui.analysis.contact)) throw std::runtime_error(*error);
    } else if(g_score_ui.show_comparison&&g_score_ui.comparison_a) {
        const auto comparison=score_comparison_image();
        if(const auto error=owner.renderer_.upload_image(comparison)) throw std::runtime_error(*error);
    } else {
        const auto& image=g_score_ui.show_source?g_score_ui.cursor->sources()[result.receipt->source_index]:*result.image;
        if(const auto error=owner.renderer_.upload_image(image)) throw std::runtime_error(*error);
    }
    score_update_inspector(owner); InvalidateRect(owner.hwnd_,nullptr,FALSE);
}
void score_seek(MainWindow& owner,const std::uint64_t requested) {
    if(!g_score_ui.cursor) return;
    const auto frame=std::min(requested,g_score_ui.cursor->score().frame_count-1U);
    auto current=g_score_ui.cursor->current_frame();
    if(current&&frame<*current) { g_score_ui.cursor->reset(); current.reset(); }
    const bool long_seek=!current?frame>8U:frame-*current>8U;
    if(long_seek) (void)GetAsyncKeyState(VK_ESCAPE);
    bool cancelled=false; auto progress_time=GetTickCount64();
    do {
        const auto next=current?std::min(frame,*current+1U):0U;
        auto rendered=g_score_ui.cursor->seek(next);
        if(!rendered.ok()) throw std::runtime_error(rendered.error->path+": "+rendered.error->message);
        current=next; g_score_ui.frame=next; g_score_ui.rendered=std::move(rendered); owner.session_.seek_frame(next);
        if(long_seek&&next<frame) {
            const auto now=GetTickCount64();
            if(now-progress_time>=100U) {
                score_status(owner,L"Replaying frame "+std::to_wstring(next)+L" / "+std::to_wstring(frame)+L". Esc stops after a complete frame.");
                UpdateWindow(owner.status_); progress_time=now;
            }
            if((GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0) { cancelled=true; break; }
        }
    } while(*current<frame);
    score_upload(owner);
    if(cancelled) score_status(owner,L"Seek stopped at complete canonical frame "+std::to_wstring(*current)+L".");
}
#include "temporal_studio_ui.inl"
BOOL CALLBACK collect_score_control(const HWND child,const LPARAM context) {
    auto& controls=*reinterpret_cast<std::vector<SavedScoreControl>*>(context);
    controls.push_back({child,IsWindowEnabled(child)!=FALSE,(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=0});
    return TRUE;
}
void score_hide_editor(MainWindow& owner) {
    EnumChildWindows(owner.hwnd_,collect_score_control,reinterpret_cast<LPARAM>(&g_score_ui.controls));
    for(const auto& control:g_score_ui.controls) if(control.window!=owner.status_) { EnableWindow(control.window,FALSE); ShowWindow(control.window,SW_HIDE); }
    const auto disable=[&](const UINT command) {
        const auto state=GetMenuState(owner.menu_,command,MF_BYCOMMAND);
        if(state!=static_cast<UINT>(-1)&&(state&(MF_DISABLED|MF_GRAYED))==0U) {
            g_score_ui.disabled_menu_items.push_back(command); EnableMenuItem(owner.menu_,command,MF_BYCOMMAND|MF_GRAYED);
        }
    };
    for(const auto command:{command_open_image,command_open_project,command_save_project,command_save_project_as,command_export,command_undo,command_redo,command_proxy,command_toggle_effects,command_reroll}) disable(command);
    for(UINT command=1301U;command<=1410U;++command) disable(command);
    for(UINT command=kCommandExportStill;command<=kCommandExportOverwrite;++command) disable(command);
    for(UINT command=kCommandResearchFirst;command<kCommandResearchFirst+core::fault_macro_names().size();++command) disable(command);
    for(UINT command=kWave2MacroFirst;command<kWave2MacroFirst+core::wave2_macro_names().size();++command) disable(command);
    for(UINT command=kTemporalCorruptionMacroFirst;command<kTemporalCorruptionMacroFirst+core::temporal_corruption_macro_names().size();++command) disable(command);
    for(UINT command=kGeneratedSourceFirst;command<kGeneratedSourceFirst+core::generated_source_patterns().size();++command) disable(command);
    for(UINT command=kScoreDraftBegin;command<=kScoreDraftDuration;++command) disable(command);
    for(UINT command=kScoreTrajectoryFirst;command<kScoreTrajectoryFirst+4U;++command) disable(command);
    disable(kScoreDraftReplace);
    DrawMenuBar(owner.hwnd_);
}
void score_create_controls(MainWindow& owner) {
    const auto make=[&](const wchar_t* klass,const wchar_t* text,const DWORD style,const UINT command) {
        const auto child=CreateWindowExW(0U,klass,text,WS_CHILD|WS_VISIBLE|style,0,0,100,30,owner.hwnd_,reinterpret_cast<HMENU>(static_cast<UINT_PTR>(command)),owner.instance_,nullptr);
        if(!child) throw std::runtime_error("could not create native score control");
        owner.set_default_font(child); return child;
    };
    g_score_ui.inspector=make(L"EDIT",L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,0U);
    g_score_ui.band=make(L"EDIT",L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,0U);
    g_score_ui.scroll=make(L"SCROLLBAR",L"",SBS_HORZ,kScoreScroll);
    const std::array<UINT,13U> commands{kCommandTemporalReset,kCommandTemporalStepBackward,kCommandTemporalStepForward,kCommandTemporalPlay,command_before,kScoreExportStill,kScoreClose,kScoreAnalyze,kScoreAnalysisStop,kScorePinA,kScoreCompare,kScoreContact,kScoreDraftAdopt};
    const std::array<const wchar_t*,13U> labels{L"Frame 0",L"-1",L"+1",L"Play",L"Source",L"Export frame",L"Close",L"Analyze/resume",L"Stop",L"Pin A",L"A/B",L"Strip",L"Edit draft"};
    for(std::size_t i=0U;i<commands.size();++i) g_score_ui.buttons[i]=make(L"BUTTON",labels[i],BS_PUSHBUTTON,commands[i]);
    score_layout(owner);
    const auto minimum=score_minimum_outer_size(owner);
    RECT current{};
    if(!GetWindowRect(owner.hwnd_,&current)) throw std::runtime_error("score window bounds are unavailable");
    const auto width=current.right-current.left,height=current.bottom-current.top;
    if(width<minimum.x||height<minimum.y) {
        if(!SetWindowPos(owner.hwnd_,nullptr,0,0,std::max(width,minimum.x),std::max(height,minimum.y),
            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) {
            throw std::runtime_error("could not expand the score window to show its controls");
        }
    }
}
void close_score_document(MainWindow& owner) {
    if(!g_score_ui.cursor) return;
    owner.renderer_.set_presentation_insets(0U,0U);
    score_analysis_stop(owner);
    g_temporal_ui.playing=false; update_timer(owner);
    DestroyWindow(g_score_ui.inspector); DestroyWindow(g_score_ui.band); DestroyWindow(g_score_ui.scroll);
    for(const auto button:g_score_ui.buttons) if(button) DestroyWindow(button);
    if(g_score_ui.saved_session) owner.session_=std::move(*g_score_ui.saved_session);
    owner.project_path_=std::move(g_score_ui.saved_project_path);
    for(const auto command:g_score_ui.disabled_menu_items) EnableMenuItem(owner.menu_,command,MF_BYCOMMAND|MF_ENABLED);
    for(const auto& control:g_score_ui.controls) if(IsWindow(control.window)) {
        EnableWindow(control.window,control.enabled?TRUE:FALSE);
        ShowWindow(control.window,control.visible?SW_SHOW:SW_HIDE);
        std::array<wchar_t,128U> klass{}; GetClassNameW(control.window,klass.data(),static_cast<int>(klass.size()));
        if(std::wstring_view{klass.data()}==kTrayClassName) PostMessageW(control.window,kTrayRenderMessage,0U,0U);
    }
    g_score_ui={};
    owner.refresh_editor_controls(); owner.schedule_render(); owner.update_title(); DrawMenuBar(owner.hwnd_);
}
void open_score_cursor(MainWindow& owner,std::unique_ptr<core::ScoreCursor> cursor,const std::filesystem::path& path,
    std::optional<research::GeneratedSourceProvenance> provenance=std::nullopt,
    std::optional<core::ScoreTrajectoryDerivation> trajectory=std::nullopt,
    std::optional<research::ManualScoreOrigin> manual_origin=std::nullopt,
    const research::GeneratedSourceProvenance* borrowed_provenance=nullptr) {
    if(!cursor) throw std::runtime_error("score cursor is missing");
    auto first=cursor->seek(0U);
    if(!first.ok()) throw std::runtime_error(first.error->message);
    const auto& source=cursor->sources()[first.receipt->source_index];
    app::SessionModel viewport; std::string error;
    if(!viewport.set_source(source,first.receipt->source_identity,path,&error)) throw std::runtime_error(error);
    viewport.set_proxy_enabled(false); viewport.set_fit_view();
    if(!viewport.promote_exploration_genome(cursor->score().keyframes.front().genome,&error)) throw std::runtime_error(error);
    if(g_score_ui.cursor) close_score_document(owner);
    g_temporal_ui.playing=false; update_timer(owner);
    g_score_ui.saved_session=std::move(owner.session_); g_score_ui.saved_project_path=std::move(owner.project_path_);
    owner.session_=std::move(viewport); g_score_ui.cursor=std::move(cursor); g_score_ui.score_path=path;
    g_score_ui.source_provenance=std::move(provenance); g_score_ui.borrowed_source_provenance=borrowed_provenance;
    g_score_ui.trajectory=std::move(trajectory); g_score_ui.manual_origin=std::move(manual_origin);
    g_score_ui.rendered=std::move(first); g_score_ui.frame=0U;
    try { score_hide_editor(owner); score_create_controls(owner); score_upload(owner); }
    catch(...) { close_score_document(owner); throw; }
}
bool choose_score_path(MainWindow& owner,std::filesystem::path& path,const bool save,const wchar_t* default_name=L"authored-piece.fmscore") {
    std::array<wchar_t,32768U> filename{};
    if(save) std::copy_n(default_name,std::min<std::size_t>(std::wcslen(default_name),filename.size()-1U),filename.data());
    OPENFILENAMEW dialog{}; dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=owner.hwnd_;
    dialog.lpstrFilter=L"FAULTMINE authored score\0*.fmscore\0All files\0*.*\0\0"; dialog.lpstrDefExt=L"fmscore";
    dialog.lpstrFile=filename.data(); dialog.nMaxFile=static_cast<DWORD>(filename.size());
    dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|(save?0U:OFN_FILEMUSTEXIST);
    if((save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog))==FALSE) return false;
    path=filename.data(); return true;
}
void open_score_ui(MainWindow& owner) {
    std::filesystem::path path; if(!choose_score_path(owner,path,false)) return;
    auto bundle=research::load_score_bundle(path,owner.session_.registry());
    auto provenance=research::load_generated_source_provenance(path.parent_path(),bundle.sources);
    auto created=core::create_score_cursor(std::move(bundle.score),std::move(bundle.sources),owner.session_.registry());
    if(!created.ok()) throw std::runtime_error(created.error->path+": "+created.error->message);
    open_score_cursor(owner,std::move(created.cursor),path,std::move(provenance),std::move(bundle.trajectory),std::move(bundle.manual_origin));
}
void export_score_ui(MainWindow& owner,const bool sequence) {
    if(!g_score_ui.cursor) throw std::runtime_error("open or preview a score before exporting its review bundle");
    g_temporal_ui.playing=false; update_timer(owner);
    std::uint64_t begin=g_score_ui.frame,end=begin+1U;
    if(sequence&&!prompt_frame_range(owner,0U,begin,end,std::min<std::uint64_t>(512U,g_score_ui.cursor->score().frame_count),L"Export score review range")) return;
    std::array<wchar_t,32768U> filename{};
    const std::wstring default_name=L"score-review-"+std::to_wstring(begin)+L"-"+std::to_wstring(end-1U);
    std::copy_n(default_name.c_str(),default_name.size(),filename.data());
    OPENFILENAMEW dialog{}; dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=owner.hwnd_;
    dialog.lpstrTitle=L"Name a new score review directory"; dialog.lpstrFilter=L"Score review directory\0*\0\0";
    dialog.lpstrFile=filename.data(); dialog.nMaxFile=static_cast<DWORD>(filename.size()); dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetSaveFileNameW(&dialog)==FALSE) return;
    research::ScoreReviewRequest request; request.directory=filename.data(); request.frame_begin=begin; request.frame_end_exclusive=end;
    request.source_provenance=score_source_provenance();
    request.trajectory=g_score_ui.trajectory?&*g_score_ui.trajectory:nullptr;
    request.manual_origin=g_score_ui.manual_origin?&*g_score_ui.manual_origin:nullptr;
    (void)GetAsyncKeyState(VK_ESCAPE);
    const auto exported=research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),owner.session_.registry(),request,
      [&](const std::uint64_t completed,const core::ScoreFrameReceipt&) {
        score_status(owner,L"Export "+std::to_wstring(completed)+L" / "+std::to_wstring(end-begin)+L". Esc cancels after this frame.");
        UpdateWindow(owner.status_); return (GetAsyncKeyState(VK_ESCAPE)&0x8000)==0;
      });
    if(!exported.ok()) throw std::runtime_error(*exported.error);
    score_status(owner,(exported.complete?L"Exported review: ":L"Partial review retained: ")+request.directory.wstring());
}
void report_draft(MainWindow& owner,const std::string& action) {
    const auto* score=g_score_draft.score();
    owner.transient_status_=action;
    if(score) owner.transient_status_+=" | SCORE DRAFT "+std::to_string(score->frame_count)+" frames, "+std::to_string(score->keyframes.size())+" keys, "+std::to_string(score->sources.size())+" sources";
    if(!g_score_draft.adopted_origin_identity().empty()) owner.transient_status_+=" | Manual continuation of "+g_score_draft.adopted_origin_identity().substr(0U,16U)+"; Preview draft reconstructs full history";
    owner.update_status();
}

void continue_score_as_draft(MainWindow& owner) {
    if(!g_score_ui.cursor) throw std::runtime_error("open a saved score or trajectory before continuing it as an editable draft");
    if(g_score_ui.manual_origin&&g_score_ui.manual_origin->ordered_ancestors.size()>=research::kMaximumManualScoreAncestors) throw std::runtime_error("manual continuation already has eight retained ancestors; its bounded history cannot silently discard an ancestor");
    const auto& score=g_score_ui.cursor->score();
    const auto key=std::upper_bound(score.keyframes.begin(),score.keyframes.end(),g_score_ui.frame,
        [](const std::uint64_t frame,const auto& candidate) { return frame<candidate.frame; });
    const auto& selected=*(key==score.keyframes.begin()?key:std::prev(key));
    const auto* plan=g_score_ui.cursor->frame_plan(selected.frame);
    if(!plan) throw std::runtime_error("selected score key has no canonical plan");
    const auto& source=g_score_ui.cursor->sources()[plan->source_index];
    // Only the unified source bank owns ancestor pixels. Parent records contain
    // source identities, not additional images. Count every simultaneous bank
    // and new editable-session pixel copy before taking any ownership.
    std::size_t combined=0U;
    score_add_studio_payload(combined,g_score_ui.cursor->memory_estimate().peak_bytes);
    score_count_session_pixels(combined,owner.session_);
    if(g_score_ui.saved_session) score_count_session_pixels(combined,*g_score_ui.saved_session);
    for(const auto& existing:g_score_draft.sources()) score_add_studio_payload(combined,existing.bytes.size());
    for(const auto& incoming:g_score_ui.cursor->sources()) score_add_studio_payload(combined,incoming.bytes.size());
    for(unsigned copy=0U;copy<4U;++copy) score_add_studio_payload(combined,source.bytes.size());
    score_add_studio_payload(combined,kScoreStudioPreviewReserve);
    score_add_studio_payload(combined,128U*1024U*1024U); // Bounded manual score/proof copies and serialization.
    const auto* provenance_view=score_source_provenance();
    if(provenance_view) score_add_studio_payload(combined,provenance_view->encoded_bytes());
    if(g_score_draft_source_provenance&&provenance_view!=&*g_score_draft_source_provenance) score_add_studio_payload(combined,g_score_draft_source_provenance->encoded_bytes());
    score_analysis_clear(owner); g_score_ui.show_comparison=false; score_upload(owner);
    research::ManualScoreOrigin origin=g_score_ui.manual_origin.value_or(research::ManualScoreOrigin{});
    origin.ordered_ancestors.push_back({score,g_score_ui.trajectory});
    const auto origin_payload=research::manual_score_origin_payload_bytes(score,origin);
    if(origin_payload>research::kMaximumManualScoreOriginBytes+16384U) throw std::runtime_error("manual parent/proof snapshots exceed the16MiB history document ceiling");
    app::ScoreAuthoringModel candidate{owner.session_.registry()}; std::string error;
    if(!candidate.adopt_score(score,g_score_ui.cursor->sources(),&error)) throw std::runtime_error(error);
    app::SessionModel editable;
    auto source_path=g_score_ui.score_path.parent_path()/"sources"/(score.sources[plan->source_index].identity+".bmp");
    if(g_score_ui.saved_session&&g_score_ui.saved_session->source_identity()==score.sources[plan->source_index].identity) source_path=g_score_ui.saved_session->source_path();
    if(!editable.set_source(source,score.sources[plan->source_index].identity,source_path,&error)||
        !editable.promote_exploration_genome(selected.genome,&error)) throw std::runtime_error(error);
    editable.set_proxy_enabled(false); editable.seek_frame(selected.frame);
    for(std::size_t index=0U;index<selected.genome.operators.size();++index) {
        const auto id=selected.genome.operators[index].instance_id;
        if(std::find(score.locks.operators.begin(),score.locks.operators.end(),id)!=score.locks.operators.end()) {
            const auto result=editable.toggle_operator_lock(index); if(!result.ok()) throw std::runtime_error(result.error->message);
        }
        for(const auto& lock:score.locks.parameters) if(lock.instance_id==id) {
            const auto result=editable.toggle_parameter_lock(index,lock.parameter); if(!result.ok()) throw std::runtime_error(result.error->message);
        }
    }
    std::optional<research::GeneratedSourceProvenance> provenance;
    if(g_score_ui.source_provenance) provenance=std::move(g_score_ui.source_provenance);
    else if(provenance_view) {
        if(!g_score_draft_source_provenance||provenance_view!=&*g_score_draft_source_provenance) throw std::runtime_error("score provenance ownership is unavailable for continuation");
        provenance=std::move(g_score_draft_source_provenance);
    }
    const auto frame=selected.frame;
    close_score_document(owner);
    g_score_draft=std::move(candidate); g_score_draft_origin=std::move(origin);
    g_score_draft_source_provenance=std::move(provenance);
    owner.session_=std::move(editable); owner.project_path_.clear();
    owner.refresh_editor_controls(); owner.schedule_render();
    report_draft(owner,"Editing copied key "+std::to_string(frame)+". Change a parameter, then Replace key at current frame. Original score and trajectory remain unchanged.");
}
void save_score_draft_bundle(MainWindow& owner,const std::filesystem::path& path) {
    if(!g_score_draft.score()) throw std::runtime_error("start or continue an editable score draft first");
    if(std::filesystem::symlink_status(research::filesystem_path(path)).type()!=std::filesystem::file_type::not_found) throw std::runtime_error("manual draft save requires a new score filename");
    if(const auto invalid=core::validate_score(*g_score_draft.score(),owner.session_.registry().schema_registry())) throw std::runtime_error(invalid->message);
    if(const auto invalid=core::validate_score_sources(*g_score_draft.score(),g_score_draft.sources())) throw std::runtime_error(invalid->message);
    if(g_score_draft_origin) if(const auto invalid=research::validate_manual_score_origin(*g_score_draft.score(),*g_score_draft_origin,owner.session_.registry())) throw std::runtime_error(*invalid);
    if(g_score_draft_source_provenance) {
        research::save_generated_source_provenance(path.parent_path(),*g_score_draft_source_provenance,research::WriteMode::resume);
    } else if(std::filesystem::symlink_status(research::filesystem_path(path.parent_path()/"source-provenance.json")).type()!=std::filesystem::file_type::not_found||
        std::filesystem::symlink_status(research::filesystem_path(path.parent_path()/"origins")).type()!=std::filesystem::file_type::not_found) {
        throw std::runtime_error("target directory contains source provenance absent from this draft; choose a fresh directory");
    }
    research::save_score_bundle(path,*g_score_draft.score(),g_score_draft.sources(),owner.session_.registry(),research::WriteMode::create,nullptr,g_score_draft_origin?&*g_score_draft_origin:nullptr);
}
bool handle_score_authoring(MainWindow& owner,const UINT command) {
    if(command<kScoreDraftBegin||command>kScoreDraftDuration) return false;
    if(g_score_ui.cursor) { score_status(owner,L"Close score playback to return to the authoring stack."); return true; }
    std::string error; bool changed=false;
    if(command==kScoreDraftBegin) {
        if(!owner.session_.full_source()) throw std::runtime_error("load or generate a normalized source before starting a score draft");
        core::MutationLocks locks; locks.operators=owner.session_.locks().operators;
        for(const auto& lock:owner.session_.locks().parameters) locks.parameters.push_back({lock.instance_id,lock.parameter});
        changed=g_score_draft.begin(owner.session_.genome(),*owner.session_.full_source(),locks,96U,&error);
        if(changed) { g_score_draft_origin.reset(); g_score_draft_source_provenance.reset(); owner.session_.reset_timeline(); owner.schedule_render(); }
    } else if(command==kScoreDraftMorph||command==kScoreDraftHold) {
        changed=g_score_draft.append_keyframe(owner.session_.current_frame(),owner.session_.genome(),command==kScoreDraftMorph?core::ScoreTransition::morph:core::ScoreTransition::hold,&error);
    } else if(command==kScoreDraftSourceCarry||command==kScoreDraftSourceReset) {
        if(!owner.session_.full_source()) throw std::runtime_error("load a same-size normalized source before capturing a cut");
        const auto old_sources=g_score_draft.sources().size();
        changed=g_score_draft.append_source_cut(owner.session_.current_frame(),*owner.session_.full_source(),command==kScoreDraftSourceReset,&error);
        if(changed&&g_score_draft.sources().size()!=old_sources) g_score_draft_source_provenance.reset();
    } else if(command==kScoreDraftResetAll||command==kScoreDraftResetSelected) {
        std::vector<core::InstanceId> targets;
        if(command==kScoreDraftResetSelected) {
            const auto selected=owner.session_.selected_operator();
            if(!selected||*selected>=owner.session_.genome().operators.size()) throw std::runtime_error("select the operator whose history should reset");
            targets.push_back(owner.session_.genome().operators[*selected].instance_id);
        }
        changed=g_score_draft.append_reset(owner.session_.current_frame(),targets,&error);
    } else if(command==kScoreDraftDuration) {
        if(!g_score_draft.score()) throw std::runtime_error("start a score draft first");
        std::uint64_t begin{},end{};
        if(!prompt_frame_range(owner,0U,begin,end,g_score_draft.score()->frame_count,L"Set score range: begin must stay zero")) return true;
        if(begin!=0U) throw std::runtime_error("an authored score begins at frame zero");
        changed=g_score_draft.set_duration(end,&error);
    } else if(command==kScoreDraftSave) {
        if(!g_score_draft.score()) throw std::runtime_error("start a score draft first");
        std::filesystem::path path; if(!choose_score_path(owner,path,true)) return true;
        save_score_draft_bundle(owner,path);
        report_draft(owner,"Saved score "+core::score_identity_hex(*g_score_draft.score())); return true;
    } else if(command==kScoreDraftPreview) {
        auto preview=g_score_draft.make_preview_cursor();
        if(!preview.ok()) throw std::runtime_error(preview.error->message);
        if(g_score_draft_origin) if(const auto invalid=research::validate_manual_score_origin(*g_score_draft.score(),*g_score_draft_origin,owner.session_.registry())) throw std::runtime_error(*invalid);
        open_score_cursor(owner,std::move(preview.cursor),L"Unsaved score draft",std::nullopt,std::nullopt,g_score_draft_origin,g_score_draft_source_provenance?&*g_score_draft_source_provenance:nullptr); return true;
    }
    if(!changed) throw std::runtime_error(error.empty()?"score edit was rejected":error);
    report_draft(owner,command==kScoreDraftBegin?"Started draft. Edit parameters, seek a later frame, then capture a morph or hold key.":"Captured explicit score edit.");
    return true;
}
void generated_source_ui(MainWindow& owner,const std::size_t index) {
    const auto patterns=core::generated_source_patterns(); if(index>=patterns.size()) return;
    core::GeneratedSourceSpec spec; spec.pattern=std::string{patterns[index]}; spec.seed=owner.session_.genome().root_seed;
    const auto generated=core::generate_source(spec); if(!generated.ok()) throw std::runtime_error(generated.error->message);
    std::array<wchar_t,32768U> filename{}; const auto default_name=utf8_to_wide(spec.pattern)+L".bmp";
    std::copy_n(default_name.c_str(),default_name.size(),filename.data());
    OPENFILENAMEW dialog{}; dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=owner.hwnd_;
    dialog.lpstrTitle=L"Save deterministic generated source"; dialog.lpstrFilter=L"Canonical source BMP\0*.bmp\0\0"; dialog.lpstrDefExt=L"bmp";
    dialog.lpstrFile=filename.data(); dialog.nMaxFile=static_cast<DWORD>(filename.size()); dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetSaveFileNameW(&dialog)==FALSE) return;
    const std::filesystem::path path{filename.data()}; auto recipe_path=path; recipe_path+=L".source.json";
    if(std::filesystem::exists(research::filesystem_path(path))||std::filesystem::exists(research::filesystem_path(recipe_path))) throw std::runtime_error("choose a new source filename; generated source creation never overwrites files");
    research::write_file(path,research::encode_bmp(*generated.image),research::WriteMode::create);
    research::write_file(recipe_path,core::serialize_generated_source_spec(spec),research::WriteMode::create);
    std::string error;
    if(!owner.session_.set_source(*generated.image,core::source_identity_hex(*generated.image),path,&error)) throw std::runtime_error(error);
    owner.project_path_.clear(); owner.refresh_editor_controls(); owner.schedule_render();
}
void install_score_menu(MainWindow& owner,const HMENU research) {
    AppendMenuW(research,MF_SEPARATOR,0U,nullptr);
    const auto macros=core::wave2_macro_names();
    for(std::size_t i=0U;i<macros.size();++i) {
        const auto label=utf8_to_wide(std::string{macros[i]})+L" (reconstruction macro)";
        AppendMenuW(research,MF_STRING,kWave2MacroFirst+static_cast<UINT>(i),label.c_str());
    }
    const auto temporal=CreatePopupMenu(); const auto temporal_macros=core::temporal_corruption_macro_names();
    for(std::size_t i=0U;i<temporal_macros.size();++i) AppendMenuW(temporal,MF_STRING,kTemporalCorruptionMacroFirst+static_cast<UINT>(i),utf8_to_wide(std::string{temporal_macros[i]}).c_str());
    AppendMenuW(research,MF_POPUP,reinterpret_cast<UINT_PTR>(temporal),L"Temporal corruption compositions [Draft/HOLD]");
    const auto sources=CreatePopupMenu(); const auto patterns=core::generated_source_patterns();
    for(std::size_t i=0U;i<patterns.size();++i) AppendMenuW(sources,MF_STRING,kGeneratedSourceFirst+static_cast<UINT>(i),utf8_to_wide(std::string{patterns[i]}).c_str());
    AppendMenuW(research,MF_POPUP,reinterpret_cast<UINT_PTR>(sources),L"Generate normalized source...");
    const auto menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,kScoreOpen,L"&Open authored score...");
    AppendMenuW(menu,MF_STRING,kScoreClose,L"&Close playback / restore editor");
    AppendMenuW(menu,MF_STRING,kScoreDraftAdopt,L"Continue score as &editable manual draft");
    AppendMenuW(menu,MF_SEPARATOR,0U,nullptr);
    AppendMenuW(menu,MF_STRING,kScoreDraftBegin,L"&Begin 96-frame draft from current stack");
    AppendMenuW(menu,MF_STRING,kScoreDraftDuration,L"Set draft &duration...");
    AppendMenuW(menu,MF_STRING,kScoreDraftMorph,L"Capture &morph key at current frame");
    AppendMenuW(menu,MF_STRING,kScoreDraftHold,L"Capture &hold key at current frame");
    AppendMenuW(menu,MF_STRING,kScoreDraftReplace,L"&Replace existing key at current frame");
    AppendMenuW(menu,MF_STRING,kScoreDraftSourceCarry,L"Capture source cut / &carry history");
    AppendMenuW(menu,MF_STRING,kScoreDraftSourceReset,L"Capture source cut / &reset history");
    AppendMenuW(menu,MF_STRING,kScoreDraftResetSelected,L"Reset selected operator at current frame");
    AppendMenuW(menu,MF_STRING,kScoreDraftResetAll,L"Reset all history at current frame");
    AppendMenuW(menu,MF_STRING,kScoreDraftSave,L"&Save draft as score...");
    AppendMenuW(menu,MF_STRING,kScoreDraftPreview,L"&Preview draft");
    const auto trajectories=CreatePopupMenu();
    const std::array<const wchar_t*,4U> trajectory_labels{L"Structure",L"Temporal traits",L"Spatial masks",L"All gene families"};
    for(std::size_t i=0U;i<trajectory_labels.size();++i) AppendMenuW(trajectories,MF_STRING,kScoreTrajectoryFirst+static_cast<UINT>(i),trajectory_labels[i]);
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(trajectories),L"Preview 96-frame excavation trajectory...");
    AppendMenuW(menu,MF_SEPARATOR,0U,nullptr);
    AppendMenuW(menu,MF_STRING,kScoreExportStill,L"Export current frame review bundle...");
    AppendMenuW(menu,MF_STRING,kScoreExportSequence,L"Export score sequence review bundle...");
    const auto analysis=CreatePopupMenu();
    AppendMenuW(analysis,MF_STRING,kScoreAnalyze,L"Analyze / resume exact sequence");
    AppendMenuW(analysis,MF_STRING,kScoreAnalysisStop,L"Pause analysis after current frame");
    AppendMenuW(analysis,MF_STRING,kScoreAnalysisClear,L"Clear disposable analysis");
    AppendMenuW(analysis,MF_STRING,kScoreAnalysisSave,L"Save score-bound measurements...");
    const auto lag=CreatePopupMenu(); constexpr std::array<unsigned,4U> lags{1U,2U,4U,8U};
    for(std::size_t i=0U;i<lags.size();++i) AppendMenuW(lag,MF_STRING,kScoreLagFirst+static_cast<UINT>(i),(std::to_wstring(lags[i])+L" exact ticks").c_str());
    AppendMenuW(analysis,MF_POPUP,reinterpret_cast<UINT_PTR>(lag),L"Luminance recurrence lag");
    const auto threshold=CreatePopupMenu(); constexpr std::array<unsigned,4U> thresholds{4U,8U,16U,32U};
    for(std::size_t i=0U;i<thresholds.size();++i) AppendMenuW(threshold,MF_STRING,kScoreThresholdFirst+static_cast<UINT>(i),(std::to_wstring(thresholds[i])+L" RGB levels").c_str());
    AppendMenuW(analysis,MF_POPUP,reinterpret_cast<UINT_PTR>(threshold),L"Damage / change threshold");
    AppendMenuW(analysis,MF_SEPARATOR,0U,nullptr);
    AppendMenuW(analysis,MF_STRING,kScorePinA,L"Pin current exact frame as A");
    AppendMenuW(analysis,MF_STRING,kScoreCompare,L"Toggle A/B presentation comparison");
    AppendMenuW(analysis,MF_STRING,kScoreContact,L"Toggle progressive contact strip");
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(analysis),L"Temporal measurements and comparison");
    AppendMenuW(owner.menu_,MF_POPUP,reinterpret_cast<UINT_PTR>(menu),L"&Score [research]");
}
bool score_transport(MainWindow& owner,const UINT command) {
    if(!g_score_ui.cursor) return false;
    const auto last=g_score_ui.cursor->score().frame_count-1U;
    if(command==kCommandTemporalPlay) {
        if(!g_temporal_ui.playing&&g_score_ui.frame==last) score_seek(owner,0U);
        g_temporal_ui.playing=!g_temporal_ui.playing; update_timer(owner); score_update_inspector(owner); return true;
    }
    if(command==kCommandTemporalRateUp||command==kCommandTemporalRateDown) {
        change_preview_rate(owner,command==kCommandTemporalRateUp); score_status(owner); return true;
    }
    std::uint64_t frame=g_score_ui.frame;
    if(command==kCommandTemporalStepForward) frame=std::min(last,frame+1U);
    else if(command==kCommandTemporalStepBackward) frame=frame==0U?0U:frame-1U;
    else if(command==kCommandTemporalReset) frame=0U;
    else if(command==kCommandTemporalSeekForward) frame=std::min(last,frame+10U);
    else if(command==kCommandTemporalSeekBackward) frame=frame<10U?0U:frame-10U;
    else return false;
    g_temporal_ui.playing=false; update_timer(owner); score_seek(owner,frame); return true;
}
UINT score_hotkey_command(const int id) {
    switch(id) {
        case kHotkeyTemporalPlay:return kCommandTemporalPlay;
        case kHotkeyTemporalStepForward:return kCommandTemporalStepForward;
        case kHotkeyTemporalStepBackward:return kCommandTemporalStepBackward;
        case kHotkeyTemporalReset:return kCommandTemporalReset;
        case kHotkeyTemporalSeekForward:return kCommandTemporalSeekForward;
        case kHotkeyTemporalSeekBackward:return kCommandTemporalSeekBackward;
        case kHotkeyTemporalRateUp:return kCommandTemporalRateUp;
        case kHotkeyTemporalRateDown:return kCommandTemporalRateDown;
        default:return 0U;
    }
}
void score_toggle_source(MainWindow& owner) { g_score_ui.show_source=!g_score_ui.show_source; g_score_ui.show_contact=false; g_score_ui.show_comparison=false; score_upload(owner); }
bool score_research_command(MainWindow& owner,const UINT command) {
    if(exploration_research_command(owner,command)) return true;
    if(score_studio_command(owner,command)) return true;
    if(command==kScoreOpen) { open_score_ui(owner); return true; }
    if(command==kScoreDraftAdopt) { continue_score_as_draft(owner); return true; }
    if(command==kScoreDraftReplace) {
        if(g_score_ui.cursor) { score_status(owner,L"Continue as editable draft before replacing a key."); return true; }
        std::string error;
        if(!g_score_draft.replace_keyframe(owner.session_.current_frame(),owner.session_.genome(),&error)) throw std::runtime_error(error);
        report_draft(owner,"Replaced exact existing key. Source cuts, resets and original parent records are preserved."); return true;
    }
    if(command==kScoreClose) { close_score_document(owner); return true; }
    if(command==kScoreExportStill||command==kScoreExportSequence) { export_score_ui(owner,command==kScoreExportSequence); return true; }
    if(handle_score_authoring(owner,command)) return true;
    if(command>=kScoreTrajectoryFirst&&command<kScoreTrajectoryFirst+4U) {
        if(g_score_ui.cursor) { score_status(owner,L"Close playback to excavate the editable stack."); return true; }
        const auto* source=owner.session_.full_source();
        if(!source) throw std::runtime_error("load or generate a source before previewing a trajectory");
        const std::array<core::GeneFamily,4U> families{core::GeneFamily::structure,core::GeneFamily::temporal,core::GeneFamily::mask,core::GeneFamily::all};
        core::ExcavationRequest request; request.seed=owner.session_.genome().root_seed; request.family=families[command-kScoreTrajectoryFirst];
        request.locks.operators=owner.session_.locks().operators;
        for(const auto& lock:owner.session_.locks().parameters) request.locks.parameters.push_back({lock.instance_id,lock.parameter});
        core::ScoreTrajectoryLayout layout; layout.frame_count=96U; layout.keyframe_frames={0U,13U,27U,40U,54U,67U,81U,95U};
        core::ScoreTrajectoryScene scene; scene.sources={{owner.session_.source_identity(),source->width,source->height}};
        auto derived=core::make_excavation_score_trajectory(owner.session_.genome(),owner.session_.registry().schema_registry(),request,true,layout,scene);
        if(!derived.ok()) throw std::runtime_error(derived.error->path+": "+derived.error->message);
        auto preview=core::create_score_cursor(std::move(*derived.score),std::vector<core::ImageBuffer>{*source},owner.session_.registry());
        if(!preview.ok()) throw std::runtime_error(preview.error->path+": "+preview.error->message);
        open_score_cursor(owner,std::move(preview.cursor),L"Unsaved "+utf8_to_wide(std::string{core::gene_family_name(request.family)})+L" trajectory",std::nullopt,std::move(derived.derivation));
        return true;
    }
    const auto temporal_macros=core::temporal_corruption_macro_names();
    if(command>=kTemporalCorruptionMacroFirst&&command<kTemporalCorruptionMacroFirst+temporal_macros.size()) {
        if(g_score_ui.cursor) { score_status(owner,L"Close playback to edit a stack."); return true; }
        if(!owner.session_.has_source()) throw std::runtime_error("load or generate a source before selecting a temporal corruption composition");
        const auto genome=core::expand_temporal_corruption_macro(temporal_macros[command-kTemporalCorruptionMacroFirst],owner.session_.genome().root_seed);
        std::string error;
        if(!genome||!owner.session_.promote_exploration_genome(*genome,&error)) throw std::runtime_error(error.empty()?"unknown temporal corruption composition":error);
        g_temporal_ui.playing=false; update_timer(owner); owner.session_.reset_timeline(); owner.refresh_editor_controls(); owner.schedule_render(); return true;
    }
    const auto macros=core::wave2_macro_names();
    if(command>=kWave2MacroFirst&&command<kWave2MacroFirst+macros.size()) {
        if(g_score_ui.cursor) { score_status(owner,L"Close playback to edit a stack."); return true; }
        if(!owner.session_.has_source()) throw std::runtime_error("load or generate a source before selecting a reconstruction macro");
        const auto genome=core::expand_wave2_macro(macros[command-kWave2MacroFirst],owner.session_.genome().root_seed);
        std::string error;
        if(!genome||!owner.session_.promote_exploration_genome(*genome,&error)) throw std::runtime_error(error);
        g_temporal_ui.playing=false; update_timer(owner); owner.session_.reset_timeline(); owner.refresh_editor_controls(); owner.schedule_render(); return true;
    }
    const auto patterns=core::generated_source_patterns();
    if(command>=kGeneratedSourceFirst&&command<kGeneratedSourceFirst+patterns.size()) {
        if(g_score_ui.cursor) { score_status(owner,L"Close playback to load a source."); return true; }
        generated_source_ui(owner,command-kGeneratedSourceFirst); return true;
    }
    return false;
}
} // namespace

bool research_score_active() noexcept { return g_score_ui.cursor!=nullptr; }

bool intercept_score_message(const HWND window,const UINT message,const WPARAM w_param,const LPARAM l_param,LRESULT& result) {
    auto* owner=reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(!owner) return false;
    result=0;
    if(intercept_exploration_busy(message)) return true;
    try {
        if(message==WM_COMMAND&&score_research_command(*owner,static_cast<UINT>(LOWORD(w_param)))) return true;
        if(!g_score_ui.cursor) return false;
        if(message==WM_DESTROY) { score_analysis_stop(*owner); g_score_ui={}; return false; }
        if(message==WM_GETMINMAXINFO) {
            auto* limits=reinterpret_cast<MINMAXINFO*>(l_param);
            if(limits) {
                const auto minimum=score_minimum_outer_size(*owner);
                limits->ptMinTrackSize.x=std::max(limits->ptMinTrackSize.x,minimum.x);
                limits->ptMinTrackSize.y=std::max(limits->ptMinTrackSize.y,minimum.y);
            }
            return true;
        }
        if(message==WM_SIZE) { score_layout(*owner); return false; }
        if(message==kRenderMessage) { owner->render_message_pending_=false; score_seek(*owner,g_score_ui.frame); return true; }
        if(message==WM_TIMER&&g_score_ui.analysis.running&&w_param==g_score_ui.analysis.timer_id) {
            score_analysis_step(*owner); return true;
        }
        if(message==WM_TIMER&&w_param==kTemporalTimerId) {
            if(g_temporal_ui.playing) {
                if(g_score_ui.frame+1U<g_score_ui.cursor->score().frame_count) score_seek(*owner,g_score_ui.frame+1U);
                else { g_temporal_ui.playing=false; update_timer(*owner); score_update_inspector(*owner); }
            }
            return true;
        }
        if(message==WM_HSCROLL&&reinterpret_cast<HWND>(l_param)==g_score_ui.scroll) {
            std::uint64_t frame=g_score_ui.frame; const auto code=LOWORD(w_param);
            if(code==SB_LINELEFT) frame=frame?frame-1U:0U;
            else if(code==SB_LINERIGHT) ++frame;
            else if(code==SB_PAGELEFT) frame=frame<10U?0U:frame-10U;
            else if(code==SB_PAGERIGHT) frame+=10U;
            else if(code==SB_TOP) frame=0U;
            else if(code==SB_BOTTOM) frame=g_score_ui.cursor->score().frame_count-1U;
            else if(code==SB_THUMBPOSITION||code==SB_THUMBTRACK) frame=HIWORD(w_param);
            else return true;
            g_temporal_ui.playing=false; update_timer(*owner); score_seek(*owner,frame); return true;
        }
        if(message==WM_HOTKEY) {
            if(!score_transport(*owner,score_hotkey_command(static_cast<int>(w_param)))) score_status(*owner,L"Close playback to use specimen editing shortcuts.");
            return true;
        }
        if(message==WM_COMMAND) {
            const auto command=static_cast<UINT>(LOWORD(w_param));
            if(score_transport(*owner,command)) return true;
            if(command==command_before) { score_toggle_source(*owner); return true; }
            if(command==command_exit) { PostMessageW(window,WM_CLOSE,0U,0U); return true; }
            if(command==command_rerender) { g_score_ui.cursor->reset(); score_seek(*owner,g_score_ui.frame); return true; }
            if(command==command_fit||command==command_actual||command==command_zoom_in||command==command_zoom_out) {
                owner->handle_command(command,0U); score_status(*owner); return true;
            }
            score_status(*owner,L"Score playback is read-only. Close restores the editable stack."); return true;
        }
        if(message==WM_KEYDOWN) {
            const bool control=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            if(w_param==VK_ESCAPE&&g_score_ui.analysis.running) {
                score_analysis_stop(*owner); score_update_inspector(*owner); score_status(*owner,L"Analysis paused at a complete frame. Analyze/resume continues its exact history."); return true;
            }
            if(control&&(w_param=='E'||w_param=='e')) { export_score_ui(*owner,false); return true; }
            if(w_param==VK_SPACE) { (void)score_transport(*owner,kCommandTemporalPlay); return true; }
            if(w_param==VK_LEFT) { (void)score_transport(*owner,kCommandTemporalStepBackward); return true; }
            if(w_param==VK_RIGHT) { (void)score_transport(*owner,kCommandTemporalStepForward); return true; }
            if(w_param==VK_HOME) { (void)score_transport(*owner,kCommandTemporalReset); return true; }
            if(w_param=='B') { score_toggle_source(*owner); return true; }
            if(w_param=='F') owner->session_.set_fit_view();
            else if(w_param=='1') owner->session_.set_actual_view();
            else if(w_param==VK_UP) owner->session_.pan_by(0.0,-20.0);
            else if(w_param==VK_DOWN) owner->session_.pan_by(0.0,20.0);
            else if(w_param==VK_F5) { g_score_ui.cursor->reset(); score_seek(*owner,g_score_ui.frame); return true; }
            else { score_status(*owner,L"Close score playback to edit genomes or projects."); return true; }
            InvalidateRect(window,nullptr,FALSE); score_status(*owner); return true;
        }
        if(message==WM_KEYUP) return true;
        if(message==WM_MOUSEWHEEL||message==WM_LBUTTONDOWN||message==WM_MOUSEMOVE||message==WM_LBUTTONUP) {
            result=owner->handle_message(message,w_param,l_param); score_status(*owner); return true;
        }
        return false;
    } catch(const std::exception& error) {
        score_analysis_stop(*owner);
        g_temporal_ui.playing=false; update_timer(*owner);
        if(g_score_ui.cursor) score_status(*owner,L"ERROR: "+utf8_to_wide(error.what()));
        else owner->set_status_error(error.what());
        if(message==WM_COMMAND) show_error_box(window,L"Research action failed:\n"+utf8_to_wide(error.what()));
        return true;
    }
}

#include "temporal_capture_ui.inl"

int run_score_ui_self_test(const HINSTANCE instance) {
    std::ofstream report("score-ui-self-test.txt",std::ios::trunc);
    MainWindow window{instance};
    std::filesystem::path temporary,temporary_root;
    const auto require=[](const bool condition,const char* message) { if(!condition) throw std::runtime_error(message); };
    const auto require_score_fit=[&]() {
        RECT inspector{},band{};
        require(GetWindowRect(g_score_ui.inspector,&inspector)&&GetWindowRect(g_score_ui.band,&band),
            "native score presentation controls have no real window bounds");
        POINT inspector_corner{inspector.left,inspector.top},band_corner{band.left,band.top};
        require(ScreenToClient(window.hwnd_,&inspector_corner)&&ScreenToClient(window.hwnd_,&band_corner),
            "native score presentation bounds did not map to the client");
        const auto geometry=window.renderer_.presentation_geometry();
        require(geometry.image_present&&geometry.viewport_width>0U&&geometry.viewport_height>0U&&
            static_cast<double>(geometry.viewport_width)<=static_cast<double>(inspector_corner.x)&&
            static_cast<double>(geometry.viewport_height)<=static_cast<double>(band_corner.y),
            "score GPU viewport extends behind the actual inspector or transport controls");
        require(geometry.image_left>=-0.001&&geometry.image_top>=-0.001&&
            geometry.image_right<=static_cast<double>(geometry.viewport_width)+0.001&&
            geometry.image_bottom<=static_cast<double>(geometry.viewport_height)+0.001,
            "fit-mode score image extends outside the visible GPU viewport");
    };
    try {
        require(window.create(),"native window creation failed");
        MINMAXINFO original_tracking{};
        SendMessageW(window.hwnd_,WM_GETMINMAXINFO,0U,reinterpret_cast<LPARAM>(&original_tracking));
        ExplorerTrayPanel tray{window}; std::string error;
        require(tray.attach(&error),"native tray attachment failed");
        install_temporal_ui(window);
        require(window.smoke_present(),"baseline native CPU/D3D presentation failed");
        window.session_.seek_frame(7U); window.session_.set_proxy_enabled(true);
        const auto original_genome=window.session_.genome_identity(),original_source=window.session_.source_identity();
        const auto original_locks=window.session_.locks();
        core::GeneratedSourceSpec source_spec; source_spec.width=64U; source_spec.height=48U;
        const auto first_source_spec=source_spec;
        auto first_source=core::generate_source(source_spec); source_spec.pattern="glyph-grid";
        auto second_source=core::generate_source(source_spec);
        require(first_source.ok()&&second_source.ok(),"score test sources failed");
        std::vector<core::ImageBuffer> bank{*first_source.image,*second_source.image};
        auto genome=*core::expand_wave2_macro("chroma-rift",core::RootSeed{123U});
        auto last_genome=genome; last_genome.operators[0].parameters["amplitude_pixels"]=std::uint64_t{28U};
        core::Score score; score.frame_count=36U;
        for(const auto& source:bank) score.sources.push_back({core::source_identity_hex(source),source.width,source.height});
        score.keyframes={{0U,genome,core::ScoreTransition::morph},{35U,last_genome,core::ScoreTransition::hold}};
        score.source_cues={{0U,{0U},1U,core::ScoreSourceMode::hold,true},{12U,{1U},1U,core::ScoreSourceMode::hold,false},{24U,{0U},1U,core::ScoreSourceMode::hold,true}};
        score.reset_cues={{18U,{genome.operators.back().instance_id}}};
        const auto registry=window.session_.registry();
        temporary_root=std::filesystem::temp_directory_path()/(L"faultmine-score-ui-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        temporary=temporary_root;
        while(temporary.native().size()<350U) temporary/=L"native-long-\u03bb-directory-component";
        require(!temporary.native().starts_with(L"\\\\?\\")&&research::filesystem_path(temporary).native().starts_with(L"\\\\?\\"),
            "native long-path fixture must retain logical paths and use the explicit Unicode filesystem adapter");
        std::string source_ledger="{\"source_provenance_version\":1,\"origins\":[";
        for(std::size_t source_index=0U;source_index<bank.size();++source_index) {
            if(source_index!=0U) source_ledger+=',';
            const auto& recipe=source_index==0U?first_source_spec:source_spec;
            const auto identity=core::source_identity_hex(bank[source_index]);
            source_ledger+="{\"identity\":\""+identity+"\",\"recipe\":"+core::serialize_generated_source_spec(recipe)+",\"transforms\":[]}";
            research::write_file(temporary/"origins"/(identity+".bmp"),research::encode_bmp(bank[source_index]),research::WriteMode::create);
        }
        source_ledger+="]}\n";
        research::write_file(temporary/"source-provenance.json",source_ledger,research::WriteMode::create);
        const auto wic_path=temporary/L"native-wic-\u03bb.png";
        require(!io::save_wic_png(*first_source.image,wic_path),"native WIC long logical path save failed");
        const auto wic_roundtrip=io::load_wic_image(wic_path);
        require(wic_roundtrip.ok()&&wic_roundtrip.source->path==wic_path&&wic_roundtrip.source->image==*first_source.image&&
            wic_roundtrip.source->source_identity==core::source_identity_hex(*first_source.image),
            "native WIC long logical path changed source pixels or stored a physical prefix as provenance");
        const auto text_path=temporary/L"native-text-\u03bb.json";
        require(write_text_file(text_path,source_ledger,&error)&&read_text_file(text_path)==source_ledger,
            "native project text streams did not preserve long-path bytes");
        research::save_score_bundle(temporary/L"piece.fmscore",score,bank,registry);
        auto loaded=research::load_score_bundle(temporary/L"piece.fmscore",registry);
        require(loaded.score_path==temporary/L"piece.fmscore","native score bundle replaced its logical source path");
        auto loaded_provenance=research::load_generated_source_provenance(temporary,loaded.sources);
        require(loaded_provenance&&loaded_provenance->ledger_bytes()==source_ledger,
            "native score open silently omitted or changed its long-path source ledger");
        auto cursor=core::create_score_cursor(std::move(loaded.score),std::move(loaded.sources),registry);
        require(cursor.ok(),"native score cursor admission failed");
        require(SetWindowPos(window.hwnd_,nullptr,0,0,640,420,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE,
            "could not establish a small ordinary editor before opening score");
        RECT small_editor{}; require(GetWindowRect(window.hwnd_,&small_editor)!=FALSE,"small editor bounds are unavailable");
        open_score_cursor(window,std::move(cursor.cursor),temporary/L"piece.fmscore",std::move(loaded_provenance));
        RECT expanded_score{}; require(GetWindowRect(window.hwnd_,&expanded_score)!=FALSE,"opened score bounds are unavailable");
        const auto opening_minimum=score_minimum_outer_size(window);
        require(expanded_score.right-expanded_score.left>=opening_minimum.x&&expanded_score.bottom-expanded_score.top>=opening_minimum.y&&
            expanded_score.right-expanded_score.left>small_editor.right-small_editor.left,
            "opening score from a small editor did not expand to its required control bounds");
        require(!window.renderer_.draw(window.session_.view_state()),"small-editor score opening did not present");
        require_score_fit();
        for(const std::uint64_t frame:{0U,3U,15U,4U,27U}) {
            score_seek(window,frame);
            const auto reference=core::render_score_at_frame(score,bank,registry,frame);
            require(reference.ok()&&*reference.image==*g_score_ui.rendered->image&&reference.receipt->frame_identity==g_score_ui.rendered->receipt->frame_identity,"native score seek disagrees with reference replay");
        }
        const auto frame_identity=g_score_ui.rendered->receipt->frame_identity;
        SendMessageW(window.hwnd_,WM_COMMAND,command_reroll,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,command_tray_reroll,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,command_save_project,0U);
        SendMessageW(window.hwnd_,WM_HOTKEY,hotkey_tray_breed,0U);
        require(research_score_active()&&g_score_ui.rendered->receipt->frame_identity==frame_identity,"ordinary editing escaped the native score guard");
        SendMessageW(window.hwnd_,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,5U),reinterpret_cast<LPARAM>(g_score_ui.scroll));
        require(g_score_ui.frame==5U,"native score scrollbar lost semantic frame");
        SendMessageW(window.hwnd_,WM_COMMAND,command_before,0U);
        require(g_score_ui.show_source&&g_score_ui.frame==5U,"native score before view selected wrong source or frame");
        SendMessageW(window.hwnd_,WM_COMMAND,command_before,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,kCommandTemporalStepForward,0U);
        require(g_score_ui.frame==6U&&!g_score_ui.show_source,"native score step failed");
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreAnalyze,0U);
        require(g_score_ui.analysis.running&&g_score_ui.analysis.analyzer&&g_score_ui.analysis.analyzer->report().frames.empty(),"native analysis did not start incrementally");
        const auto paused_frame_identity=g_score_ui.rendered->receipt->frame_identity;
        const auto first_timer=g_score_ui.analysis.timer_id;
        for(unsigned tick=0U;tick<6U;++tick) SendMessageW(window.hwnd_,WM_TIMER,first_timer,0U);
        require(g_score_ui.analysis.analyzer->report().frames.size()==6U&&g_score_ui.frame==6U&&g_score_ui.rendered->receipt->frame_identity==paused_frame_identity,"analysis changed the paused canonical viewport or skipped ticks");
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreAnalysisStop,0U);
        const auto partial_analysis=core::serialize_temporal_analysis(g_score_ui.analysis.analyzer->report());
        SendMessageW(window.hwnd_,WM_TIMER,first_timer,0U);
        require(!g_score_ui.analysis.running&&core::serialize_temporal_analysis(g_score_ui.analysis.analyzer->report())==partial_analysis,"stale analysis timer advanced paused history");
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreAnalyze,0U);
        require(g_score_ui.analysis.running&&g_score_ui.analysis.timer_id!=first_timer,"analysis resume reused a stale timer identity");
        SendMessageW(window.hwnd_,WM_TIMER,first_timer,0U);
        require(g_score_ui.analysis.analyzer->report().frames.size()==6U,"old timer advanced a resumed analysis");
        SendMessageW(window.hwnd_,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,3U),reinterpret_cast<LPARAM>(g_score_ui.scroll));
        for(std::uint64_t tick=6U;tick<score.frame_count;++tick) SendMessageW(window.hwnd_,WM_TIMER,g_score_ui.analysis.timer_id,0U);
        require(g_score_ui.analysis.analyzer->report().complete&&!g_score_ui.analysis.running&&!g_score_ui.analysis.cursor&&g_score_ui.frame==3U,"analysis did not release its replay cursor or preserve independently scrubbed viewport");
        require(g_score_ui.analysis.strip.size()==12U&&g_score_ui.analysis.strip.front().frame==0U&&g_score_ui.analysis.strip.back().frame==35U,"native contact strip lost endpoint frames");
        auto independent_analysis=core::create_temporal_analyzer(64U,48U,g_score_ui.analysis.analyzer->report().spec);
        require(independent_analysis.ok(),"independent native analysis admission failed");
        const auto independent_sequence=core::render_score_sequence(score,bank,registry,0U,score.frame_count,
            [&](const core::ScoreFrameReceipt& receipt,const core::ImageBuffer& image) {
                if(const auto failure=independent_analysis.analyzer->observe(receipt.frame_index,image)) throw std::runtime_error(*failure);
                return true;
            });
        require(independent_sequence.ok()&&core::serialize_temporal_analysis(independent_analysis.analyzer->report())==core::serialize_temporal_analysis(g_score_ui.analysis.analyzer->report()),"native incremental and independent reference analysis differ");
        SendMessageW(window.hwnd_,WM_COMMAND,kScorePinA,0U);
        SendMessageW(window.hwnd_,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,10U),reinterpret_cast<LPARAM>(g_score_ui.scroll));
        const auto comparison_frame_identity=g_score_ui.rendered->receipt->frame_identity;
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreCompare,0U);
        require(g_score_ui.show_comparison&&g_score_ui.comparison_a->frame==3U&&!window.renderer_.draw(window.session_.view_state()),"native A/B comparison did not present");
        require_score_fit();
        require(SetWindowPos(window.hwnd_,nullptr,0,0,1024,768,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE,
            "native compact score window resize failed");
        require(!window.renderer_.draw(window.session_.view_state()),"resized native A/B presentation failed");
        require_score_fit();
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreContact,0U);
        require(g_score_ui.show_contact&&!g_score_ui.show_comparison&&g_score_ui.rendered->receipt->frame_identity==comparison_frame_identity&&!window.renderer_.draw(window.session_.view_state()),"native contact presentation changed the authoritative frame");
        require_score_fit();
        MINMAXINFO score_tracking{};
        SendMessageW(window.hwnd_,WM_GETMINMAXINFO,0U,reinterpret_cast<LPARAM>(&score_tracking));
        require(score_tracking.ptMinTrackSize.x>0L&&score_tracking.ptMinTrackSize.y>0L&&
            SetWindowPos(window.hwnd_,nullptr,0,0,score_tracking.ptMinTrackSize.x,score_tracking.ptMinTrackSize.y,
                SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE,"native minimum score window resize failed");
        require(!window.renderer_.draw(window.session_.view_state()),"minimum native score presentation failed");
        require_score_fit();
        RECT minimum_client{}; require(GetClientRect(window.hwnd_,&minimum_client)!=FALSE,"minimum score client is unavailable");
        const auto control_bounds=[&](const HWND control) {
            RECT bounds{}; require(GetWindowRect(control,&bounds)!=FALSE,"minimum score control has no window bounds");
            POINT first{bounds.left,bounds.top},last{bounds.right,bounds.bottom};
            require(ScreenToClient(window.hwnd_,&first)&&ScreenToClient(window.hwnd_,&last),"minimum score control bounds did not map");
            require(first.x>=0L&&first.y>=0L&&last.x<=minimum_client.right&&last.y<=minimum_client.bottom,
                "minimum score control falls outside its actual client");
            return RECT{first.x,first.y,last.x,last.y};
        };
        const auto minimum_inspector=control_bounds(g_score_ui.inspector);
        const auto minimum_band=control_bounds(g_score_ui.band);
        const auto minimum_status=control_bounds(window.status_);
        (void)control_bounds(g_score_ui.scroll);
        for(const auto button:g_score_ui.buttons) {
            const auto bounds=control_bounds(button);
            require(bounds.top>=minimum_band.top&&bounds.bottom<=minimum_status.top&&bounds.right<=minimum_inspector.left,
                "minimum score transport button overlaps the inspector or status area");
        }
        (void)capture_temporal_native_window(window,"contact",report);
        require_score_fit();
        (void)capture_temporal_native_gpu(window,"contact",report);
        require(g_score_ui.rendered->receipt->frame_identity==comparison_frame_identity,"native capture altered canonical score state");
        const auto analysis_text=score_analysis_json();
        const auto analysis_path=temporary/L"measurements-\u03bb.json";
        research::write_file(analysis_path,analysis_text,research::WriteMode::create);
        require(read_text_file(analysis_path)==analysis_text&&analysis_text.find(std::string{g_score_ui.cursor->identity()})!=std::string::npos,"Unicode analysis export lost exact bytes or score identity");
        SendMessageW(window.hwnd_,WM_COMMAND,command_before,0U);
        require(g_score_ui.show_source&&!g_score_ui.show_contact&&!g_score_ui.show_comparison,"source view did not leave presentation comparison honestly");
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreAnalysisClear,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreLagFirst+3U,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreThresholdFirst+2U,0U);
        require(!g_score_ui.analysis.analyzer&&g_score_ui.analysis_spec.recurrence_lag==8U&&g_score_ui.analysis_spec.change_threshold==16U,"analysis cache clear or native metric controls failed");
        research::ScoreReviewRequest output; output.directory=temporary/L"review"; output.frame_begin=2U; output.frame_end_exclusive=5U;
        output.source_provenance=score_source_provenance();
        const auto exported=research::export_score_review(score,bank,registry,output);
        require(exported.ok()&&exported.complete&&exported.delivered_frames==3U,"native shared score review export failed");
        const auto exported_provenance=research::load_generated_source_provenance(output.directory,bank);
        require(exported_provenance&&exported_provenance->ledger_bytes()==source_ledger,
            "native long-path score export lost its exact source provenance");
        output.mode=research::WriteMode::verify;
        require(research::export_score_review(score,bank,registry,output).ok(),"native exported review replay failed");
        close_score_document(window);
        require(!research_score_active()&&window.session_.genome_identity()==original_genome&&window.session_.source_identity()==original_source&&window.session_.current_frame()==7U&&window.session_.proxy_enabled()&&window.session_.locks()==original_locks,"closing native score did not restore editor state");
        SendMessageW(window.hwnd_,kRenderMessage,0U,0U);
        require(!window.renderer_.draw(window.session_.view_state()),"restored ordinary editor presentation failed");
        const auto editor_geometry=window.renderer_.presentation_geometry();
        require(editor_geometry.viewport_width==window.renderer_.width()&&editor_geometry.viewport_height==window.renderer_.height(),
            "closing research score changed the ordinary editor viewport");
        MINMAXINFO restored_tracking{};
        SendMessageW(window.hwnd_,WM_GETMINMAXINFO,0U,reinterpret_cast<LPARAM>(&restored_tracking));
        require(restored_tracking.ptMinTrackSize.x==original_tracking.ptMinTrackSize.x&&
            restored_tracking.ptMinTrackSize.y==original_tracking.ptMinTrackSize.y,
            "closing research score changed the ordinary editor minimum tracking size");
        for(UINT family=0U;family<4U;++family) {
            require(score_research_command(window,kScoreTrajectoryFirst+family),"native trajectory command was not handled");
            require(research_score_active()&&g_score_ui.trajectory.has_value()&&g_score_ui.cursor->score().keyframes.size()==8U,"native trajectory did not retain its explicit derivation and keys");
            score_seek(window,3U);
            if(family==0U) {
                research::ScoreReviewRequest derived_output; derived_output.directory=temporary/"derived-review";
                derived_output.frame_begin=2U; derived_output.frame_end_exclusive=4U; derived_output.trajectory=&*g_score_ui.trajectory;
                require(research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,derived_output).ok(),"native trajectory review export failed");
                require(research::load_score_bundle(derived_output.directory/"piece.fmscore",registry).trajectory.has_value(),"native trajectory proof did not survive export and load");
            }
            close_score_document(window);
            require(window.session_.genome_identity()==original_genome&&window.session_.current_frame()==7U&&window.session_.proxy_enabled()&&window.session_.locks()==original_locks,"trajectory preview mutated the original editable specimen");
        }
        require(window.session_.set_source(*first_source.image,core::source_identity_hex(*first_source.image),temporary/L"native-\u03bb-source.png",&error),"new native composition source failed");
        require(score_research_command(window,kTemporalCorruptionMacroFirst),"new temporal composition menu did not dispatch");
        require(window.session_.genome().operators.size()==2U&&window.session_.genome().operators[0U].type_id=="fault.address-fracture"&&window.session_.genome().operators[1U].type_id=="temporal.excitable-fracture","native temporal composition expanded the wrong stack");
        SendMessageW(window.stack_list_,LB_SETCURSEL,1U,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,MAKEWPARAM(command_stack_list,LBN_SELCHANGE),reinterpret_cast<LPARAM>(window.stack_list_));
        const auto parameter_index=SendMessageW(window.parameter_combo_,CB_FINDSTRINGEXACT,static_cast<WPARAM>(-1),reinterpret_cast<LPARAM>(L"recovery_256"));
        require(parameter_index!=CB_ERR,"new temporal parameter missing from ordinary editor");
        SendMessageW(window.parameter_combo_,CB_SETCURSEL,static_cast<WPARAM>(parameter_index),0U);
        SendMessageW(window.hwnd_,WM_COMMAND,MAKEWPARAM(command_parameter_combo,CBN_SELCHANGE),reinterpret_cast<LPARAM>(window.parameter_combo_));
        SetWindowTextW(window.parameter_edit_,L"64");
        SendMessageW(window.hwnd_,WM_COMMAND,command_apply_parameter,0U);
        require(std::get<std::uint64_t>(window.session_.genome().operators[1U].parameters.at("recovery_256"))==64U,"ordinary native parameter edit did not reach the new temporal operator");
        require(score_research_command(window,kScoreDraftBegin),"native temporal score draft did not start");
        SendMessageW(window.hwnd_,WM_COMMAND,kCommandTemporalSeekForward,0U);
        SendMessageW(window.hwnd_,WM_COMMAND,kCommandTemporalSeekForward,0U);
        require(window.session_.current_frame()==20U,"native authoring clock did not use explicit ticks");
        const auto recovery_index=SendMessageW(window.parameter_combo_,CB_FINDSTRINGEXACT,static_cast<WPARAM>(-1),reinterpret_cast<LPARAM>(L"recovery_256"));
        require(recovery_index!=CB_ERR,"temporal parameter selection was lost");
        SendMessageW(window.parameter_combo_,CB_SETCURSEL,static_cast<WPARAM>(recovery_index),0U);
        SendMessageW(window.hwnd_,WM_COMMAND,MAKEWPARAM(command_parameter_combo,CBN_SELCHANGE),reinterpret_cast<LPARAM>(window.parameter_combo_));
        SetWindowTextW(window.parameter_edit_,L"160");
        SendMessageW(window.hwnd_,WM_COMMAND,command_apply_parameter,0U);
        require(score_research_command(window,kScoreDraftMorph)&&score_research_command(window,kScoreDraftResetAll),"native morph/reset cues did not append");
        require(g_score_draft.score()&&g_score_draft.score()->keyframes.size()==2U&&g_score_draft.score()->reset_cues.size()==1U,"native temporal authoring lost explicit cues");
        require(score_research_command(window,kScoreDraftPreview),"native temporal draft preview failed");
        const auto temporal_initial=g_score_ui.rendered->receipt->frame_identity;
        SendMessageW(window.hwnd_,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,25U),reinterpret_cast<LPARAM>(g_score_ui.scroll));
        const auto temporal_reference=core::render_score_at_frame(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,25U);
        require(temporal_reference.ok()&&*temporal_reference.image==*g_score_ui.rendered->image,"native structural/temporal score differs from canonical replay");
        SendMessageW(window.hwnd_,WM_COMMAND,kCommandTemporalReset,0U);
        require(g_score_ui.frame==0U&&g_score_ui.rendered->receipt->frame_identity==temporal_initial,"native new-operator reset changed frame zero");
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreAnalyze,0U);
        for(std::uint64_t tick=0U;tick<96U;++tick) SendMessageW(window.hwnd_,WM_TIMER,g_score_ui.analysis.timer_id,0U);
        require(g_score_ui.analysis.analyzer&&g_score_ui.analysis.analyzer->report().complete&&g_score_ui.analysis.strip.size()==12U,"native new-operator sequence analysis did not complete");
        research::ScoreReviewRequest temporal_output; temporal_output.directory=temporary/L"temporal-\u03bb-review";
        temporal_output.frame_begin=4U; temporal_output.frame_end_exclusive=8U;
        require(research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,temporal_output).ok(),"native new-operator canonical sequence export failed");
        temporal_output.mode=research::WriteMode::verify;
        require(research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,temporal_output).ok(),"native new-operator byte-exact export replay failed");
        auto temporal_reopened=research::load_score_bundle(temporal_output.directory/L"piece.fmscore",registry);
        auto temporal_cursor=core::create_score_cursor(std::move(temporal_reopened.score),std::move(temporal_reopened.sources),registry);
        require(temporal_cursor.ok(),"native exported temporal composition cannot reopen");
        close_score_document(window);
        open_score_cursor(window,std::move(temporal_cursor.cursor),temporal_output.directory/L"piece.fmscore");
        score_seek(window,25U);
        require(*g_score_ui.rendered->image==*temporal_reference.image,"reopened native temporal composition changed canonical pixels");
        close_score_document(window);
        require(score_research_command(window,kScoreTrajectoryFirst),"native typed trajectory for continued editing failed");
        research::ScoreReviewRequest parent_output; parent_output.directory=temporary/"continue-parent";
        parent_output.frame_begin=0U; parent_output.frame_end_exclusive=3U; parent_output.trajectory=&*g_score_ui.trajectory;
        require(research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,parent_output).ok(),"native continuation parent export failed");
        const auto parent_score_path=parent_output.directory/"piece.fmscore";
        const auto parent_score_text=research::read_file(parent_score_path,core::kMaximumScoreJsonBytes);
        const auto parent_proof_text=research::read_file(research::score_trajectory_path(parent_score_path),core::kMaximumScoreTrajectoryJsonBytes);
        close_score_document(window);
        auto parent_bundle=research::load_score_bundle(parent_score_path,registry);
        const auto parent_identity=core::score_identity_hex(parent_bundle.score);
        auto parent_cursor=core::create_score_cursor(std::move(parent_bundle.score),std::move(parent_bundle.sources),registry);
        require(parent_cursor.ok(),"saved typed trajectory cannot reopen for native editing");
        open_score_cursor(window,std::move(parent_cursor.cursor),parent_score_path,std::nullopt,std::move(parent_bundle.trajectory));
        score_seek(window,28U);
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreDraftAdopt,0U);
        require(!research_score_active()&&window.session_.current_frame()==27U&&g_score_draft.adopted_origin_identity()==parent_identity&&
            g_score_draft_origin&&g_score_draft_origin->ordered_ancestors.size()==1U&&g_score_draft_origin->ordered_ancestors.front().trajectory,
            "native Continue did not select the existing prior key and preserve exact original typed ancestry");
        const auto edit_native_fracture=[&]() {
            SendMessageW(window.stack_list_,LB_SETCURSEL,0U,0U);
            SendMessageW(window.hwnd_,WM_COMMAND,MAKEWPARAM(command_stack_list,LBN_SELCHANGE),reinterpret_cast<LPARAM>(window.stack_list_));
            const auto parameter=SendMessageW(window.parameter_combo_,CB_FINDSTRINGEXACT,static_cast<WPARAM>(-1),reinterpret_cast<LPARAM>(L"fracture_256"));
            require(parameter!=CB_ERR,"continued key lacks its ordinary structural parameter control");
            SendMessageW(window.parameter_combo_,CB_SETCURSEL,static_cast<WPARAM>(parameter),0U);
            SendMessageW(window.hwnd_,WM_COMMAND,MAKEWPARAM(command_parameter_combo,CBN_SELCHANGE),reinterpret_cast<LPARAM>(window.parameter_combo_));
            const auto next=(std::get<std::uint64_t>(window.session_.genome().operators[0U].parameters.at("fracture_256"))+1U)%257U;
            SetWindowTextW(window.parameter_edit_,std::to_wstring(next).c_str());
            SendMessageW(window.hwnd_,WM_COMMAND,command_apply_parameter,0U);
            SendMessageW(window.hwnd_,WM_COMMAND,kScoreDraftReplace,0U);
            require(g_score_draft.score()->keyframes[2U].genome==window.session_.genome(),"native Replace did not update the existing exact trajectory key");
        };
        edit_native_fracture();
        (void)capture_temporal_native_window(window,"editable-draft",report);
        (void)capture_temporal_native_gpu(window,"editable-draft",report);
        const auto manual_path=temporary/L"manual-\u03bb"/"edited.fmscore";
        save_score_draft_bundle(window,manual_path);
        const auto manual_identity=core::score_identity_hex(*g_score_draft.score());
        require(manual_identity!=parent_identity&&research::read_file(parent_score_path,core::kMaximumScoreJsonBytes)==parent_score_text&&
            research::read_file(research::score_trajectory_path(parent_score_path),core::kMaximumScoreTrajectoryJsonBytes)==parent_proof_text,
            "native manual save changed or mislabeled original typed trajectory");
        auto manual_bundle=research::load_score_bundle(manual_path,registry);
        require(manual_bundle.manual_origin&&!manual_bundle.trajectory&&manual_bundle.sources.size()==1U,
            "native manual continuation did not reopen with a unified identified source bank and separate parent proof");
        auto manual_cursor=core::create_score_cursor(std::move(manual_bundle.score),std::move(manual_bundle.sources),registry);
        require(manual_cursor.ok(),"native edited trajectory cursor failed");
        open_score_cursor(window,std::move(manual_cursor.cursor),manual_path,std::nullopt,std::nullopt,std::move(manual_bundle.manual_origin));
        score_seek(window,32U);
        const auto edited_reference=core::render_score_at_frame(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,32U);
        require(edited_reference.ok()&&*edited_reference.image==*g_score_ui.rendered->image,"reopened manual native key disagrees with independent CPU replay");
        research::ScoreReviewRequest manual_output; manual_output.directory=temporary/"manual-review";
        manual_output.frame_begin=27U; manual_output.frame_end_exclusive=30U; manual_output.manual_origin=&*g_score_ui.manual_origin;
        require(research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,manual_output).ok(),"native edited trajectory canonical sequence export failed");
        manual_output.mode=research::WriteMode::verify;
        require(research::export_score_review(g_score_ui.cursor->score(),g_score_ui.cursor->sources(),registry,manual_output).ok(),"native edited trajectory exact sequence/provenance verification failed");
        SendMessageW(window.hwnd_,WM_COMMAND,kScoreDraftAdopt,0U);
        require(!research_score_active()&&g_score_draft_origin&&g_score_draft_origin->ordered_ancestors.size()==2U&&
            core::score_identity_hex(g_score_draft_origin->ordered_ancestors.back().score)==manual_identity,
            "second native continuation discarded or reordered manual ancestors");
        edit_native_fracture();
        const auto second_manual_path=temporary/"second-manual"/"edited.fmscore";
        save_score_draft_bundle(window,second_manual_path);
        require(research::load_score_bundle(second_manual_path,registry).manual_origin->ordered_ancestors.size()==2U,
            "second native edit/save/reopen lost durable manual history");
        SendMessageW(window.hwnd_,kRenderMessage,0U,0U);
        DestroyWindow(window.hwnd_);
        std::filesystem::remove_all(research::filesystem_path(temporary_root));
        report<<"PASS: native score open, shuffled seek, read-only guard, source toggle, step, scrollbar, CPU export/replay, four typed trajectory previews with retained proof, exact editor restoration, incremental analysis pause/resume/stale timers, independent measurement replay, contact/A-B presentation fitted above and beside actual controls across small-editor entry, native resize and minimum control geometry, ordinary editor viewport/tracking restoration, Unicode receipts and >350-character logical native score/WIC/text/provenance/export/manual-origin paths, new temporal macro/parameter/morph/reset controls and reopened exact sequence export; saved typed trajectory continuation, exact-key editing, durable manual ancestry, two-generation save/reopen and byte-exact manual export\n";
        return EXIT_SUCCESS;
    } catch(const std::exception& error) {
        report<<"FAIL: "<<error.what()<<'\n';
        if(g_score_ui.cursor) close_score_document(window);
        if(IsWindow(window.hwnd_)) DestroyWindow(window.hwnd_);
        std::error_code ignored;
        try { if(!temporary_root.empty()) std::filesystem::remove_all(research::filesystem_path(temporary_root),ignored); }
        catch(const std::exception&) {}
        return EXIT_FAILURE;
    }
}

} // namespace faultmine::platform::win32
