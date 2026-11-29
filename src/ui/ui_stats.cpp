#include "ui/ui_stats.h"
#include "ui/ui_state.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateStatsScreen(AppContext& ctx) {
    return ftxui::Renderer([&] {
        return ftxui::text("Экран статистики (заглушка)") | ftxui::border;
    });
}