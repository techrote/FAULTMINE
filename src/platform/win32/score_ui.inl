// Thin native presentation and authoring controls; all pixels remain CPU-owned.
namespace faultmine::platform::win32 {
namespace {
constexpr UINT kScoreOpen=2301U,kScoreClose=2302U,kScoreExportStill=2303U,kScoreExportSequence=2304U;
constexpr UINT kScoreDraftBegin=2310U,kScoreDraftMorph=2311U,kScoreDraftHold=2312U,kScoreDraftSourceCarry=2313U,kScoreDraftSourceReset=2314U;
constexpr UINT kScoreDraftResetAll=2315U,kScoreDraftResetSelected=2316U,kScoreDraftSave=2317U,kScoreDraftPreview=2318U,kScoreDraftDuration=2319U;
constexpr UINT kScoreTrajectoryFirst=2320U;
constexpr UINT kWave2MacroFirst=2340U,kGeneratedSourceFirst=2350U,kScoreScroll=2370U;
struct SavedScoreControl { HWND window{}; bool enabled{},visible{}; };
struct ScoreUiState {
    std::unique_ptr<core::ScoreCursor> cursor;
    std::optional<core::ScoreRenderResult> rendered;
    std::optional<app::SessionModel> saved_session;
    std::optional<research::GeneratedSourceProvenance> source_provenance;
    std::optional<core::ScoreTrajectoryDerivation> trajectory;
    std::filesystem::path saved_project_path,score_path;
    std::uint64_t frame{};
    bool show_source{};
    std::vector<SavedScoreControl> controls;
    std::vector<UINT> disabled_menu_items;
    HWND inspector{},band{},scroll{};
    std::array<HWND,7U> buttons{};
};
ScoreUiState g_score_ui;
app::ScoreAuthoringModel g_score_draft;

void score_status(MainWindow& owner,const std::wstring& extra={}) {
    if(!g_score_ui.cursor) return;
    const auto& score=g_score_ui.cursor->score();
    std::wstring title=L"FAULTMINE | SCORE "+g_score_ui.score_path.filename().wstring()+L" | frame "+std::to_wstring(g_score_ui.frame)+L" / "+std::to_wstring(score.frame_count-1U);
    title+=g_temporal_ui.playing?L" | PLAY":L" | PAUSE"; title+=L" | CPU canonical | Draft/HOLD";
    SetWindowTextW(owner.hwnd_,title.c_str());
    std::wstring status=L"Authored score | "+std::to_wstring(score.frame_count)+L" frames | "+std::to_wstring(score.keyframes.size())+L" keys | "+std::to_wstring(score.sources.size())+L" identified sources";
    status+=extra.empty()?L" | Space plays, arrows seek, B shows source, Close restores the editor":L" | "+extra;
    SetWindowTextW(owner.status_,status.c_str());
}
void score_layout(MainWindow& owner) {
    if(!g_score_ui.cursor) return;
    RECT client{}; GetClientRect(owner.hwnd_,&client);
    const int width=std::max<LONG>(1L,client.right),height=std::max<LONG>(1L,client.bottom);
    const int canvas=std::max(1,width-kEditorWidth),top=std::max(0,height-kTrayHeight-kStatusHeight);
    MoveWindow(g_score_ui.inspector,canvas+12,12,kEditorWidth-24,std::max(1,height-kStatusHeight-24),TRUE);
    MoveWindow(g_score_ui.band,12,top+8,std::max(1,canvas-24),120,TRUE);
    MoveWindow(g_score_ui.scroll,12,top+134,std::max(1,canvas-24),22,TRUE);
    int x=12,y=top+168;
    for(std::size_t i=0U;i<g_score_ui.buttons.size();++i) {
        const int button_width=i==5U?110:70;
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
    const auto digest=[](const std::string& value) { return utf8_to_wide(value.substr(0U,32U))+L"\r\n"+utf8_to_wide(value.substr(32U)); };
    text+=L"\r\nSource cue at "+std::to_wstring(receipt.source_cue_frame)+L"\r\n\r\nScore\r\n"+digest(receipt.score_identity);
    text+=L"\r\n\r\nCurrent genome\r\n"+digest(receipt.genome_identity)+L"\r\n\r\nFrame identity\r\n"+digest(receipt.frame_identity);
    text+=L"\r\n\r\nNormalized source\r\n"+digest(receipt.source_identity);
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
    cues+=L"\r\n\r\n"; cues+=g_score_ui.show_source?L"Showing the exact current normalized source.":L"Showing the authoritative CPU frame. D3D11 only presents it.";
    SetWindowTextW(g_score_ui.band,cues.c_str());
    SCROLLINFO scroll{sizeof(SCROLLINFO),SIF_RANGE|SIF_PAGE|SIF_POS,0,static_cast<int>(score.frame_count-1U),1U,static_cast<int>(g_score_ui.frame),0};
    SetScrollInfo(g_score_ui.scroll,SB_CTL,&scroll,TRUE);
    SetWindowTextW(g_score_ui.buttons[3],g_temporal_ui.playing?L"Pause":L"Play");
    SetWindowTextW(g_score_ui.buttons[4],g_score_ui.show_source?L"Result":L"Source");
    score_status(owner);
}
void score_upload(MainWindow& owner) {
    if(!g_score_ui.cursor||!g_score_ui.rendered) return;
    const auto& result=*g_score_ui.rendered;
    const auto& image=g_score_ui.show_source?g_score_ui.cursor->sources()[result.receipt->source_index]:*result.image;
    if(const auto error=owner.renderer_.upload_image(image)) throw std::runtime_error(*error);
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
    for(UINT command=kGeneratedSourceFirst;command<kGeneratedSourceFirst+core::generated_source_patterns().size();++command) disable(command);
    for(UINT command=kScoreDraftBegin;command<=kScoreDraftDuration;++command) disable(command);
    for(UINT command=kScoreTrajectoryFirst;command<kScoreTrajectoryFirst+4U;++command) disable(command);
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
    const std::array<UINT,7U> commands{kCommandTemporalReset,kCommandTemporalStepBackward,kCommandTemporalStepForward,kCommandTemporalPlay,command_before,kScoreExportStill,kScoreClose};
    const std::array<const wchar_t*,7U> labels{L"Frame 0",L"-1",L"+1",L"Play",L"Source",L"Export frame",L"Close"};
    for(std::size_t i=0U;i<commands.size();++i) g_score_ui.buttons[i]=make(L"BUTTON",labels[i],BS_PUSHBUTTON,commands[i]);
    score_layout(owner);
}
void close_score_document(MainWindow& owner) {
    if(!g_score_ui.cursor) return;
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
    std::optional<core::ScoreTrajectoryDerivation> trajectory=std::nullopt) {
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
    g_score_ui.source_provenance=std::move(provenance);
    g_score_ui.trajectory=std::move(trajectory);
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
    open_score_cursor(owner,std::move(created.cursor),path,std::move(provenance),std::move(bundle.trajectory));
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
    request.source_provenance=g_score_ui.source_provenance?&*g_score_ui.source_provenance:nullptr;
    request.trajectory=g_score_ui.trajectory?&*g_score_ui.trajectory:nullptr;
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
    owner.update_status();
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
        if(changed) { owner.session_.reset_timeline(); owner.schedule_render(); }
    } else if(command==kScoreDraftMorph||command==kScoreDraftHold) {
        changed=g_score_draft.append_keyframe(owner.session_.current_frame(),owner.session_.genome(),command==kScoreDraftMorph?core::ScoreTransition::morph:core::ScoreTransition::hold,&error);
    } else if(command==kScoreDraftSourceCarry||command==kScoreDraftSourceReset) {
        if(!owner.session_.full_source()) throw std::runtime_error("load a same-size normalized source before capturing a cut");
        changed=g_score_draft.append_source_cut(owner.session_.current_frame(),*owner.session_.full_source(),command==kScoreDraftSourceReset,&error);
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
        research::save_score_bundle(path,*g_score_draft.score(),g_score_draft.sources(),owner.session_.registry());
        report_draft(owner,"Saved score "+core::score_identity_hex(*g_score_draft.score())); return true;
    } else if(command==kScoreDraftPreview) {
        auto preview=g_score_draft.make_preview_cursor();
        if(!preview.ok()) throw std::runtime_error(preview.error->message);
        open_score_cursor(owner,std::move(preview.cursor),L"Unsaved score draft"); return true;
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
    if(std::filesystem::exists(path)||std::filesystem::exists(recipe_path)) throw std::runtime_error("choose a new source filename; generated source creation never overwrites files");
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
    const auto sources=CreatePopupMenu(); const auto patterns=core::generated_source_patterns();
    for(std::size_t i=0U;i<patterns.size();++i) AppendMenuW(sources,MF_STRING,kGeneratedSourceFirst+static_cast<UINT>(i),utf8_to_wide(std::string{patterns[i]}).c_str());
    AppendMenuW(research,MF_POPUP,reinterpret_cast<UINT_PTR>(sources),L"Generate normalized source...");
    const auto menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,kScoreOpen,L"&Open authored score...");
    AppendMenuW(menu,MF_STRING,kScoreClose,L"&Close playback / restore editor");
    AppendMenuW(menu,MF_SEPARATOR,0U,nullptr);
    AppendMenuW(menu,MF_STRING,kScoreDraftBegin,L"&Begin 96-frame draft from current stack");
    AppendMenuW(menu,MF_STRING,kScoreDraftDuration,L"Set draft &duration...");
    AppendMenuW(menu,MF_STRING,kScoreDraftMorph,L"Capture &morph key at current frame");
    AppendMenuW(menu,MF_STRING,kScoreDraftHold,L"Capture &hold key at current frame");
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
void score_toggle_source(MainWindow& owner) { g_score_ui.show_source=!g_score_ui.show_source; score_upload(owner); }
bool score_research_command(MainWindow& owner,const UINT command) {
    if(exploration_research_command(owner,command)) return true;
    if(command==kScoreOpen) { open_score_ui(owner); return true; }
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
        if(message==WM_DESTROY) { g_score_ui={}; return false; }
        if(message==WM_SIZE) { score_layout(*owner); return false; }
        if(message==kRenderMessage) { owner->render_message_pending_=false; score_seek(*owner,g_score_ui.frame); return true; }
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
        g_temporal_ui.playing=false; update_timer(*owner);
        if(g_score_ui.cursor) score_status(*owner,L"ERROR: "+utf8_to_wide(error.what()));
        else owner->set_status_error(error.what());
        if(message==WM_COMMAND) show_error_box(window,L"Research action failed:\n"+utf8_to_wide(error.what()));
        return true;
    }
}

int run_score_ui_self_test(const HINSTANCE instance) {
    std::ofstream report("score-ui-self-test.txt",std::ios::trunc);
    MainWindow window{instance};
    std::filesystem::path temporary;
    const auto require=[](const bool condition,const char* message) { if(!condition) throw std::runtime_error(message); };
    try {
        require(window.create(),"native window creation failed");
        ExplorerTrayPanel tray{window}; std::string error;
        require(tray.attach(&error),"native tray attachment failed");
        install_temporal_ui(window);
        require(window.smoke_present(),"baseline native CPU/D3D presentation failed");
        window.session_.seek_frame(7U); window.session_.set_proxy_enabled(true);
        const auto original_genome=window.session_.genome_identity(),original_source=window.session_.source_identity();
        const auto original_locks=window.session_.locks();
        core::GeneratedSourceSpec source_spec; source_spec.width=64U; source_spec.height=48U;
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
        temporary=std::filesystem::temp_directory_path()/(L"faultmine-score-ui-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        research::save_score_bundle(temporary/L"piece.fmscore",score,bank,registry);
        auto loaded=research::load_score_bundle(temporary/L"piece.fmscore",registry);
        auto cursor=core::create_score_cursor(std::move(loaded.score),std::move(loaded.sources),registry);
        require(cursor.ok(),"native score cursor admission failed");
        open_score_cursor(window,std::move(cursor.cursor),temporary/L"piece.fmscore");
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
        research::ScoreReviewRequest output; output.directory=temporary/L"review"; output.frame_begin=2U; output.frame_end_exclusive=5U;
        const auto exported=research::export_score_review(score,bank,registry,output);
        require(exported.ok()&&exported.complete&&exported.delivered_frames==3U,"native shared score review export failed");
        output.mode=research::WriteMode::verify;
        require(research::export_score_review(score,bank,registry,output).ok(),"native exported review replay failed");
        close_score_document(window);
        require(!research_score_active()&&window.session_.genome_identity()==original_genome&&window.session_.source_identity()==original_source&&window.session_.current_frame()==7U&&window.session_.proxy_enabled()&&window.session_.locks()==original_locks,"closing native score did not restore editor state");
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
        SendMessageW(window.hwnd_,kRenderMessage,0U,0U);
        DestroyWindow(window.hwnd_);
        std::filesystem::remove_all(temporary);
        report<<"PASS: native score open, shuffled seek, read-only guard, source toggle, step, scrollbar, CPU export/replay, four typed trajectory previews with retained proof and exact editor restoration\n";
        return EXIT_SUCCESS;
    } catch(const std::exception& error) {
        report<<"FAIL: "<<error.what()<<'\n';
        if(g_score_ui.cursor) close_score_document(window);
        if(IsWindow(window.hwnd_)) DestroyWindow(window.hwnd_);
        std::error_code ignored; if(!temporary.empty()) std::filesystem::remove_all(temporary,ignored);
        return EXIT_FAILURE;
    }
}

} // namespace faultmine::platform::win32
