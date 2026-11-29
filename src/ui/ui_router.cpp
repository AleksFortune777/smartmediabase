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

#include <iostream>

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
    AppContext ctx(db);
    ctx.setScreenBuilder(buildScreen);

    auto host = Container::Vertical({});
    Component attached_component = nullptr;

    auto sync_host = [&] {
        ctx.applyPending();
        Component current = ctx.hasScreen() ? ctx.top().component : nullptr;
        if (current != attached_component) {
            host->DetachAllChildren();
            if (current) {
                host->Add(current);
            }
            attached_component = current;
        }
    };

    ctx.push(ScreenEntry{ScreenId::MainMenu, nullptr, {}, 0});
    sync_host();

    auto screen = ScreenInteractive::Fullscreen();

    auto layout = Renderer(host, [&] {
        sync_host();
        if (ctx.quitRequested() || !ctx.hasScreen()) {
            screen.Exit();
            return text("Выход...");
        }

        Element header = hbox({
            filler(),
            text(" Smartmediabase ") | bold | color(Color::Cyan),
            filler(),
        }) | border;

        Element body = host->Render() | flex;

        Element status_el = ctx.statusMessage().empty()
            ? text(" Стрелки: выбор | Enter: открыть | Esc: назад/выход ") | dim
            : text(" " + ctx.statusMessage() + " ") |
              (ctx.isStatusError() ? color(Color::Red) : color(Color::Green));

        Element footer = hbox({status_el | flex}) | border;

        return vbox({header, body, footer});
    });

    auto root = CatchEvent(layout, [&](Event event) {
        if (event == Event::Escape) {
            if (ctx.depth() > 1) {
                ctx.pop();
                sync_host();
                return true;
            }
            ctx.requestQuit();
            screen.Exit();
            return true;
        }

        bool handled = layout->OnEvent(event);
        sync_host();
        if (ctx.quitRequested() || !ctx.hasScreen()) {
            screen.Exit();
        }
        return handled;
    });

    try {
        screen.Loop(root);
    } catch (const std::exception& e) {
        screen.Exit();
        std::cerr << "\nОшибка TUI: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}