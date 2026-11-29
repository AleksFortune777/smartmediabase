#include "ui/ui_help.h"
#include "ui/ui_state.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateHelpScreen(AppContext& ctx) {
    return ftxui::Renderer([&] {
        return ftxui::text("Справка по управлению (заглушка)") | ftxui::border;
    });
}