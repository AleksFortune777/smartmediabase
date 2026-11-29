#include "ui/ui_database.h"
#include "ui/ui_state.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateDatabaseScreen(AppContext& ctx) {
    return ftxui::Renderer([&] {
        return ftxui::text("Экран базы записей (заглушка)") | ftxui::border;
    });
}