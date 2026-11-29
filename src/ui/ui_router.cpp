#include "ui/ui_router.h"
#include "ui/ui_state.h"
#include "ui/ui_main_menu.h"
#include "ui/ui_database.h"
#include "ui/ui_card.h"
#include "ui/ui_forms.h"
#include "ui/ui_stats.h"
#include "ui/ui_terminal.h"
#include "ui/ui_help.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

using namespace ftxui;

namespace {

Component buildScreen(AppContext& ctx, ScreenEntry& entry) {
    switch (entry.id) {
        case ScreenId::MainMenu: return CreateMainMenuScreen(ctx);
        case ScreenId::Database: return CreateDatabaseScreen(ctx);
        case ScreenId::Card:     return CreateCardScreen(ctx, entry.card_id);
        case ScreenId::Form:     return CreateFormScreen(ctx, entry.form_config);
        case ScreenId::Stats:    return CreateStatsScreen(ctx);
        case ScreenId::Terminal: return CreateTerminalScreen(ctx);
        case ScreenId::Help:     return CreateHelpScreen(ctx);
    }
    return CreateMainMenuScreen(ctx);
}

} // namespace

int run_ui(Database& db) {
    auto screen = ScreenInteractive::Fullscreen();
    AppContext ctx(db);
    ctx.setScreenBuilder(buildScreen);

    ctx.push(ScreenEntry{ScreenId::MainMenu, nullptr, {}, 0});
    ctx.applyPending();

    auto root = Renderer([&] {
        ctx.applyPending();
        if (ctx.quitRequested() || !ctx.hasScreen()) {
            screen.Exit();
            return text("Выход...");
        }

        auto& top = ctx.top();
        Element body = top.component ? top.component->Render() : text("Пустой экран");

        Element header = hbox({
            text(" SmartMediaBase ") | bold,
            separator(),
            text(" Стек: " + std::to_string(ctx.depth()) + " ") | dim,
        }) | border;

        Element status_el = ctx.statusMessage().empty()
            ? text(" Esc: назад | Enter: выбрать ") | dim
            : text(" " + ctx.statusMessage() + " ") |
              (ctx.isStatusError() ? color(Color::Red) : color(Color::Green));

        Element footer = hbox({
            status_el | flex,
        }) | border;

        return vbox({
            header,
            body | flex,
            footer,
        });
    });

    auto with_events = CatchEvent(root, [&](Event event) {
        if (event == Event::Escape) {
            if (ctx.depth() > 1) {
                ctx.pop();
                screen.PostEvent(Event::Custom);
                return true;
            }
            ctx.requestQuit();
            screen.Exit();
            return true;
        }
        if (ctx.hasScreen() && ctx.top().component) {
            bool handled = ctx.top().component->OnEvent(event);
            ctx.applyPending();
            if (ctx.quitRequested() || !ctx.hasScreen()) {
                screen.Exit();
            }
            return handled;
        }
        return false;
    });

    screen.Loop(with_events);
    return 0;
}