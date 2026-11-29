#include "ui/ui_terminal.h"
#include "ui/ui_state.h"
#include "cli/cli_commands.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateTerminalScreen(AppContext& ctx) {
    return ftxui::Renderer([&] {
        return ftxui::text("CLI-терминал внутри TUI (заглушка)") | ftxui::border;
    });
}