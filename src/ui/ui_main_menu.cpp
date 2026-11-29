#include "ui/ui_main_menu.h"
#include "ui/ui_state.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <memory>
#include <string>
#include <vector>

using namespace ftxui;

namespace {

struct MainMenuState {
    std::vector<std::string> labels = {
        "База записей",
        "Статистика",
        "CLI-терминал",
        "Справка",
        "Добавить базовые поля",
        "Выход"
    };
    int selected = 0;
};

void installBasicFields(AppContext& ctx) {
    try {
        ctx.db().createField(FieldDef{"rating", "int", 1.0, 10.0, {}});
        ctx.db().createField(FieldDef{
            "status",
            "enum",
            std::nullopt,
            std::nullopt,
            {"Смотрю", "Просмотрено", "Брошено", "В планах", "Новый сезон"}
        });
        ctx.db().createField(FieldDef{"year", "int", std::nullopt, std::nullopt, {}});
        ctx.db().createField(FieldDef{"note", "string", std::nullopt, std::nullopt, {}});
        ctx.setStatus("Базовые поля (rating, status, year, note) добавлены.", false);
    } catch (const std::exception& e) {
        ctx.setStatus(std::string("Ошибка: ") + e.what(), true);
    }
}

void activateSelection(AppContext& ctx, int selected) {
    switch (selected) {
        case 0:
            ctx.push(ScreenEntry{ScreenId::Database, nullptr, {}, 0});
            break;
        case 1:
            ctx.push(ScreenEntry{ScreenId::Stats, nullptr, {}, 0});
            break;
        case 2:
            ctx.push(ScreenEntry{ScreenId::Terminal, nullptr, {}, 0});
            break;
        case 3:
            ctx.push(ScreenEntry{ScreenId::Help, nullptr, {}, 0});
            break;
        case 4:
            installBasicFields(ctx);
            break;
        case 5:
            ctx.requestQuit();
            break;
        default:
            break;
    }
}

} // namespace

Component CreateMainMenuScreen(AppContext& ctx) {
    auto state = std::make_shared<MainMenuState>();
    auto menu = Menu(&state->labels, &state->selected);

    auto with_keys = CatchEvent(menu, [&ctx, state](Event event) {
        if (event == Event::Return) {
            activateSelection(ctx, state->selected);
            return true;
        }
        if (event == Event::Character('1')) {
            ctx.push(ScreenEntry{ScreenId::Database, nullptr, {}, 0});
            return true;
        }
        if (event == Event::Character('s') || event == Event::Character('S')) {
            ctx.push(ScreenEntry{ScreenId::Stats, nullptr, {}, 0});
            return true;
        }
        if (event == Event::Character('t') || event == Event::Character('T')) {
            ctx.push(ScreenEntry{ScreenId::Terminal, nullptr, {}, 0});
            return true;
        }
        if (event == Event::Character('h') || event == Event::Character('H')) {
            ctx.push(ScreenEntry{ScreenId::Help, nullptr, {}, 0});
            return true;
        }
        if (event == Event::Character('q') || event == Event::Character('Q')) {
            ctx.requestQuit();
            return true;
        }
        return false;
    });

    return Renderer(with_keys, [&ctx, with_keys] {
        std::string titles_count = "?";
        std::string fields_count = "?";
        try {
            titles_count = std::to_string(ctx.db().getAllTitles().size());
            fields_count = std::to_string(ctx.db().getAllFields().size());
        } catch (...) {
        }

        Element left = vbox({
            text(" ГЛАВНОЕ МЕНЮ ") | bold | color(Color::Cyan),
            separator(),
            with_keys->Render() | flex,
        }) | border | flex;

        Element right = vbox({
            text(" СВОДКА ") | bold | color(Color::Yellow),
            separator(),
            text("Записей: " + titles_count),
            text("Полей в реестре: " + fields_count),
            separator(),
            text("[Enter] — открыть") | dim,
            text("[1/S/T/H/Q] — быстрый переход") | dim,
        }) | border | size(WIDTH, GREATER_THAN, 28);

        return hbox({left, right});
    });
}