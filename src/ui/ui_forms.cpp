#include "ui/ui_forms.h"
#include "ui/ui_state.h"
#include <ftxui/dom/elements.hpp>

ftxui::Component CreateFormScreen(AppContext& ctx, const FormConfig& config) {
    return ftxui::Renderer([=] {
        std::string mode = config.is_edit ? ("Редактирование #" + std::to_string(config.target_id)) : "Создание записи";
        return ftxui::text("Форма: " + mode + " (заглушка)") | ftxui::border;
    });
}