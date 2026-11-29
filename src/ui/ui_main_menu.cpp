#include "ui/ui_main_menu.h"
#include "ui/ui_state.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateMainMenuScreen(AppContext& ctx) {
    return ftxui::Renderer([&] {
        return ftxui::vbox({
            ftxui::text("Главное меню (заглушка)") | ftxui::bold,
            ftxui::text("Записей в базе: " + std::to_string(ctx.db().getAllTitles().size())),
        }) | ftxui::border;
    });
}