// Included inside score_ui.inl's private native namespace. Measurement and
// rendering stay in the CPU core; these are bounded disposable view products.
UINT_PTR g_next_score_analysis_timer=0xFA1200U;

core::ImageBuffer score_thumbnail(const core::ImageBuffer& source,const std::uint32_t maximum_width,const std::uint32_t maximum_height) {
    if(const auto error=core::validate_canonical_image(source)) throw std::runtime_error(error->message);
    auto width=source.width,height=source.height;
    if(width>maximum_width||height>maximum_height) {
        if(static_cast<std::uint64_t>(width)*maximum_height>static_cast<std::uint64_t>(height)*maximum_width) {
            height=static_cast<std::uint32_t>(std::max<std::uint64_t>(1U,static_cast<std::uint64_t>(height)*maximum_width/width)); width=maximum_width;
        } else {
            width=static_cast<std::uint32_t>(std::max<std::uint64_t>(1U,static_cast<std::uint64_t>(width)*maximum_height/height)); height=maximum_height;
        }
    }
    auto made=core::make_rgba8_image(width,height); if(!made.ok()) throw std::runtime_error(made.error->message);
    auto& result=*made.image;
    for(std::uint32_t y=0U;y<height;++y) for(std::uint32_t x=0U;x<width;++x) {
        const auto sx=static_cast<std::uint64_t>(x)*source.width/width,sy=static_cast<std::uint64_t>(y)*source.height/height;
        const auto from=static_cast<std::size_t>((sy*source.width+sx)*4U),to=(static_cast<std::size_t>(y)*width+x)*4U;
        for(std::size_t c=0U;c<4U;++c) result.bytes[to+c]=source.bytes[from+c];
    }
    return std::move(result);
}
void score_place_thumbnail(core::ImageBuffer& canvas,const core::ImageBuffer& thumbnail,const std::uint32_t x,const std::uint32_t y) {
    if(x>canvas.width||y>canvas.height||thumbnail.width>canvas.width-x||thumbnail.height>canvas.height-y) throw std::runtime_error("contact thumbnail exceeds its admitted presentation cell");
    for(std::uint32_t row=0U;row<thumbnail.height;++row) {
        const auto from=static_cast<std::size_t>(row)*thumbnail.width*4U,to=(static_cast<std::size_t>(y+row)*canvas.width+x)*4U;
        std::copy_n(thumbnail.bytes.begin()+static_cast<std::ptrdiff_t>(from),static_cast<std::size_t>(thumbnail.width)*4U,canvas.bytes.begin()+static_cast<std::ptrdiff_t>(to));
    }
}
core::ImageBuffer score_presentation_canvas(const std::uint32_t width,const std::uint32_t height) {
    auto made=core::make_rgba8_image(width,height); if(!made.ok()) throw std::runtime_error(made.error->message);
    for(std::size_t byte=0U;byte<made.image->bytes.size();byte+=4U) {
        made.image->bytes[byte]=18U; made.image->bytes[byte+1U]=20U; made.image->bytes[byte+2U]=26U; made.image->bytes[byte+3U]=255U;
    }
    return std::move(*made.image);
}
void score_frame_caption(core::ImageBuffer& image,const std::uint64_t frame,const std::uint32_t x,const std::uint32_t y) {
    constexpr std::array<std::string_view,10U> digits{"111101101101111","010110010010111","111001111100111","111001111001111","101101111001001","111100111001111","111100111101111","111001001001001","111101111101111","111101111001111"};
    const auto text=std::to_string(frame);
    for(std::size_t symbol=0U;symbol<text.size();++symbol) {
        const auto pattern=digits[static_cast<std::size_t>(text[symbol]-'0')];
        for(std::uint32_t gy=0U;gy<5U;++gy) for(std::uint32_t gx=0U;gx<3U;++gx) if(pattern[gy*3U+gx]=='1') {
            for(std::uint32_t dy=0U;dy<2U;++dy) for(std::uint32_t dx=0U;dx<2U;++dx) {
                const auto px=x+static_cast<std::uint32_t>(symbol)*8U+gx*2U+dx,py=y+gy*2U+dy;
                if(px>=image.width||py>=image.height) throw std::runtime_error("contact caption exceeds its presentation cell");
                const auto offset=(static_cast<std::size_t>(py)*image.width+px)*4U;
                image.bytes[offset]=210U; image.bytes[offset+1U]=220U; image.bytes[offset+2U]=230U;
            }
        }
    }
}
core::ImageBuffer score_contact_image() {
    constexpr std::uint32_t columns=4U,cell_width=200U,cell_height=148U;
    const auto count=g_score_ui.analysis.strip.size();
    if(count==0U||count>12U) throw std::runtime_error("analyze some frames before opening their contact strip");
    const auto rows=static_cast<std::uint32_t>((count+columns-1U)/columns);
    auto image=score_presentation_canvas(columns*cell_width,rows*cell_height);
    for(std::size_t index=0U;index<count;++index) {
        const auto& sample=g_score_ui.analysis.strip[index];
        const auto x=static_cast<std::uint32_t>(index%columns)*cell_width,y=static_cast<std::uint32_t>(index/columns)*cell_height;
        score_place_thumbnail(image,sample.thumbnail,x+4U+(192U-sample.thumbnail.width)/2U,y+4U+(128U-sample.thumbnail.height)/2U);
        score_frame_caption(image,sample.frame,x+8U,y+134U);
    }
    return image;
}
core::ImageBuffer score_comparison_image() {
    if(!g_score_ui.comparison_a||!g_score_ui.rendered) throw std::runtime_error("pin a score frame as A before comparing");
    const auto& first=g_score_ui.comparison_a->thumbnail;
    const auto second=score_thumbnail(*g_score_ui.rendered->image,512U,384U);
    auto image=score_presentation_canvas(1040U,408U);
    score_place_thumbnail(image,first,4U+(512U-first.width)/2U,4U+(384U-first.height)/2U);
    score_place_thumbnail(image,second,524U+(512U-second.width)/2U,4U+(384U-second.height)/2U);
    score_frame_caption(image,g_score_ui.comparison_a->frame,8U,394U);
    score_frame_caption(image,g_score_ui.frame,528U,394U);
    return image;
}
std::wstring score_analysis_inspector() {
    std::wstring text=L"\r\nTEMPORAL MEASUREMENTS\r\n";
    if(!g_score_ui.analysis.analyzer) return text+L"Not measured. Analyze/resume evaluates every exact frame.\r\nLag "+std::to_wstring(g_score_ui.analysis_spec.recurrence_lag)+L"; RGB threshold "+std::to_wstring(g_score_ui.analysis_spec.change_threshold)+L".\r\n";
    const auto& analysis=g_score_ui.analysis;
    const auto& report=analysis.analyzer->report();
    text+=analysis.failed?(report.complete?L"VIEW FAILED / MEASUREMENTS COMPLETE ":L"FAILED / partial "):analysis.running?L"RUNNING ":report.complete?L"COMPLETE ":L"PAUSED / partial ";
    text+=std::to_wstring(report.frames.size())+L" / "+std::to_wstring(report.spec.frame_end_exclusive)+L" frames\r\n";
    text+=L"Values 0..65535; reference frame 0. Recurrence measures luminance at lag "+std::to_wstring(report.spec.recurrence_lag)+L".\r\n";
    const core::TemporalFrameObservation* current=g_score_ui.frame<report.frames.size()?&report.frames[static_cast<std::size_t>(g_score_ui.frame)]:nullptr;
    for(std::size_t index=0U;index<core::kTemporalMetricCount;++index) {
        text+=utf8_to_wide(std::string{core::temporal_metric_name(static_cast<core::TemporalMetric>(index))})+L": ";
        text+=current&&current->metrics[index].available?std::to_wstring(current->metrics[index].value):L"unavailable";
        const auto& summary=report.summary[index];
        text+=L" | mean "+(summary.samples?std::to_wstring(summary.mean):L"unavailable")+L" (n="+std::to_wstring(summary.samples)+L")\r\n";
    }
    text+=L"Phase events: "+std::to_wstring(report.phase_events)+L" at occupancy jump >= "+std::to_wstring(report.spec.phase_threshold)+L".\r\nMeasurements describe change, not artistic quality.\r\n";
    const auto replay=g_score_ui.cursor->memory_estimate();
    text+=L"\r\nCPU PAYLOAD ADMISSION\r\nReplay source/history/private fields/working KiB: "+std::to_wstring(replay.source_bytes/1024U)+L" / "+std::to_wstring(replay.retained_history_bytes/1024U)+L" / "+std::to_wstring(replay.private_field_bytes/1024U)+L" / "+std::to_wstring(replay.working_bytes/1024U)+L"\r\n";
    text+=L"Analysis retained/working/input KiB: "+std::to_wstring(report.memory.retained_image_bytes/1024U)+L" / "+std::to_wstring(report.memory.working_image_bytes/1024U)+L" / "+std::to_wstring(report.memory.caller_input_bytes/1024U)+L"\r\n";
    text+=L"Combined conservative peak "+std::to_wstring(analysis.combined_peak_bytes/1024U)+L" KiB / 524288 KiB. Includes editor pixel snapshots and presentation reserve; excludes allocator, score-plan container overhead, OS and D3D memory.\r\n";
    return text;
}
std::wstring score_analysis_cues() {
    if(g_score_ui.show_contact) {
        std::wstring text=L"\r\nCONTACT: presentation thumbnails; labeled semantic frames ";
        for(const auto& sample:g_score_ui.analysis.strip) text+=std::to_wstring(sample.frame)+L" ";
        return text;
    }
    if(g_score_ui.show_comparison&&g_score_ui.comparison_a) return L"\r\nA/B: presentation thumbnails. Left A="+std::to_wstring(g_score_ui.comparison_a->frame)+L", right B="+std::to_wstring(g_score_ui.frame)+L". Exports use the exact current canonical frame.";
    return {};
}
void score_analysis_stop(MainWindow& owner) {
    auto& analysis=g_score_ui.analysis;
    if(analysis.timer_id) KillTimer(owner.hwnd_,analysis.timer_id);
    analysis.timer_id=0U; analysis.running=false;
}
void score_analysis_clear(MainWindow& owner) {
    score_analysis_stop(owner); g_score_ui.analysis={}; g_score_ui.show_contact=false;
}
void score_add_studio_payload(std::size_t& total,const std::size_t value) {
    if(value>kScoreStudioMemoryLimit-total) throw std::runtime_error("native temporal analysis exceeds its 512 MiB combined CPU pixel/analysis budget; reduce source size or history before analyzing");
    total+=value;
}
void score_count_session_pixels(std::size_t& total,const app::SessionModel& session) {
    const std::array<const core::ImageBuffer*,3U> buffers{session.full_source(),session.preview_source(),session.preview_result()};
    for(std::size_t index=0U;index<buffers.size();++index) {
        if(!buffers[index]) continue;
        bool counted=false; for(std::size_t previous=0U;previous<index;++previous) if(buffers[previous]==buffers[index]) counted=true;
        if(!counted) score_add_studio_payload(total,buffers[index]->bytes.size());
    }
}
void score_schedule_analysis(MainWindow& owner) {
    if(g_next_score_analysis_timer==std::numeric_limits<UINT_PTR>::max()) throw std::runtime_error("native analysis timer identity exhausted; reopen the application");
    auto& analysis=g_score_ui.analysis; const auto requested=++g_next_score_analysis_timer;
    const auto timer=SetTimer(owner.hwnd_,requested,10U,nullptr);
    if(!timer) throw std::runtime_error("could not schedule incremental native temporal analysis");
    analysis.timer_id=timer; analysis.running=true;
}
void score_analysis_start(MainWindow& owner) {
    if(!g_score_ui.cursor) throw std::runtime_error("open or preview an authored score before analyzing its motion");
    g_temporal_ui.playing=false; update_timer(owner);
    auto& analysis=g_score_ui.analysis;
    if(analysis.running) return;
    if(analysis.analyzer&&!analysis.analyzer->report().complete&&!analysis.failed&&analysis.cursor) {
        score_schedule_analysis(owner); score_update_inspector(owner); return;
    }
    const auto& score=g_score_ui.cursor->score();
    auto spec=g_score_ui.analysis_spec; spec.frame_begin=0U; spec.frame_end_exclusive=score.frame_count;
    core::TemporalAnalysisMemory memory;
    if(const auto error=core::estimate_temporal_analysis_memory(score.sources.front().width,score.sources.front().height,spec,memory)) throw std::runtime_error(*error);
    const auto replay=g_score_ui.cursor->memory_estimate(); std::size_t combined=0U;
    score_add_studio_payload(combined,replay.peak_bytes); score_add_studio_payload(combined,replay.peak_bytes);
    score_add_studio_payload(combined,memory.peak_bytes); score_add_studio_payload(combined,kScoreStudioPreviewReserve);
    score_add_studio_payload(combined,core::kMaximumScoreCursorPlanBytes*2U);
    score_count_session_pixels(combined,owner.session_);
    if(g_score_ui.saved_session) score_count_session_pixels(combined,*g_score_ui.saved_session);
    for(const auto& source:g_score_draft.sources()) score_add_studio_payload(combined,source.bytes.size());
    const auto* provenance_view=score_source_provenance();
    if(provenance_view) score_add_studio_payload(combined,provenance_view->encoded_bytes());
    if(g_score_ui.manual_origin) score_add_studio_payload(combined,research::manual_score_origin_payload_bytes(score,*g_score_ui.manual_origin));
    if(g_score_draft_origin&&g_score_draft.score()) score_add_studio_payload(combined,research::manual_score_origin_payload_bytes(*g_score_draft.score(),*g_score_draft_origin));
    if(g_score_draft.adopted_origin()) score_add_studio_payload(combined,core::serialize_canonical_score(*g_score_draft.adopted_origin()).size());
    if(g_score_draft_source_provenance&&provenance_view!=&*g_score_draft_source_provenance) score_add_studio_payload(combined,g_score_draft_source_provenance->encoded_bytes());
    score_add_studio_payload(combined,g_score_ui.cursor->sources().front().bytes.size()); // Renderer CPU upload copy.
    score_analysis_clear(owner);
    std::vector<core::ImageBuffer> sources(g_score_ui.cursor->sources().begin(),g_score_ui.cursor->sources().end());
    auto cursor=core::create_score_cursor(score,std::move(sources),owner.session_.registry());
    if(!cursor.ok()) throw std::runtime_error(cursor.error->path+": "+cursor.error->message);
    auto measured=core::create_temporal_analyzer(score.sources.front().width,score.sources.front().height,spec);
    if(!measured.ok()) throw std::runtime_error(*measured.error);
    analysis.cursor=std::move(cursor.cursor); analysis.analyzer=std::move(measured.analyzer);
    analysis.replay_peak_bytes=replay.peak_bytes; analysis.combined_peak_bytes=combined; analysis.strip.reserve(12U);
    score_schedule_analysis(owner); score_update_inspector(owner);
}
void score_analysis_step(MainWindow& owner) {
    auto& analysis=g_score_ui.analysis;
    if(!analysis.running||!analysis.cursor||!analysis.analyzer) return;
    try {
        const auto frame=static_cast<std::uint64_t>(analysis.analyzer->report().frames.size());
        auto rendered=analysis.cursor->seek(frame);
        if(!rendered.ok()) throw std::runtime_error(rendered.error->path+": "+rendered.error->message);
        if(const auto error=analysis.analyzer->observe(frame,*rendered.image)) throw std::runtime_error(*error);
        const auto count=std::min<std::uint64_t>(12U,analysis.cursor->score().frame_count);
        const auto next=static_cast<std::uint64_t>(analysis.strip.size());
        const auto target=count==1U?0U:next*(analysis.cursor->score().frame_count-1U)/(count-1U);
        const bool capture=next<count&&frame==target;
        if(capture) {
            analysis.strip.push_back({frame,score_thumbnail(*rendered.image,192U,128U),rendered.receipt->frame_identity});
            analysis.contact=score_contact_image();
        }
        if(analysis.analyzer->report().complete) { score_analysis_stop(owner); analysis.cursor.reset(); }
        if(capture&&g_score_ui.show_contact) score_upload(owner); else score_update_inspector(owner);
    } catch(...) { analysis.failed=true; score_analysis_stop(owner); analysis.cursor.reset(); throw; }
}
std::string score_analysis_json() {
    if(!g_score_ui.cursor||!g_score_ui.analysis.analyzer) throw std::runtime_error("analyze at least one score frame before saving measurements");
    auto report=core::serialize_temporal_analysis(g_score_ui.analysis.analyzer->report()); report.pop_back();
    const auto replay=g_score_ui.cursor->memory_estimate();
    const auto number=[](const auto value) { return std::to_string(value); };
    std::string text="{\"format\":\"faultmine-score-temporal-analysis\",\"version\":1,\"score_identity\":\""+std::string{g_score_ui.cursor->identity()}+"\",\"combined_peak_bytes\":"+number(g_score_ui.analysis.combined_peak_bytes);
    text+=",\"combined_limit_bytes\":"+number(kScoreStudioMemoryLimit)+",\"presentation_reserve_bytes\":"+number(kScoreStudioPreviewReserve)+",\"replay_cursor_count_at_admission\":2";
    text+=",\"replay_memory\":{\"source_bytes\":"+number(replay.source_bytes)+",\"retained_history_bytes\":"+number(replay.retained_history_bytes)+",\"private_field_bytes\":"+number(replay.private_field_bytes);
    text+=",\"working_bytes\":"+number(replay.working_bytes)+",\"peak_bytes\":"+number(replay.peak_bytes)+",\"strict_peak_limit\":";
    text+=replay.strict_peak_limit?"true}":"false}"; text+=",\"analysis\":"+report+"}\n";
    return text;
}
void save_score_analysis_ui(MainWindow& owner) {
    const auto report=score_analysis_json();
    std::array<wchar_t,32768U> filename{}; constexpr wchar_t default_name[]=L"temporal-analysis.json";
    std::copy_n(default_name,std::size(default_name),filename.data());
    OPENFILENAMEW dialog{}; dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=owner.hwnd_;
    dialog.lpstrTitle=L"Save exact temporal measurements without overwriting"; dialog.lpstrFilter=L"Temporal analysis JSON\0*.json\0\0"; dialog.lpstrDefExt=L"json";
    dialog.lpstrFile=filename.data(); dialog.nMaxFile=static_cast<DWORD>(filename.size()); dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetSaveFileNameW(&dialog)==FALSE) return;
    research::write_file(std::filesystem::path{filename.data()},report,research::WriteMode::create);
    score_status(owner,L"Saved score-bound measurements; unavailable history remains explicit.");
}
bool score_studio_command(MainWindow& owner,const UINT command) {
    if(command<kScoreAnalyze||command>=kScoreThresholdFirst+4U) return false;
    if(!g_score_ui.cursor) throw std::runtime_error("open or preview a score to use its temporal studio controls");
    if(command==kScoreAnalyze) { score_analysis_start(owner); return true; }
    if(command==kScoreAnalysisStop) { score_analysis_stop(owner); score_update_inspector(owner); return true; }
    if(command==kScoreAnalysisClear) { score_analysis_clear(owner); score_upload(owner); return true; }
    if(command==kScoreAnalysisSave) { save_score_analysis_ui(owner); return true; }
    if(command==kScorePinA) {
        const auto& result=*g_score_ui.rendered;
        g_score_ui.comparison_a=ScoreStripSample{g_score_ui.frame,score_thumbnail(*result.image,512U,384U),result.receipt->frame_identity};
        score_update_inspector(owner); score_status(owner,L"Pinned exact frame "+std::to_wstring(g_score_ui.frame)+L" as A; seek another frame and choose A/B."); return true;
    }
    if(command==kScoreCompare) {
        if(!g_score_ui.comparison_a) throw std::runtime_error("pin the current score frame as A, seek another frame, then choose A/B");
        g_score_ui.show_comparison=!g_score_ui.show_comparison; g_score_ui.show_contact=false; g_score_ui.show_source=false; score_upload(owner); return true;
    }
    if(command==kScoreContact) {
        if(!g_score_ui.analysis.contact) throw std::runtime_error("choose Analyze/resume to build a progressive contact strip first");
        g_score_ui.show_contact=!g_score_ui.show_contact; g_score_ui.show_comparison=false; g_score_ui.show_source=false; score_upload(owner); return true;
    }
    if(command>=kScoreLagFirst&&command<kScoreLagFirst+4U) {
        constexpr std::array<std::uint32_t,4U> lags{1U,2U,4U,8U};
        g_score_ui.analysis_spec.recurrence_lag=lags[command-kScoreLagFirst]; score_analysis_clear(owner); score_upload(owner); return true;
    }
    if(command>=kScoreThresholdFirst&&command<kScoreThresholdFirst+4U) {
        constexpr std::array<std::uint32_t,4U> thresholds{4U,8U,16U,32U};
        g_score_ui.analysis_spec.change_threshold=thresholds[command-kScoreThresholdFirst]; score_analysis_clear(owner); score_upload(owner); return true;
    }
    return false;
}
