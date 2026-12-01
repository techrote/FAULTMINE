#pragma once
#include <windows.h>
namespace faultmine::platform::win32 {
[[nodiscard]] bool research_score_active() noexcept;
// Runs before the specimen-tray subclass, preserving score frame authority.
[[nodiscard]] bool intercept_score_message(HWND window,UINT message,WPARAM w_param,LPARAM l_param,LRESULT& result);
}
