#include "ui/ui_card.h"
#include "ui/ui_state.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateCardScreen(AppContext& ctx, int title_id) {
    return ftxui::Renderer([=] {
        return ftxui::text("Карточка записи #" + std::to_string(title_id) + " (заглушка)") | ftxui::border;
    });
}