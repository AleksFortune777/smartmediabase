#include "ui/ui_help.h"
#include "ui/ui_state.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace ftxui;

namespace {

struct HelpLine {
    std::string text;
    bool is_section = false;
    bool is_dim = false;
};

struct HelpScreenState {
    std::vector<HelpLine> lines;
    std::vector<std::string> entries;
    int selected = 0;
};

std::vector<HelpLine> buildHelpLines() {
    return {
        HelpLine{"НАВИГАЦИЯ ПО ПРИЛОЖЕНИЮ", true, false},
        HelpLine{"  Esc               — вернуться на предыдущий экран", false, false},
        HelpLine{"  1 / S / T / H / Q — быстрые клавиши в главном меню", false, false},
        HelpLine{"", false, true},

        HelpLine{"БАЗА ЗАПИСЕЙ (ДЕРЕВО)", true, false},
        HelpLine{"  N                 — открыть форму создания новой записи", false, false},
        HelpLine{"  /                 — перейти в строку поиска по названию", false, false},
        HelpLine{"  ↑ / ↓             — перемещение по дереву записей", false, false},
        HelpLine{"  ← / → / Space     — свернуть или развернуть ветку с потомками", false, false},
        HelpLine{"  Enter             — открыть карточку выбранной записи", false, false},
        HelpLine{"", false, true},

        HelpLine{"КАРТОЧКА ЗАПИСИ", true, false},
        HelpLine{"  ↑ / ↓             — выбор строки в активной таблице", false, false},
        HelpLine{"  Tab / ← / →       — переключение между Параметрами и Связанным", false, false},
        HelpLine{"  E или Enter        — редактировать выбранный параметр на месте", false, false},
        HelpLine{"  Enter (на связи)  — открыть карточку родителя или потомка", false, false},
        HelpLine{"  D                 — удалить запись (с подтверждением Y/N)", false, false},
        HelpLine{"", false, true},

        HelpLine{"СТАТИСТИКА И АНАЛИТИКА", true, false},
        HelpLine{"  1 / 2 / 3 или ←/→ — выбор режима: Общая, Анализ, Распределение", false, false},
        HelpLine{"  Tab               — переключение между Полем, Условиями и Статистикой", false, false},
        HelpLine{"  A / O / X         — добавить (И / ИЛИ) или удалить условие", false, false},
        HelpLine{"", false, true},

        HelpLine{"CLI-ТЕРМИНАЛ", true, false},
        HelpLine{"  Enter             — выполнить команду", false, false},
        HelpLine{"  ↑ / ↓             — история введённых команд", false, false},
        HelpLine{"  PgUp / PgDn       — прокрутка вывода терминала", false, false},
        HelpLine{"  Ctrl+L / clear    — очистить историю вывода", false, false},
        HelpLine{"  help / basic-field-set / show — команды движка CLI", false, true},
    };
}

} // namespace

Component CreateHelpScreen(AppContext& /*ctx*/) {
    auto state = std::make_shared<HelpScreenState>();
    state->lines = buildHelpLines();
    state->entries.reserve(state->lines.size());
    for (const auto& l : state->lines) {
        state->entries.push_back(l.text.empty() ? " " : l.text);
    }

    MenuOption opt;
    opt.on_enter = [] {};
    auto menu = Menu(&state->entries, &state->selected, opt);
    menu->TakeFocus();

    auto wrapped = CatchEvent(menu, [state, menu](Event event) {
        const int last = std::max(0, static_cast<int>(state->entries.size()) - 1);
        if (event == Event::PageDown) {
            state->selected = std::clamp(state->selected + 8, 0, last);
            return true;
        }
        if (event == Event::PageUp) {
            state->selected = std::clamp(state->selected - 8, 0, last);
            return true;
        }
        if (event == Event::Home) {
            state->selected = 0;
            return true;
        }
        if (event == Event::End) {
            state->selected = last;
            return true;
        }
        return menu->OnEvent(event);
    });

    return Renderer(wrapped, [state, menu] {
        return vbox({
            text(" СПРАВКА ") | bold | color(Color::Yellow),
            separator(),
            menu->Render() | vscroll_indicator | frame | flex,
            separator(),
            text(" [↑/↓/PgUp/PgDn/Home/End] прокрутка | [Esc] назад ") | dim,
        }) | border;
    });
}