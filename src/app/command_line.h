#pragma once

#include <windows.h>

#include <string>

namespace autoclicker {

bool is_cli_request(const std::wstring& command_line);
int run_cli(HINSTANCE instance, const std::wstring& command_line);

} // namespace autoclicker
