#pragma once

#include <windows.h>

namespace faultmine::platform::win32 {

int run_application(HINSTANCE instance, int show_command, bool smoke_test);
int run_score_ui_self_test(HINSTANCE instance);
int run_campaign_ui_self_test(HINSTANCE instance);

}  // namespace faultmine::platform::win32
