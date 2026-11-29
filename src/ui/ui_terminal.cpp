#include "ui/ui_terminal.h"
#include "ui/ui_state.h"
#include "cli/cli_commands.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace ftxui;

namespace {

struct LogEntry {
    std::string command;
    std::string output;
    bool is_error = false;
};

struct TerminalState {
    std::string input;
    std::vector<LogEntry> history;
    std::vector<std::string> cmd_history;
    int cmd_history_pos = -1; // -1 означает свежий ввод
    int scroll_offset = 0;  // смещение от конца лога (0 = самый низ)
    int focus_part = 0;     // 0 = поле ввода, 1 = область вывода
};

std::string trimCopy(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool looksLikeError(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    return text.rfind("Ошибка", 0) == 0 ||
           text.rfind("Неизвестная команда", 0) == 0;
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

void runCommand(AppContext& ctx, const std::shared_ptr<TerminalState>& st) {
    const std::string cmd = trimCopy(st->input);
    st->input.clear();
    st->cmd_history_pos = -1;

    if (cmd.empty()) {
        return;
    }

    st->cmd_history.push_back(cmd);

    if (cmd == "clear" || cmd == "cls") {
        st->history.clear();
        st->scroll_offset = 0;
        ctx.setStatus("История терминала очищена.", false);
        return;
    }

    if (cmd == "exit" || cmd == "quit") {
        ctx.pop();
        return;
    }

    std::string result;
    bool is_err = false;
    try {
        result = execute_cli_command(ctx.db(), cmd);
        is_err = looksLikeError(result);
    } catch (const std::exception& e) {
        result = std::string("Ошибка: ") + e.what();
        is_err = true;
    }

    st->history.push_back(LogEntry{cmd, std::move(result), is_err});
    st->scroll_offset = 0;
    ctx.setStatus(is_err ? "Команда завершилась с ошибкой." : "Команда выполнена.", is_err);
}

} // namespace

Component CreateTerminalScreen(AppContext& ctx) {
    auto state = std::make_shared<TerminalState>();

    InputOption input_opt;
    input_opt.on_enter = [&ctx, state] {
        runCommand(ctx, state);
    };

    auto input_comp = Input(&state->input, "Введите команду (например: help, basic-field-set, show)...", input_opt);

    auto container = Container::Vertical({
        input_comp,
    });

    auto wrapped = CatchEvent(container, [&ctx, state](Event event) {
        // Навигация по истории введённых команд стрелками вверх/вниз в поле ввода
        if (event == Event::ArrowUp) {
            if (!state->cmd_history.empty()) {
                if (state->cmd_history_pos == -1) {
                    state->cmd_history_pos = static_cast<int>(state->cmd_history.size()) - 1;
                } else if (state->cmd_history_pos > 0) {
                    --state->cmd_history_pos;
                }
                state->input = state->cmd_history[static_cast<size_t>(state->cmd_history_pos)];
                return true;
            }
        }

        if (event == Event::ArrowDown) {
            if (!state->cmd_history.empty() && state->cmd_history_pos != -1) {
                if (state->cmd_history_pos + 1 < static_cast<int>(state->cmd_history.size())) {
                    ++state->cmd_history_pos;
                    state->input = state->cmd_history[static_cast<size_t>(state->cmd_history_pos)];
                } else {
                    state->cmd_history_pos = -1;
                    state->input.clear();
                }
                return true;
            }
        }

        // Прокрутка лога вывода
        if (event == Event::PageUp) {
            state->scroll_offset += 8;
            return true;
        }
        if (event == Event::PageDown) {
            state->scroll_offset = std::max(0, state->scroll_offset - 8);
            return true;
        }

        // Быстрая очистка по Ctrl+L
        if (event == Event::Character('\x0c')) {
            state->history.clear();
            state->scroll_offset = 0;
            ctx.setStatus("История терминала очищена.", false);
            return true;
        }

        return false;
    });

    return Renderer(wrapped, [&ctx, state, input_comp] {
        // Собираем все строки вывода для удобной прокрутки
        struct StyledLine {
            std::string text;
            bool is_cmd = false;
            bool is_error = false;
        };
        std::vector<StyledLine> all_lines;

        for (const auto& entry : state->history) {
            all_lines.push_back(StyledLine{"> " + entry.command, true, false});
            if (!entry.output.empty()) {
                for (const auto& ln : splitLines(entry.output)) {
                    all_lines.push_back(StyledLine{ln, false, entry.is_error});
                }
            }
        }

        const int total_lines = static_cast<int>(all_lines.size());
        const int max_offset = std::max(0, total_lines - 1);
        state->scroll_offset = std::clamp(state->scroll_offset, 0, max_offset);

        // Показываем срез с учётом scroll_offset (при 0 — видим самый конец)
        const int visible_window = 28;
        const int end_idx = std::max(0, total_lines - state->scroll_offset);
        const int start_idx = std::max(0, end_idx - visible_window);

        std::vector<Element> rendered_lines;
        if (all_lines.empty()) {
            rendered_lines.push_back(
                text("Введите 'help' для списка команд, 'basic-field-set' для базовых полей или 'clear' для очистки.") | dim
            );
        } else {
            for (int i = start_idx; i < end_idx; ++i) {
                const auto& item = all_lines[static_cast<size_t>(i)];
                if (item.is_cmd) {
                    rendered_lines.push_back(text(item.text) | bold | color(Color::Cyan));
                } else if (item.is_error) {
                    rendered_lines.push_back(text(item.text) | color(Color::Red));
                } else {
                    rendered_lines.push_back(text(item.text));
                }
            }
        }

        Element output_box = vbox(std::move(rendered_lines)) | vscroll_indicator | frame | flex;

        Element input_box = hbox({
            text(" cli> ") | bold | color(Color::Green),
            input_comp->Render() | flex,
        }) | border;

        Element hints = text(
            " [Enter] выполнить | [↑/↓] история команд | [PgUp/PgDn] прокрутка | [Ctrl+L] очистить | [Esc] назад "
        ) | dim;

        return vbox({
            text(" CLI-ТЕРМИНАЛ ") | bold | color(Color::Yellow),
            separator(),
            output_box | border | flex,
            input_box,
            hints,
        }) | border;
    });
}