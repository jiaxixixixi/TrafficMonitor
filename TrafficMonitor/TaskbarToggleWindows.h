#pragma once
#include "TaskbarToggle.h"
#include <string>

namespace taskbar {
Result ToggleWindows();
bool ReadWindowsState(State& state);
std::wstring DescribeError(Result result);
}  // namespace taskbar
