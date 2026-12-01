#include "faultmine/exploration_campaign.hpp"
#include <shellapi.h>

namespace faultmine::platform::win32 {
namespace {
constexpr UINT kCampaignNew=2401U,kCampaignResume=2402U,kCampaignOpen=2403U,kCampaignVerify=2404U;
constexpr UINT kCampaignFamily=2421U,kCampaignIntent=2422U,kCampaignRadius=2423U,kCampaignCount=2424U;
constexpr UINT kCampaignDistance=2425U,kCampaignAxis=2426U,kCampaignDirection=2427U,kCampaignReference=2428U;
constexpr wchar_t kCampaignPromptClass[]=L"FAULTMINE.ExplorationPrompt";
constexpr wchar_t kCampaignProgressClass[]=L"FAULTMINE.ExplorationProgress";
std::filesystem::path g_last_campaign;
struct NativeCampaignSettings {
    core::GeneFamily family{core::GeneFamily::structure};
    core::PhenotypeSearchMode intent{core::PhenotypeSearchMode::neighbour};
    core::MutationRadius radius{core::MutationRadius::low};
    std::uint32_t count{32U};
    std::uint64_t maximum_distance{10000U};
    core::PhenotypeAxis axis{core::PhenotypeAxis::edge_energy};
    int direction{1};
    bool reference{},accepted{};
};
struct NativeCampaignProgress { bool stop{}; HWND text{},window{}; };
NativeCampaignProgress* g_campaign_progress{};
bool g_campaign_prompt_active{};
struct CampaignPromptCleanup {
    HWND popup{},owner{};
    bool owner_enabled{};
    ~CampaignPromptCleanup() {
        if(IsWindow(popup)) DestroyWindow(popup);
        g_campaign_prompt_active=false;
        EnableWindow(owner,owner_enabled?TRUE:FALSE);
    }
};

bool intercept_exploration_busy(const UINT message) noexcept {
    if(!g_campaign_progress&&!g_campaign_prompt_active) return false;
    if(message==WM_CLOSE) { if(g_campaign_progress) g_campaign_progress->stop=true; return true; }
    return message==WM_COMMAND||message==WM_HOTKEY||message==WM_KEYDOWN||message==WM_KEYUP;
}
void update_campaign_prompt(const HWND window) {
    const auto mode=SendDlgItemMessageW(window,kCampaignIntent,CB_GETCURSEL,0U,0U);
    EnableWindow(GetDlgItem(window,kCampaignDistance),mode==1);
    EnableWindow(GetDlgItem(window,kCampaignAxis),mode==2);
    EnableWindow(GetDlgItem(window,kCampaignDirection),mode==2);
}
LRESULT CALLBACK campaign_prompt_proc(const HWND window,const UINT message,const WPARAM w_param,const LPARAM l_param) {
    auto* state=reinterpret_cast<NativeCampaignSettings*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        state=static_cast<NativeCampaignSettings*>(reinterpret_cast<const CREATESTRUCTW*>(l_param)->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(message==WM_COMMAND&&LOWORD(w_param)==kCampaignIntent&&HIWORD(w_param)==CBN_SELCHANGE) { update_campaign_prompt(window); return 0; }
    if(message==WM_COMMAND&&state) {
        if(LOWORD(w_param)==IDCANCEL) { DestroyWindow(window); return 0; }
        if(LOWORD(w_param)==IDOK) {
            std::uint64_t count{},distance{};
            if(!parse_u64_edit(GetDlgItem(window,kCampaignCount),count)||count<1U||count>64U||
               !parse_u64_edit(GetDlgItem(window,kCampaignDistance),distance)||distance>10000000U) {
                MessageBoxW(window,L"Choose 1..64 specimens and a distance ceiling from 0 to 10000000.",L"FAULTMINE exploration",MB_OK|MB_ICONERROR); return 0;
            }
            state->count=static_cast<std::uint32_t>(count); state->maximum_distance=distance;
            state->family=static_cast<core::GeneFamily>(SendDlgItemMessageW(window,kCampaignFamily,CB_GETCURSEL,0U,0U));
            state->intent=static_cast<core::PhenotypeSearchMode>(SendDlgItemMessageW(window,kCampaignIntent,CB_GETCURSEL,0U,0U));
            state->radius=static_cast<core::MutationRadius>(SendDlgItemMessageW(window,kCampaignRadius,CB_GETCURSEL,0U,0U));
            state->axis=static_cast<core::PhenotypeAxis>(SendDlgItemMessageW(window,kCampaignAxis,CB_GETCURSEL,0U,0U));
            state->direction=SendDlgItemMessageW(window,kCampaignDirection,CB_GETCURSEL,0U,0U)==0?1:-1;
            state->reference=SendDlgItemMessageW(window,kCampaignReference,BM_GETCHECK,0U,0U)==BST_CHECKED;
            if(state->intent==core::PhenotypeSearchMode::directional&&state->axis==core::PhenotypeAxis::temporal_change&&!state->reference) {
                MessageBoxW(window,L"Temporal change requires an explicit previous-frame comparison.",L"FAULTMINE exploration",MB_OK|MB_ICONERROR); return 0;
            }
            state->accepted=true; DestroyWindow(window); return 0;
        }
    }
    if(message==WM_CLOSE) { DestroyWindow(window); return 0; }
    return DefWindowProcW(window,message,w_param,l_param);
}
HWND make_campaign_popup(MainWindow& owner,const wchar_t* class_name,WNDPROC procedure,const wchar_t* title,
    const int width,const int height,void* state) {
    WNDCLASSEXW klass{}; klass.cbSize=sizeof(klass); klass.lpfnWndProc=procedure; klass.hInstance=owner.instance_;
    klass.hCursor=LoadCursorW(nullptr,IDC_ARROW); klass.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1); klass.lpszClassName=class_name;
    if(!RegisterClassExW(&klass)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) throw std::runtime_error("could not register exploration controls");
    RECT rectangle{}; GetWindowRect(owner.hwnd_,&rectangle);
    const int x=rectangle.left+std::max(0,static_cast<int>(rectangle.right-rectangle.left-width)/2);
    const int y=rectangle.top+std::max(0,static_cast<int>(rectangle.bottom-rectangle.top-height)/2);
    const auto window=CreateWindowExW(WS_EX_DLGMODALFRAME,class_name,title,WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_VISIBLE,
      x,y,width,height,owner.hwnd_,nullptr,owner.instance_,state);
    if(!window) throw std::runtime_error("could not create exploration window");
    return window;
}
HWND campaign_control(MainWindow& owner,HWND parent,const wchar_t* klass,const wchar_t* text,DWORD style,
    int x,int y,int width,int height,UINT id=0U) {
    const auto control=CreateWindowExW(0U,klass,text,WS_CHILD|WS_VISIBLE|style,x,y,width,height,parent,
      reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),owner.instance_,nullptr);
    if(!control) throw std::runtime_error("could not create exploration control");
    owner.set_default_font(control); return control;
}
bool prompt_native_campaign(MainWindow& owner,NativeCampaignSettings& state) {
    state.reference=owner.session_.current_frame()>0U;
    const auto window=make_campaign_popup(owner,kCampaignPromptClass,campaign_prompt_proc,L"Mine around the current specimen",550,432,&state);
    const CampaignPromptCleanup cleanup{window,owner.hwnd_,IsWindowEnabled(owner.hwnd_)!=FALSE};
    const auto combo=[&](UINT id,int y,const std::vector<const wchar_t*>& labels,int selected) {
        const auto control=campaign_control(owner,window,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,222,y,296,240,id);
        for(const auto label:labels) SendMessageW(control,CB_ADDSTRING,0U,reinterpret_cast<LPARAM>(label));
        SendMessageW(control,CB_SETCURSEL,static_cast<WPARAM>(selected),0U); return control;
    };
    const auto label=[&](const wchar_t* text,int y) { campaign_control(owner,window,L"STATIC",text,SS_LEFT,18,y+3,198,24); };
    label(L"Disturb this gene family",18); combo(kCampaignFamily,18,{L"All",L"Structure",L"Representation",L"Colour",L"Temporal",L"Spatial masks"},1);
    label(L"Search intent",56); combo(kCampaignIntent,56,{L"Explore coverage",L"More like the anchor",L"Move a named measurement"},1);
    label(L"Starting mutation radius",94); combo(kCampaignRadius,94,{L"Low",L"Medium",L"High"},0);
    label(L"Specimen budget (1..64)",132);
    campaign_control(owner,window,L"EDIT",L"32",ES_NUMBER|ES_AUTOHSCROLL|WS_BORDER|WS_TABSTOP,222,132,120,25,kCampaignCount);
    label(L"Maximum neighbour distance",170);
    campaign_control(owner,window,L"EDIT",L"10000",ES_NUMBER|ES_AUTOHSCROLL|WS_BORDER|WS_TABSTOP,222,170,120,25,kCampaignDistance);
    label(L"Directional measurement",208); combo(kCampaignAxis,208,{L"Brightness",L"Edge energy",L"Colour separation",L"Spatial variation",L"Asymmetry",L"Block seams",L"Temporal change"},1);
    label(L"Measurement direction",246); combo(kCampaignDirection,246,{L"Increase",L"Decrease"},0);
    const auto reference=campaign_control(owner,window,L"BUTTON",L"Compare with previous semantic frame",BS_AUTOCHECKBOX|WS_TABSTOP,18,284,500,25,kCampaignReference);
    SendMessageW(reference,BM_SETCHECK,state.reference?BST_CHECKED:BST_UNCHECKED,0U); EnableWindow(reference,state.reference?TRUE:FALSE);
    const auto summary=L"Frame "+std::to_wstring(owner.session_.current_frame())+L". Current locks are preserved. Measurements describe difference; you decide artistic value.";
    campaign_control(owner,window,L"STATIC",summary.c_str(),SS_LEFT,18,316,500,42);
    campaign_control(owner,window,L"BUTTON",L"Choose output...",BS_DEFPUSHBUTTON|WS_TABSTOP,282,367,142,27,IDOK);
    campaign_control(owner,window,L"BUTTON",L"Cancel",BS_PUSHBUTTON|WS_TABSTOP,434,367,84,27,IDCANCEL);
    update_campaign_prompt(window); g_campaign_prompt_active=true; EnableWindow(owner.hwnd_,FALSE);
    MSG message{};
    while(IsWindow(window)) {
        const auto status=GetMessageW(&message,nullptr,0U,0U);
        if(status<=0) { if(status==0) PostQuitMessage(static_cast<int>(message.wParam)); DestroyWindow(window); break; }
        if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE) { DestroyWindow(window); continue; }
        if(!IsDialogMessageW(window,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    g_campaign_prompt_active=false; EnableWindow(owner.hwnd_,TRUE); SetForegroundWindow(owner.hwnd_); return state.accepted;
}
LRESULT CALLBACK campaign_progress_proc(HWND window,UINT message,WPARAM w_param,LPARAM l_param) {
    auto* state=reinterpret_cast<NativeCampaignProgress*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        state=static_cast<NativeCampaignProgress*>(reinterpret_cast<const CREATESTRUCTW*>(l_param)->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(state&&(message==WM_CLOSE||(message==WM_COMMAND&&LOWORD(w_param)==IDCANCEL))) {
        state->stop=true; SetWindowTextW(state->text,L"Finishing the current bounded batch. The checkpoint and completed specimens will remain resumable.");
        EnableWindow(GetDlgItem(window,IDCANCEL),FALSE); return 0;
    }
    return DefWindowProcW(window,message,w_param,l_param);
}
struct CampaignHandle {
    HANDLE value{INVALID_HANDLE_VALUE};
    ~CampaignHandle() { if(value&&value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    CampaignHandle()=default;
    CampaignHandle(const CampaignHandle&)=delete;
    CampaignHandle& operator=(const CampaignHandle&)=delete;
};
std::wstring quote_process_argument(const std::wstring& value) {
    std::wstring result=L"\""; std::size_t slashes=0U;
    for(const auto character:value) {
        if(character==L'\\') { ++slashes; continue; }
        if(character==L'\"') { result.append(slashes*2U+1U,L'\\'); result+=character; slashes=0U; continue; }
        result.append(slashes,L'\\'); slashes=0U; result+=character;
    }
    result.append(slashes*2U,L'\\'); result+=L'\"'; return result;
}
std::filesystem::path exploration_executable() {
    std::array<wchar_t,32768U> executable{};
    const auto size=GetModuleFileNameW(nullptr,executable.data(),static_cast<DWORD>(executable.size()));
    if(size==0U||size>=executable.size()) throw std::runtime_error("could not locate the portable application directory");
    const auto result=std::filesystem::path{executable.data()}.parent_path()/"FAULTMINE-explore.exe";
    if(!std::filesystem::is_regular_file(result)) throw std::runtime_error("FAULTMINE-explore.exe must be beside the native application");
    return result;
}
void run_exploration_process(const std::vector<std::wstring>& arguments,const std::filesystem::path& log,
    NativeCampaignProgress& progress) {
    const auto executable=exploration_executable();
    std::wstring command=quote_process_argument(executable.wstring());
    for(const auto& argument:arguments) { command+=L' '; command+=quote_process_argument(argument); }
    if(command.size()>=32767U) throw std::runtime_error("exploration command exceeds Windows argument capacity");
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    CampaignHandle output,input,process,thread;
    output.value=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&security,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    input.value=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(output.value==INVALID_HANDLE_VALUE||input.value==INVALID_HANDLE_VALUE) throw std::runtime_error("could not create campaign process log");
    STARTUPINFOW startup{}; startup.cb=sizeof(startup); startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdInput=input.value; startup.hStdOutput=output.value; startup.hStdError=output.value;
    PROCESS_INFORMATION information{};
    if(!CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,
        executable.parent_path().c_str(),&startup,&information)) throw std::runtime_error("could not start the packaged exploration tool");
    process.value=information.hProcess; thread.value=information.hThread;
    std::optional<int> quit;
    for(;;) {
        const auto waited=MsgWaitForMultipleObjects(1U,&process.value,FALSE,100U,QS_ALLINPUT);
        if(waited==WAIT_OBJECT_0) break;
        if(waited==WAIT_FAILED) throw std::runtime_error("exploration process wait failed");
        MSG message{};
        while(PeekMessageW(&message,nullptr,0U,0U,PM_REMOVE)) {
            if(message.message==WM_QUIT) { quit=static_cast<int>(message.wParam); progress.stop=true; continue; }
            if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE) { SendMessageW(progress.window,WM_COMMAND,IDCANCEL,0U); continue; }
            if(!IsDialogMessageW(progress.window,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
        }
    }
    DWORD code{}; if(!GetExitCodeProcess(process.value,&code)) throw std::runtime_error("could not read exploration exit status");
    if(quit) PostQuitMessage(*quit);
    if(code!=0U) {
        CloseHandle(output.value); output.value=INVALID_HANDLE_VALUE;
        std::string details; try { details=research::read_file(log,64U*1024U); } catch(const std::exception&) { details="See retained process log."; }
        throw std::runtime_error("canonical campaign stopped with exit "+std::to_string(code)+": "+details);
    }
}
class NativeCampaignModal {
public:
    explicit NativeCampaignModal(MainWindow& owner):owner_(owner),was_enabled_(IsWindowEnabled(owner.hwnd_)!=FALSE) {
        if(g_campaign_progress) throw std::runtime_error("another native campaign is already running");
        g_temporal_ui.playing=false; update_timer(owner);
        try {
            state.window=make_campaign_popup(owner,kCampaignProgressClass,campaign_progress_proc,L"Canonical exploration campaign",550,188,&state);
            state.text=campaign_control(owner,state.window,L"STATIC",L"Preparing a bounded CPU batch...",SS_LEFT,18,18,500,80);
            campaign_control(owner,state.window,L"BUTTON",L"Finish batch, then stop",BS_PUSHBUTTON|WS_TABSTOP,314,116,204,28,IDCANCEL);
            g_campaign_progress=&state; EnableWindow(owner.hwnd_,FALSE);
        } catch(...) {
            if(IsWindow(state.window)) DestroyWindow(state.window);
            EnableWindow(owner.hwnd_,was_enabled_?TRUE:FALSE);
            throw;
        }
    }
    ~NativeCampaignModal() {
        g_campaign_progress=nullptr; if(IsWindow(state.window)) DestroyWindow(state.window);
        EnableWindow(owner_.hwnd_,was_enabled_?TRUE:FALSE); SetForegroundWindow(owner_.hwnd_);
    }
    NativeCampaignModal(const NativeCampaignModal&)=delete;
    NativeCampaignModal& operator=(const NativeCampaignModal&)=delete;
    NativeCampaignProgress state;
private:
    MainWindow& owner_;
    bool was_enabled_{};
};
core::ExplorationCampaign read_native_campaign(MainWindow& owner,const std::filesystem::path& directory) {
    auto loaded=core::resume_exploration_campaign(research::read_file(directory/"campaign.checkpoint.json",core::kMaximumCampaignCheckpointBytes),owner.session_.registry().schema_registry());
    if(!loaded.ok()) throw std::runtime_error(loaded.error);
    return std::move(*loaded.campaign);
}
core::CampaignProgress drive_native_campaign(MainWindow& owner,const std::filesystem::path& directory,
    std::vector<std::wstring> initial_arguments,const bool verify=false,const std::uint32_t stop_after_batches=0U) {
    NativeCampaignModal modal(owner); core::CampaignProgress result;
    static std::uint64_t log_serial=0U; std::uint32_t batches=0U;
    auto arguments=std::move(initial_arguments);
    for(;;) {
        const auto log=directory.parent_path()/(L"native-campaign-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(log_serial++)+L".log");
        const auto message=verify?L"Fresh CPU replay is checking every retained image and descriptor.":
          L"Evaluating at most four new specimens. Previous results are replayed before each resume. Escape stops after this batch.";
        SetWindowTextW(modal.state.text,message); UpdateWindow(modal.state.window);
        run_exploration_process(arguments,log,modal.state); ++batches;
        const auto campaign=read_native_campaign(owner,directory); result=campaign.progress();
        g_last_campaign=directory;
        const auto detail=L"Retained "+std::to_wstring(result.evaluated)+L" / "+std::to_wstring(campaign.request().candidate_budget)+L" specimens; "+std::to_wstring(result.occupied_cells)+L" occupied cells.\r\n"+directory.wstring();
        SetWindowTextW(modal.state.text,detail.c_str()); UpdateWindow(modal.state.window);
        if(verify||result.complete||modal.state.stop||(stop_after_batches&&batches>=stop_after_batches)) break;
        arguments={L"resume",L"--out",directory.wstring(),L"--stop-after",L"4",L"--workers",L"1"};
    }
    return result;
}
core::CampaignProgress start_native_campaign(MainWindow& owner,const NativeCampaignSettings& settings,
    const std::filesystem::path& root,const std::uint32_t stop_after_batches=0U) {
    const auto* source=owner.session_.full_source();
    if(!source||source->bytes.size()>16U*1024U*1024U) throw std::runtime_error("native campaigns require a canonical source of at most4 megapixels");
    if(owner.session_.current_frame()>4095U) throw std::runtime_error("native campaign frames must be0..4095");
    if(settings.count==0U||settings.count>64U) throw std::runtime_error("native campaign budget must be1..64");
    if(settings.reference&&owner.session_.current_frame()==0U) throw std::runtime_error("frame0 has no previous semantic reference");
    (void)exploration_executable();
    std::string error; auto project=owner.session_.make_project_document(&error);
    if(!project) throw std::runtime_error(error);
    project->source.path_utf8="source.bmp";
    const auto project_bytes=app::serialize_project_canonical(*project);
    const auto genome_bytes=core::serialize_canonical_genome(owner.session_.genome());
    if(project_bytes.size()>16U*1024U*1024U||genome_bytes.size()>4U*1024U*1024U) throw std::runtime_error("native anchor snapshot exceeds its provenance byte ceiling");
    if(!std::filesystem::create_directory(root)) throw std::runtime_error("choose a new campaign output directory");
    const auto anchor=root/"anchor",directory=root/"campaign";
    research::write_file(anchor/"source.bmp",research::encode_bmp(*source),research::WriteMode::create);
    research::write_file(anchor/"anchor.genome.json",genome_bytes,research::WriteMode::create);
    research::write_file(anchor/"anchor.fmproj",project_bytes,research::WriteMode::create);
    std::vector<std::wstring> arguments{L"start",L"--out",directory.wstring(),L"--source",(anchor/"source.bmp").wstring(),L"--genome",(anchor/"anchor.genome.json").wstring(),
      L"--count",std::to_wstring(settings.count),L"--epoch",L"8",L"--stop-after",L"4",L"--workers",L"1",L"--seed",std::to_wstring(owner.session_.genome().root_seed.value),
      L"--family",utf8_to_wide(std::string{core::gene_family_name(settings.family)}),L"--radius",utf8_to_wide(std::string{core::mutation_radius_name(settings.radius)}),
      L"--intent",utf8_to_wide(std::string{core::phenotype_search_mode_name(settings.intent)}),L"--frame",std::to_wstring(owner.session_.current_frame())};
    if(settings.reference) { arguments.push_back(L"--reference-frame"); arguments.push_back(std::to_wstring(owner.session_.current_frame()-1U)); }
    if(settings.intent==core::PhenotypeSearchMode::neighbour) { arguments.push_back(L"--maximum-distance"); arguments.push_back(std::to_wstring(settings.maximum_distance)); }
    if(settings.intent==core::PhenotypeSearchMode::directional) {
        arguments.push_back(L"--direction-axis"); arguments.push_back(utf8_to_wide(std::string{core::phenotype_axis_name(settings.axis)}));
        arguments.push_back(L"--direction"); arguments.push_back(settings.direction>0?L"up":L"down");
        arguments.push_back(L"--minimum-progress"); arguments.push_back(L"1");
    }
    for(const auto& lock:owner.session_.locks().operators) { arguments.push_back(L"--lock-operator"); arguments.push_back(utf8_to_wide(lock.to_string())); }
    for(const auto& lock:owner.session_.locks().parameters) { arguments.push_back(L"--lock-parameter"); arguments.push_back(utf8_to_wide(lock.instance_id.to_string()+":"+lock.parameter)); }
    return drive_native_campaign(owner,directory,std::move(arguments),false,stop_after_batches);
}
void show_campaign_navigator(MainWindow& owner,const std::filesystem::path& directory) {
    if(directory.empty()) throw std::runtime_error("start or resume a campaign before opening its navigator");
    const auto file=directory/"OPEN-EXPLORATION.html";
    if(!std::filesystem::is_regular_file(file)) throw std::runtime_error("campaign navigator is unavailable; finish or resume a CPU batch first");
    const auto opened=ShellExecuteW(owner.hwnd_,L"open",file.c_str(),nullptr,directory.c_str(),SW_SHOWNORMAL);
    if(reinterpret_cast<INT_PTR>(opened)<=32) throw std::runtime_error("could not open the local navigator; open OPEN-EXPLORATION.html in your browser");
}
void install_exploration_menu(MainWindow& owner) {
    const auto menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,kCampaignNew,L"&Mine around current specimen...");
    AppendMenuW(menu,MF_STRING,kCampaignResume,L"&Resume saved campaign...");
    AppendMenuW(menu,MF_SEPARATOR,0U,nullptr);
    AppendMenuW(menu,MF_STRING,kCampaignOpen,L"&Open last phenotype navigator");
    AppendMenuW(menu,MF_STRING,kCampaignVerify,L"&Verify last campaign with CPU replay");
    AppendMenuW(owner.menu_,MF_POPUP,reinterpret_cast<UINT_PTR>(menu),L"E&xplore [research]");
}
bool exploration_research_command(MainWindow& owner,const UINT command) {
    if(command<kCampaignNew||command>kCampaignVerify) return false;
    if(research_score_active()) { score_status(owner,L"Close score playback to explore the editable specimen."); return true; }
    g_temporal_ui.playing=false; update_timer(owner);
    if(command==kCampaignOpen) { show_campaign_navigator(owner,g_last_campaign); return true; }
    if(command==kCampaignVerify) {
        if(g_last_campaign.empty()) throw std::runtime_error("start or resume a campaign before verifying it");
        (void)drive_native_campaign(owner,g_last_campaign,{L"verify",L"--out",g_last_campaign.wstring()},true);
        owner.transient_status_="Fresh CPU campaign replay passed; all retained specimens and receipts agree."; owner.update_status(); return true;
    }
    std::array<wchar_t,32768U> filename{};
    OPENFILENAMEW dialog{}; dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=owner.hwnd_;
    dialog.lpstrFile=filename.data(); dialog.nMaxFile=static_cast<DWORD>(filename.size()); dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    core::CampaignProgress progress;
    if(command==kCampaignNew) {
        if(!owner.session_.has_source()) throw std::runtime_error("load or generate a source before mining around it");
        NativeCampaignSettings settings; if(!prompt_native_campaign(owner,settings)) return true;
        const std::wstring name=L"faultmine-excavation"; std::copy(name.begin(),name.end(),filename.begin());
        dialog.lpstrTitle=L"Name a new excavation directory"; dialog.lpstrFilter=L"Excavation directory\0*\0\0";
        if(!GetSaveFileNameW(&dialog)) return true;
        progress=start_native_campaign(owner,settings,std::filesystem::path{filename.data()});
    } else {
        dialog.lpstrTitle=L"Open campaign.checkpoint.json"; dialog.lpstrFilter=L"Campaign checkpoint\0campaign.checkpoint.json\0JSON\0*.json\0\0";
        dialog.Flags|=OFN_FILEMUSTEXIST;
        if(!GetOpenFileNameW(&dialog)) return true;
        const std::filesystem::path selected{filename.data()};
        if(selected.filename()!=L"campaign.checkpoint.json") throw std::runtime_error("select the campaign.checkpoint.json file of the retained campaign");
        const auto directory=selected.parent_path();
        progress=drive_native_campaign(owner,directory,{L"resume",L"--out",directory.wstring(),L"--stop-after",L"4",L"--workers",L"1"});
    }
    owner.transient_status_=(progress.complete?"Completed ":"Paused after ")+std::to_string(progress.evaluated)+" canonical specimens; original editor state retained.";
    owner.update_status(); show_campaign_navigator(owner,g_last_campaign); return true;
}
} // namespace
int run_campaign_ui_self_test(const HINSTANCE instance) {
    std::ofstream report("campaign-ui-self-test.txt",std::ios::trunc);
    MainWindow window{instance}; std::filesystem::path temporary;
    const auto require=[](bool value,const char* message) { if(!value) throw std::runtime_error(message); };
    try {
        require(window.create(),"native campaign window creation failed");
        ExplorerTrayPanel tray{window}; std::string error;
        require(tray.attach(&error),"native campaign tray attachment failed"); install_temporal_ui(window);
        core::GeneratedSourceSpec spec; spec.width=64U; spec.height=48U;
        auto source=core::generate_source(spec); require(source.ok(),"campaign source fixture failed");
        require(window.session_.set_source(*source.image,core::source_identity_hex(*source.image),L"fixture.bmp",&error),"campaign fixture source rejected");
        const auto genome=*core::expand_wave2_macro("wavelet-tide",core::RootSeed{123U});
        require(window.session_.promote_exploration_genome(genome,&error),"campaign fixture genome rejected");
        require(window.session_.toggle_parameter_lock(0U,"levels").ok(),"campaign fixture lock rejected");
        window.session_.seek_frame(2U); window.session_.set_proxy_enabled(true);
        const auto original_genome=window.session_.genome_identity(),original_source=window.session_.source_identity();
        const auto original_locks=window.session_.locks();
        {
            NativeCampaignModal modal(window);
            SendMessageW(window.hwnd_,WM_COMMAND,command_reroll,0U);
            SendMessageW(window.hwnd_,WM_HOTKEY,hotkey_tray_breed,0U);
            SendMessageW(modal.state.window,WM_COMMAND,IDCANCEL,0U);
            require(modal.state.stop&&window.session_.genome_identity()==original_genome,"native campaign controls failed to isolate the editor or request a clean stop");
        }
        temporary=std::filesystem::temp_directory_path()/(std::wstring{L"faultmine-campaign-é-色 & review-"}+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        NativeCampaignSettings settings; settings.count=8U; settings.reference=true; settings.intent=core::PhenotypeSearchMode::coverage;
        const auto partial=start_native_campaign(window,settings,temporary,1U);
        require(partial.evaluated==4U&&!partial.complete,"native four-specimen batch did not leave a precise partial checkpoint");
        const auto checkpoint=read_native_campaign(window,temporary/"campaign");
        require(checkpoint.request().frame_index==2U&&checkpoint.request().reference_frame==1U&&checkpoint.request().locks.parameters.size()==1U,"native campaign lost frame/reference/lock intent");
        const auto project=app::parse_project(research::read_file(temporary/"anchor/anchor.fmproj",16U*1024U*1024U),window.session_.registry().schema_registry());
        require(project.ok()&&project.project->genome==genome&&project.project->locks==original_locks,"native retained anchor project lost editable provenance");
        const auto directory=temporary/"campaign";
        const auto completed=drive_native_campaign(window,directory,{L"resume",L"--out",directory.wstring(),L"--stop-after",L"4",L"--workers",L"1"});
        require(completed.complete&&completed.evaluated==8U,"native campaign did not resume to its declared finite budget");
        const auto before=research::read_file(directory/"campaign.checkpoint.json",core::kMaximumCampaignCheckpointBytes);
        const auto modified=std::filesystem::last_write_time(directory/"campaign.checkpoint.json");
        require(drive_native_campaign(window,directory,{L"verify",L"--out",directory.wstring()},true).complete,"native campaign fresh CPU verification failed");
        require(research::read_file(directory/"campaign.checkpoint.json",core::kMaximumCampaignCheckpointBytes)==before&&std::filesystem::last_write_time(directory/"campaign.checkpoint.json")==modified,"native verification changed checkpoint bytes or timestamp");
        require(window.session_.genome_identity()==original_genome&&window.session_.source_identity()==original_source&&window.session_.locks()==original_locks&&window.session_.current_frame()==2U&&window.session_.proxy_enabled(),"native excavation mutated the editable specimen");
        require(IsWindowEnabled(window.hwnd_)&&!g_campaign_progress&&!g_campaign_prompt_active,"native campaign failed to restore window input");
        DestroyWindow(window.hwnd_); std::filesystem::remove_all(temporary); g_last_campaign.clear();
        report<<"PASS: native campaign controls, exact anchor/locks/frame, quoted Unicode paths, partial batch/resume, fresh CPU verification and editor isolation\n";
        return EXIT_SUCCESS;
    } catch(const std::exception& error) {
        report<<"FAIL: "<<error.what()<<'\n';
        if(IsWindow(window.hwnd_)) DestroyWindow(window.hwnd_);
        std::error_code ignored; if(!temporary.empty()) std::filesystem::remove_all(temporary,ignored);
        g_last_campaign.clear(); return EXIT_FAILURE;
    }
}
} // namespace faultmine::platform::win32
