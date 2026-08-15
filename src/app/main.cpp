#include "app/application.h"
#include "app/command_line.h"

#include <windows.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command_line, int show_command) {
    const std::wstring command = command_line ? command_line : L"";
    if (autoclicker::is_cli_request(command)) return autoclicker::run_cli(instance, command);
    autoclicker::Application application(instance);
    return application.run(show_command);
}
