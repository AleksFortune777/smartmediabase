#include "ui/ui_card.h"
#include "ui/ui_state.h"
#include "core/Models.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace ftxui;

namespace {

struct ParamRow {
    std::string name;
    std::string type = "string";
    std::optional<double> min_val;
    std::optional<double> max_val;
    std::vector<std::string> enum_options;
    bool has_value = false;
    std::string raw_value;
    std::string label;
};

struct RelatedRow {
    int id = 0;
    std::string label;
};

struct CardScreenState {
    int title_id = 0;
    bool loaded = false;
    std::string load_error;

    Title current;
    std::optional<Title> parent;
    std::vector<Title> children;
    std::vector<FieldDef> registered_fields;

    std::vector<ParamRow> param_rows;
    std::vector<std::string> param_labels;
    int selected_param = 0;

    std::vector<RelatedRow> related_rows;
    std::vector<std::string> related_labels;
    int selected_related = 0;

    // 0 = таблица параметров, 1 = таблица связанного
    int active_pane = 0;

    bool editing_inline = false;
    std::string inline_text;
    std::vector<std::string> inline_choices;
    int inline_choice_idx = 0;
    std::string inline_error;

    bool confirm_delete = false;
};

std::string trimCopy(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string formatDoubleClean(double v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

std::string formatJsonScalar(const nlohmann::json& val) {
    if (val.is_string()) {
        return val.get<std::string>();
    }
    if (val.is_number_integer()) {
        return std::to_string(val.get<int>());
    }
    if (val.is_number()) {
        return formatDoubleClean(val.get<double>());
    }
    if (val.is_boolean()) {
        return val.get<bool>() ? "Да" : "Нет";
    }
    if (val.is_null()) {
        return "(пусто)";
    }
    return val.dump();
}

bool parseStrictInt(const std::string& s, int& out) {
    const std::string t = trimCopy(s);
    if (t.empty()) {
        return false;
    }
    try {
        size_t pos = 0;
        const int val = std::stoi(t, &pos);
        if (pos != t.size()) {
            return false;
        }
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseStrictDouble(const std::string& s, double& out) {
    std::string t = trimCopy(s);
    if (t.empty()) {
        return false;
    }
    std::replace(t.begin(), t.end(), ',', '.');
    try {
        size_t pos = 0;
        const double val = std::stod(t, &pos);
        if (pos != t.size()) {
            return false;
        }
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

std::string formatParamLabel(const ParamRow& r) {
    const std::string shown = r.has_value ? r.raw_value : "—";
    return r.name + " (" + r.type + "): " + shown;
}

void reloadCardData(AppContext& ctx, const std::shared_ptr<CardScreenState>& st) {
    const std::string prev_param_name =
        (!st->param_rows.empty() && st->selected_param >= 0 &&
         st->selected_param < static_cast<int>(st->param_rows.size()))
            ? st->param_rows[static_cast<size_t>(st->selected_param)].name
            : "";

    const int prev_related_id =
        (!st->related_rows.empty() && st->selected_related >= 0 &&
         st->selected_related < static_cast<int>(st->related_rows.size()))
            ? st->related_rows[static_cast<size_t>(st->selected_related)].id
            : 0;

    st->loaded = false;
    st->load_error.clear();
    st->parent = std::nullopt;
    st->children.clear();
    st->registered_fields.clear();
    st->param_rows.clear();
    st->param_labels.clear();
    st->selected_param = 0;
    st->related_rows.clear();
    st->related_labels.clear();
    st->selected_related = 0;

    try {
        st->current = ctx.db().getTitleById(st->title_id);
        st->registered_fields = ctx.db().getAllFields();

        auto all_titles = ctx.db().getAllTitles();
        for (const auto& t : all_titles) {
            if (st->current.parent_id && t.id == *st->current.parent_id) {
                st->parent = t;
            }
            if (t.parent_id && *t.parent_id == st->current.id) {
                st->children.push_back(t);
            }
        }

        std::set<std::string> added;

        for (const auto& fd : st->registered_fields) {
            added.insert(fd.name);
            ParamRow row;
            row.name = fd.name;
            row.type = fd.type;
            row.min_val = fd.min;
            row.max_val = fd.max;
            row.enum_options = fd.options;

            if (st->current.extra.is_object() && st->current.extra.contains(fd.name) &&
                !st->current.extra[fd.name].is_null()) {
                row.has_value = true;
                row.raw_value = formatJsonScalar(st->current.extra[fd.name]);
            }
            row.label = formatParamLabel(row);
            st->param_rows.push_back(row);
            st->param_labels.push_back(row.label);
        }

        if (st->current.extra.is_object()) {
            for (auto it = st->current.extra.begin(); it != st->current.extra.end(); ++it) {
                if (added.count(it.key())) {
                    continue;
                }
                ParamRow row;
                row.name = it.key();
                if (it.value().is_number_integer()) {
                    row.type = "int";
                } else if (it.value().is_number()) {
                    row.type = "double";
                } else {
                    row.type = "string";
                }
                row.has_value = !it.value().is_null();
                row.raw_value = formatJsonScalar(it.value());
                row.label = formatParamLabel(row);
                st->param_rows.push_back(row);
                st->param_labels.push_back(row.label);
            }
        }

        if (st->parent) {
            std::string lbl = "Родитель: [" + std::to_string(st->parent->id) + "] " + st->parent->title;
            st->related_rows.push_back(RelatedRow{st->parent->id, lbl});
            st->related_labels.push_back(lbl);
        }

        for (const auto& ch : st->children) {
            std::string lbl = "Потомок:  [" + std::to_string(ch.id) + "] " + ch.title;
            if (auto y = ch.getInt("year")) {
                lbl += " (" + std::to_string(*y) + ")";
            }
            st->related_rows.push_back(RelatedRow{ch.id, lbl});
            st->related_labels.push_back(lbl);
        }

        if (!prev_param_name.empty() && !st->param_rows.empty()) {
            for (size_t i = 0; i < st->param_rows.size(); ++i) {
                if (st->param_rows[i].name == prev_param_name) {
                    st->selected_param = static_cast<int>(i);
                    break;
                }
            }
        }

        if (prev_related_id != 0 && !st->related_rows.empty()) {
            for (size_t i = 0; i < st->related_rows.size(); ++i) {
                if (st->related_rows[i].id == prev_related_id) {
                    st->selected_related = static_cast<int>(i);
                    break;
                }
            }
        }

        if (st->related_rows.empty()) {
            st->active_pane = 0;
        }

        st->loaded = true;
    } catch (const std::exception& e) {
        st->load_error = e.what();
    }
}

void beginInlineEdit(const std::shared_ptr<CardScreenState>& st) {
    if (!st->loaded || st->param_rows.empty() || st->selected_param < 0 ||
        st->selected_param >= static_cast<int>(st->param_rows.size())) {
        return;
    }

    const auto& row = st->param_rows[static_cast<size_t>(st->selected_param)];
    st->active_pane = 0;
    st->inline_error.clear();
    st->editing_inline = true;

    if (row.type == "enum") {
        st->inline_choices.clear();
        st->inline_choices.push_back("(не задано)");
        for (const auto& opt : row.enum_options) {
            st->inline_choices.push_back(opt);
        }
        st->inline_choice_idx = 0;
        if (row.has_value) {
            for (size_t i = 1; i < st->inline_choices.size(); ++i) {
                if (st->inline_choices[i] == row.raw_value) {
                    st->inline_choice_idx = static_cast<int>(i);
                    break;
                }
            }
        }
    } else {
        st->inline_text = row.has_value ? row.raw_value : "";
    }
}

bool commitInlineEdit(AppContext& ctx, const std::shared_ptr<CardScreenState>& st) {
    if (!st->editing_inline || st->param_rows.empty() || st->selected_param < 0 ||
        st->selected_param >= static_cast<int>(st->param_rows.size())) {
        return false;
    }

    const auto& row = st->param_rows[static_cast<size_t>(st->selected_param)];
    st->inline_error.clear();

    try {
        Title updated = ctx.db().getTitleById(st->title_id);
        if (!updated.extra.is_object()) {
            updated.extra = nlohmann::json::object();
        }

        if (row.type == "enum") {
            if (st->inline_choice_idx > 0 &&
                st->inline_choice_idx < static_cast<int>(st->inline_choices.size())) {
                updated.extra[row.name] = st->inline_choices[static_cast<size_t>(st->inline_choice_idx)];
            } else {
                updated.extra.erase(row.name);
            }
        } else {
            const std::string raw = trimCopy(st->inline_text);
            if (raw.empty()) {
                updated.extra.erase(row.name);
            } else if (row.type == "int") {
                int val = 0;
                if (!parseStrictInt(raw, val)) {
                    st->inline_error = "Ожидается целое число.";
                    return false;
                }
                if (row.min_val && val < static_cast<int>(*row.min_val)) {
                    st->inline_error = "Значение должно быть >= " + std::to_string(static_cast<int>(*row.min_val));
                    return false;
                }
                if (row.max_val && val > static_cast<int>(*row.max_val)) {
                    st->inline_error = "Значение должно быть <= " + std::to_string(static_cast<int>(*row.max_val));
                    return false;
                }
                updated.extra[row.name] = val;
            } else if (row.type == "double") {
                double val = 0.0;
                if (!parseStrictDouble(raw, val)) {
                    st->inline_error = "Ожидается число.";
                    return false;
                }
                if (row.min_val && val < *row.min_val) {
                    st->inline_error = "Значение должно быть >= " + formatDoubleClean(*row.min_val);
                    return false;
                }
                if (row.max_val && val > *row.max_val) {
                    st->inline_error = "Значение должно быть <= " + formatDoubleClean(*row.max_val);
                    return false;
                }
                updated.extra[row.name] = val;
            } else {
                updated.extra[row.name] = raw;
            }
        }

        ctx.db().updateTitle(updated);
        st->editing_inline = false;
        st->inline_error.clear();
        ctx.setStatus("Поле '" + row.name + "' обновлено.", false);
        reloadCardData(ctx, st);
        return true;
    } catch (const std::exception& e) {
        st->inline_error = e.what();
        return false;
    }
}

void performDelete(AppContext& ctx, const std::shared_ptr<CardScreenState>& st) {
    try {
        const std::string deleted_name = st->current.title;
        ctx.db().deleteTitle(st->title_id);
        ctx.setStatus("Запись '" + deleted_name + "' удалена.", false);
        ctx.pop();
    } catch (const std::exception& e) {
        st->confirm_delete = false;
        ctx.setStatus(std::string("Ошибка удаления: ") + e.what(), true);
    }
}

void switchPane(const std::shared_ptr<CardScreenState>& st, int target_pane,
                const Component& params_menu, const Component& related_menu) {
    if (target_pane == 1 && st->related_rows.empty()) {
        st->active_pane = 0;
        if (!st->param_rows.empty()) {
            params_menu->TakeFocus();
        }
        return;
    }
    if (target_pane == 0 && st->param_rows.empty()) {
        if (!st->related_rows.empty()) {
            st->active_pane = 1;
            related_menu->TakeFocus();
        }
        return;
    }
    st->active_pane = target_pane;
    if (target_pane == 0) {
        params_menu->TakeFocus();
    } else {
        related_menu->TakeFocus();
    }
}

} // namespace

Component CreateCardScreen(AppContext& ctx, int title_id) {
    auto state = std::make_shared<CardScreenState>();
    state->title_id = title_id;
    reloadCardData(ctx, state);

    InputOption inline_opt;
    inline_opt.on_enter = [&ctx, state] {
        commitInlineEdit(ctx, state);
    };
    auto inline_input = Input(&state->inline_text, "новое значение...", inline_opt);
    auto params_menu = Menu(&state->param_labels, &state->selected_param);
    auto related_menu = Menu(&state->related_labels, &state->selected_related);

    auto container = Container::Vertical({
        params_menu,
        related_menu,
        inline_input,
    });

    auto wrapped = CatchEvent(container, [&ctx, state, params_menu, related_menu, inline_input](Event event) {
        if (state->confirm_delete) {
            if (event == Event::Escape || event == Event::Character('n') || event == Event::Character('N')) {
                state->confirm_delete = false;
                return true;
            }
            if (event == Event::Character('y') || event == Event::Character('Y') || event == Event::Return) {
                performDelete(ctx, state);
                return true;
            }
            return true;
        }

        if (state->editing_inline) {
            if (event == Event::Escape) {
                state->editing_inline = false;
                state->inline_error.clear();
                params_menu->TakeFocus();
                return true;
            }
            if (!state->inline_choices.empty()) {
                const int n = static_cast<int>(state->inline_choices.size());
                if (event == Event::ArrowLeft) {
                    state->inline_choice_idx = (state->inline_choice_idx - 1 + n) % n;
                    return true;
                }
                if (event == Event::ArrowRight || event == Event::Character(' ')) {
                    state->inline_choice_idx = (state->inline_choice_idx + 1) % n;
                    return true;
                }
                if (event == Event::Return) {
                    commitInlineEdit(ctx, state);
                    params_menu->TakeFocus();
                    return true;
                }
                return true;
            }
            if (event == Event::Return) {
                if (commitInlineEdit(ctx, state)) {
                    params_menu->TakeFocus();
                }
                return true;
            }
            return inline_input->OnEvent(event);
        }

        // Переключение фокуса между таблицей параметров и таблицей связанного
        if (event == Event::Tab) {
            switchPane(state, state->active_pane == 0 ? 1 : 0, params_menu, related_menu);
            return true;
        }
        if (event == Event::ArrowLeft) {
            switchPane(state, 0, params_menu, related_menu);
            return true;
        }
        if (event == Event::ArrowRight) {
            switchPane(state, 1, params_menu, related_menu);
            return true;
        }

        if (event == Event::Character('e') || event == Event::Character('E')) {
            beginInlineEdit(state);
            if (state->editing_inline) {
                if (state->inline_choices.empty()) {
                    inline_input->TakeFocus();
                }
                return true;
            }
        }

        if (event == Event::Character('d') || event == Event::Character('D')) {
            if (state->loaded) {
                state->confirm_delete = true;
                return true;
            }
        }

        if (event == Event::Return) {
            if (state->active_pane == 1 && !state->related_rows.empty() &&
                state->selected_related >= 0 &&
                state->selected_related < static_cast<int>(state->related_rows.size())) {
                const int next_id = state->related_rows[static_cast<size_t>(state->selected_related)].id;
                ctx.push(ScreenEntry{ScreenId::Card, nullptr, {}, next_id});
                return true;
            }
            if (state->active_pane == 0 && !state->param_rows.empty()) {
                beginInlineEdit(state);
                if (state->editing_inline && state->inline_choices.empty()) {
                    inline_input->TakeFocus();
                }
                return true;
            }
        }

        if (state->active_pane == 1 && !state->related_rows.empty()) {
            return related_menu->OnEvent(event);
        }
        if (!state->param_rows.empty()) {
            return params_menu->OnEvent(event);
        }
        return false;
    });

    return Renderer(wrapped, [&ctx, state, params_menu, related_menu, inline_input] {
        if (!state->editing_inline && !state->confirm_delete) {
            reloadCardData(ctx, state);
        }

        if (!state->loaded) {
            return vbox({
                text(" КАРТОЧКА ЗАПИСИ ") | bold | color(Color::Cyan),
                separator(),
                text("Не удалось загрузить запись: " + state->load_error) | color(Color::Red),
                separator(),
                text(" [Esc] назад ") | dim,
            }) | border;
        }

        Element title_block = hbox({
            text(" " + state->current.title + " ") | bold | color(Color::Cyan),
            filler(),
            text(" ID: #" + std::to_string(state->current.id) + " ") | dim,
        });

        const bool params_active = (state->active_pane == 0);
        Element params_content = state->param_rows.empty()
            ? (text("Дополнительные параметры не заданы.") | dim)
            : (params_menu->Render() | vscroll_indicator | frame | flex);

        Element params_box = vbox({
            text(params_active ? " > ПАРАМЕТРЫ " : "   ПАРАМЕТРЫ ") | bold |
                color(params_active ? Color::Yellow : Color::GrayDark),
            separator(),
            params_content,
        }) | border | flex;

        const bool related_active = (state->active_pane == 1 && !state->related_rows.empty());
        Element related_content = state->related_rows.empty()
            ? (text("Нет связанных записей (родителя и потомков).") | dim)
            : (related_menu->Render() | vscroll_indicator | frame | flex);

        Element related_box = vbox({
            text(related_active ? " > СВЯЗАННОЕ " : "   СВЯЗАННОЕ ") | bold |
                color(related_active ? Color::Green : Color::GrayDark),
            separator(),
            related_content,
        }) | border | size(HEIGHT, GREATER_THAN, 7) | flex;

        Element edit_panel;
        if (state->editing_inline && state->selected_param >= 0 &&
            state->selected_param < static_cast<int>(state->param_rows.size())) {
            const auto& row = state->param_rows[static_cast<size_t>(state->selected_param)];
            Element editor_control = !state->inline_choices.empty()
                ? hbox({
                    text("< ") | dim,
                    text(state->inline_choices[static_cast<size_t>(state->inline_choice_idx)]) | bold | inverted,
                    text(" >") | dim,
                })
                : (inline_input->Render() | flex);

            std::vector<Element> rows = {
                hbox({
                    text("Редактирование '" + row.name + "': ") | bold | color(Color::Cyan),
                    editor_control,
                }),
            };
            if (!state->inline_error.empty()) {
                rows.push_back(text("Ошибка: " + state->inline_error) | color(Color::Red) | bold);
            }
            rows.push_back(text(" [Enter] сохранить | [Esc] отмена ") | dim);
            edit_panel = vbox(std::move(rows)) | border;
        }

        Element footer_bar;
        if (state->confirm_delete) {
            footer_bar = text(
                " Удалить запись '" + state->current.title + "'? [Y / Enter] Да   [N / Esc] Отмена "
            ) | bold | color(Color::Red) | border;
        } else {
            footer_bar = text(
                " [↑/↓] выбор | [Tab / ←/→] смена таблицы | [E / Enter] правка параметра | [Enter на связи] открыть | [D] удалить | [Esc] назад "
            ) | dim | border;
        }

        std::vector<Element> parts = {
            title_block,
            separator(),
            hbox({
                params_box,
                related_box,
            }) | flex,
        };
        if (state->editing_inline) {
            parts.push_back(edit_panel);
        }
        parts.push_back(footer_bar);

        return vbox(std::move(parts)) | border;
    });
}