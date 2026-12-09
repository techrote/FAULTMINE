// Native self-test evidence only. The OS captures the actual shown window;
// no canonical image or control is composited into a simulated screenshot.
namespace {
bool capture_temporal_native_window(MainWindow& owner,const char* stage,std::ostream& report) {
    struct CaptureSurface {
        HDC dc{};
        HBITMAP bitmap{};
        HGDIOBJ previous{};
        ~CaptureSurface() {
            if(dc&&previous&&previous!=HGDI_ERROR) SelectObject(dc,previous);
            if(bitmap) DeleteObject(bitmap);
            if(dc) DeleteDC(dc);
        }
    };
    try {
        RECT work{};
        if(!SystemParametersInfoW(SPI_GETWORKAREA,0U,&work,0U)) throw std::runtime_error("native desktop work area is unavailable");
        const auto work_width=work.right-work.left,work_height=work.bottom-work.top;
        if(work_width<640L||work_height<480L) throw std::runtime_error("native desktop is too small for an honest control capture");
        const auto width=std::min<LONG>(1280L,work_width-32L),height=std::min<LONG>(900L,work_height-32L);
        if(!SetWindowPos(owner.hwnd_,HWND_TOP,work.left+16L,work.top+16L,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW)) throw std::runtime_error("could not show the actual native test window");
        ShowWindow(owner.hwnd_,SW_SHOWNOACTIVATE);
        SendMessageW(owner.hwnd_,kRenderMessage,0U,0U);
        UpdateWindow(owner.hwnd_);
        if(const auto error=owner.renderer_.draw(owner.session_.view_state())) throw std::runtime_error(*error);
        GdiFlush();
        RECT rectangle{};
        if(!IsWindowVisible(owner.hwnd_)||!GetWindowRect(owner.hwnd_,&rectangle)) throw std::runtime_error("native test window is not visible");
        const auto actual_width=rectangle.right-rectangle.left,actual_height=rectangle.bottom-rectangle.top;
        if(actual_width<=0L||actual_height<=0L||actual_width>1280L||actual_height>900L) throw std::runtime_error("native capture exceeds its fixed 1280x900 surface bound");
        const auto pixel_bytes=static_cast<std::size_t>(actual_width)*static_cast<std::size_t>(actual_height)*4U;
        const auto peak_payload=pixel_bytes*3U+122U; // DIB, RGBA conversion, exact BMP.
        constexpr std::size_t capture_limit=16U*1024U*1024U;
        if(peak_payload>capture_limit) throw std::runtime_error("native capture exceeds its 16 MiB pixel-buffer bound");
        if(g_score_ui.analysis.analyzer&&g_score_ui.analysis.combined_peak_bytes>kScoreStudioMemoryLimit-peak_payload) throw std::runtime_error("capture would exceed combined studio admission");
        CaptureSurface capture; capture.dc=CreateCompatibleDC(nullptr);
        if(!capture.dc) throw std::runtime_error("native capture device context is unavailable");
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=actual_width; info.bmiHeader.biHeight=-actual_height;
        info.bmiHeader.biPlanes=1U; info.bmiHeader.biBitCount=32U; info.bmiHeader.biCompression=BI_RGB;
        void* pixels=nullptr;
        capture.bitmap=CreateDIBSection(capture.dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0U);
        if(!capture.bitmap||!pixels) throw std::runtime_error("native capture DIB allocation failed");
        capture.previous=SelectObject(capture.dc,capture.bitmap);
        if(!capture.previous||capture.previous==HGDI_ERROR) throw std::runtime_error("native capture DIB selection failed");
        std::fill_n(static_cast<std::uint8_t*>(pixels),pixel_bytes,std::uint8_t{0U});
        constexpr UINT render_full_content=0x00000002U;
        if(!PrintWindow(owner.hwnd_,capture.dc,render_full_content)) throw std::runtime_error("PrintWindow could not capture the actual native window");
        GdiFlush();
        auto made=core::make_rgba8_image(static_cast<std::uint32_t>(actual_width),static_cast<std::uint32_t>(actual_height));
        if(!made.ok()) throw std::runtime_error(made.error->message);
        const auto* captured=static_cast<const std::uint8_t*>(pixels);
        bool varied=false;
        for(std::size_t offset=0U;offset<pixel_bytes;offset+=4U) {
            made.image->bytes[offset]=captured[offset+2U];
            made.image->bytes[offset+1U]=captured[offset+1U];
            made.image->bytes[offset+2U]=captured[offset];
            made.image->bytes[offset+3U]=255U;
            if(offset!=0U&&(captured[offset]!=captured[0U]||captured[offset+1U]!=captured[1U]||captured[offset+2U]!=captured[2U])) varied=true;
        }
        if(!varied) throw std::runtime_error("native capture returned a uniform surface; no screenshot is claimed");
#if defined(_DEBUG)
        constexpr std::string_view configuration="Debug";
#else
        constexpr std::string_view configuration="Release";
#endif
        const auto path=std::filesystem::path{"artifacts"}/("temporal-native-"+std::string{configuration}+"-"+stage+".bmp");
        research::write_file(path,research::encode_bmp(*made.image),research::WriteMode::create);
        report<<"CAPTURE PASS: "<<research::path_utf8(path)<<" | actual Win32 PrintWindow | "
              <<actual_width<<"x"<<actual_height<<" | pixel working bound "<<peak_payload
              <<" bytes | window/control evidence; D3D artwork presence requires image inspection; never canonical pixel qualification\n";
        return true;
    } catch(const std::exception& error) {
        report<<"CAPTURE UNAVAILABLE: "<<stage<<" | "<<error.what()<<'\n';
        return false;
    }
}

bool capture_temporal_native_gpu(MainWindow& owner,const char* stage,std::ostream& report) {
    try {
        const auto width=owner.renderer_.width(),height=owner.renderer_.height();
        if(width>1280U||height>900U) throw std::runtime_error("GPU evidence exceeds its 1280x900 surface bound");
        const auto pixel_bytes=static_cast<std::size_t>(width)*static_cast<std::size_t>(height)*4U;
        // One staging surface, one CPU readback and one BMP; no other capture
        // remains alive when this separate helper is called.
        const auto peak_payload=pixel_bytes*3U+122U;
        constexpr std::size_t capture_limit=16U*1024U*1024U;
        if(peak_payload>capture_limit) throw std::runtime_error("GPU evidence exceeds its 16 MiB pixel-payload bound");
        if(g_score_ui.analysis.analyzer&&g_score_ui.analysis.combined_peak_bytes>kScoreStudioMemoryLimit-peak_payload) {
            throw std::runtime_error("GPU evidence would exceed combined studio admission");
        }
        core::ImageBuffer captured;
        if(const auto error=owner.renderer_.capture_presentation(owner.session_.view_state(),captured)) throw std::runtime_error(*error);
        const auto geometry=owner.renderer_.presentation_geometry();
        if(!geometry.image_present) throw std::runtime_error("GPU presentation did not draw an uploaded image");
        bool varied=false;
        constexpr std::size_t first=0U;
        for(std::uint32_t row=0U;row<geometry.viewport_height&&!varied;++row) {
            for(std::uint32_t column=0U;column<geometry.viewport_width;++column) {
                const auto at=static_cast<std::size_t>(row)*static_cast<std::size_t>(captured.row_stride)+static_cast<std::size_t>(column)*4U;
                if(captured.bytes[at]!=captured.bytes[first]||captured.bytes[at+1U]!=captured.bytes[first+1U]||captured.bytes[at+2U]!=captured.bytes[first+2U]) {
                    varied=true; break;
                }
            }
        }
        if(!varied) throw std::runtime_error("GPU viewport readback is uniform; no artwork capture is claimed");
#if defined(_DEBUG)
        constexpr std::string_view configuration="Debug";
#else
        constexpr std::string_view configuration="Release";
#endif
        const auto path=std::filesystem::path{"artifacts"}/("temporal-native-"+std::string{configuration}+"-"+stage+"-gpu.bmp");
        research::write_file(path,research::encode_bmp(captured),research::WriteMode::create);
        report<<"GPU CAPTURE PASS: "<<research::path_utf8(path)<<" | actual GPU backbuffer before Present | "
              <<width<<"x"<<height<<" | viewport "<<geometry.viewport_width<<"x"<<geometry.viewport_height
              <<" | pixel payload bound "<<peak_payload
              <<" bytes | separate D3D presentation; no Win32 controls; never canonical pixel qualification\n";
        return true;
    } catch(const std::exception& error) {
        report<<"GPU CAPTURE UNAVAILABLE: "<<stage<<" | "<<error.what()<<'\n';
        return false;
    }
}
} // namespace
