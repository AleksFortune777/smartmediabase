#include "ui/ui_forms.h"
#include "ui/ui_state.h"
#include "core/Models.h"
#include "ui/ui_utilits.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace ftxui;

namespace {

struct ParentOption {
    int id = 0; // 0 = без родителя
    std::string label;
};

struct DynamicFieldEntry {
    FieldDef def;
    std::string text_value;          // для int, double, string
    std::vector<std::string> choices; // для enum: {"(не задано)", opt1, opt2, ...}
    int selected_choice = 0;
};

struct FormScreenState {
    FormConfig config;
    std::string title_input;
    std::vector<ParentOption> parent_options;
    std::vector<std::string> parent_labels;
    int selected_parent_idx = 0;

    std::vector<DynamicFieldEntry> fields;
    std::string local_error;
};

std::string formatDoubleClean(double v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

void initFormState(AppContext& ctx, const std::shared_ptr<FormScreenState>& st) {
    st->parent_options.clear();
    st->parent_labels.clear();
    st->fields.clear();

    st->parent_options.push_back(ParentOption{0, "(без родителя)"});
    st->parent_labels.push_back("(без родителя)");

    Title existing;
    if (st->config.is_edit && st->config.target_id > 0) {
        try {
            existing = ctx.db().getTitleById(st->config.target_id);
            st->title_input = existing.title;
        } catch (const std::exception& e) {
            st->local_error = std::string("Не удалось загрузить запись: ") + e.what();
        }
    }

    int target_parent_id = st->config.is_edit
        ? existing.parent_id.value_or(0)
        : st->config.preset_parent_id;

    try {
        auto all_titles = ctx.db().getAllTitles();
        for (const auto& t : all_titles) {
            if (st->config.is_edit && t.id == st->config.target_id) {
                continue; // нельзя выбрать саму себя родителем
            }
            std::string lbl = "[" + std::to_string(t.id) + "] " + t.title;
            st->parent_options.push_back(ParentOption{t.id, lbl});
            st->parent_labels.push_back(lbl);
            if (t.id == target_parent_id) {
                st->selected_parent_idx = static_cast<int>(st->parent_options.size()) - 1;
            }
        }
    } catch (const std::exception& e) {
        st->local_error = std::string("Ошибка списка родителей: ") + e.what();
    }

    try {
        auto field_defs = ctx.db().getAllFields();
        for (const auto& fd : field_defs) {
            DynamicFieldEntry entry;
            entry.def = fd;
                        auto it = existing.extra.find(fd.name);

            if (fd.type == "enum") {
                entry.choices.push_back("(не задано)");
                for (const auto& opt : fd.options) {
                    entry.choices.push_back(opt);
                }
                if (st->config.is_edit && it != existing.extra.end()) {
                    const std::string cur = fieldValueToString(it->second);
                    for (size_t i = 1; i < entry.choices.size(); ++i) {
                        if (entry.choices[i] == cur) {
                            entry.selected_choice = static_cast<int>(i);
                            break;
                        }
                    }
                }
            } else if (st->config.is_edit && it != existing.extra.end()) {
                entry.text_value = fieldValueToString(it->second);
            }
        }
    } catch (const std::exception& e) {
        st->local_error = std::string("Ошибка загрузки реестра полей: ") + e.what();
    }
}

bool saveForm(AppContext& ctx, const std::shared_ptr<FormScreenState>& st) {
    st->local_error.clear();

        const std::string clean_title = ui::utils::trim(st->title_input);
    if (clean_title.empty()) {
        st->local_error = "Название не может быть пустым.";
        return false;
    }

    try {
        std::map<std::string, FieldValue> new_extra;

        for (const auto& f : st->fields) {
            if (f.def.type == "enum") {
                if (f.selected_choice > 0 && f.selected_choice < static_cast<int>(f.choices.size())) {
                    FieldValue val = f.choices[static_cast<size_t>(f.selected_choice)];
                    ctx.db().validateFieldValue(f.def, val);
                    new_extra[f.def.name] = std::move(val);
                }
                continue;
            }

            const std::string raw = ui::utils::trim(f.text_value);
            if (raw.empty()) {
                continue;
            }

            FieldValue parsed_val;
            if (f.def.type == "int") {
                int val = 0;
                if (!ui::utils::parseStrictInt(raw, val)) {
                    st->local_error = "Поле '" + f.def.name + "' должно быть целым числом.";
                    return false;
                }
                parsed_val = val;
            } else if (f.def.type == "double") {
                double val = 0.0;
                if (!ui::utils::parseStrictDouble(raw, val)) {
                    st->local_error = "Поле '" + f.def.name + "' должно быть числом.";
                    return false;
                }
                parsed_val = val;
            } else {
                parsed_val = raw;
            }

            ctx.db().validateFieldValue(f.def, parsed_val);
            new_extra[f.def.name] = std::move(parsed_val);
        }

        std::optional<int> selected_parent = std::nullopt;
        if (st->selected_parent_idx > 0 &&
            st->selected_parent_idx < static_cast<int>(st->parent_options.size())) {
            selected_parent = st->parent_options[static_cast<size_t>(st->selected_parent_idx)].id;
        }

        if (!st->config.is_edit) {
            Title t;
            t.title = clean_title;
            t.parent_id = selected_parent;
            t.extra = std::move(new_extra);
            const int new_id = ctx.db().addTitle(t);
            ctx.setStatus("Запись [" + std::to_string(new_id) + "] '" + clean_title + "' создана.", false);
        } else {
            Title t = ctx.db().getTitleById(st->config.target_id);
            t.title = clean_title;
            t.parent_id = selected_parent;

            for (const auto& f : st->fields) {
                auto it = new_extra.find(f.def.name);
                if (it != new_extra.end()) {
                    t.extra[f.def.name] = it->second;
                } else {
                    t.extra.erase(f.def.name);
                }
            }

            ctx.db().updateTitle(t);
            ctx.setStatus("Запись [" + std::to_string(t.id) + "] обновлена.", false);
        }
        ctx.pop();
        return true;
    } catch (const std::exception& e) {
        st->local_error = e.what();
        return false;
    }
}

}

Component CreateFormScreen(AppContext& ctx, const FormConfig& config) {
    auto state = std::make_shared<FormScreenState>();
    state->config = config;
    initFormState(ctx, state);

    auto title_comp = Input(&state->title_input, "Введите название...");

    // Переключатель родителя (стрелки влево/вправо меняют родителя компактно в одной строке)
    auto parent_selector = Renderer([state](bool focused) {
        const std::string cur_label =
            (state->selected_parent_idx >= 0 &&
             state->selected_parent_idx < static_cast<int>(state->parent_labels.size()))
                ? state->parent_labels[static_cast<size_t>(state->selected_parent_idx)]
                : "(без родителя)";
        auto line = hbox({
            text("< ") | dim,
            text(cur_label) | (focused ? bold : nothing),
            text(" >") | dim,
        });
        return focused ? (line | inverted) : line;
    });

    auto parent_comp = CatchEvent(parent_selector, [state](Event event) {
        if (state->parent_labels.empty()) {
            return false;
        }
        const int n = static_cast<int>(state->parent_labels.size());
        if (event == Event::ArrowLeft) {
            state->selected_parent_idx = (state->selected_parent_idx - 1 + n) % n;
            return true;
        }
        if (event == Event::ArrowRight || event == Event::Character(' ')) {
            state->selected_parent_idx = (state->selected_parent_idx + 1) % n;
            return true;
        }
        return false;
    });

    Components form_children = {
        title_comp,
        parent_comp,
    };

    std::vector<Component> field_components;
    field_components.reserve(state->fields.size());

    for (size_t i = 0; i < state->fields.size(); ++i) {
        auto& f = state->fields[i];
        if (f.def.type == "enum") {
            auto enum_view = Renderer([state, i](bool focused) {
                const auto& entry = state->fields[i];
                const std::string val =
                    (entry.selected_choice >= 0 &&
                     entry.selected_choice < static_cast<int>(entry.choices.size()))
                        ? entry.choices[static_cast<size_t>(entry.selected_choice)]
                        : "(не задано)";
                auto el = hbox({
                    text("< ") | dim,
                    text(val) | (focused ? bold : nothing),
                    text(" >") | dim,
                });
                return focused ? (el | inverted) : el;
            });

            auto enum_comp = CatchEvent(enum_view, [state, i](Event event) {
                auto& entry = state->fields[i];
                if (entry.choices.empty()) {
                    return false;
                }
                const int n = static_cast<int>(entry.choices.size());
                if (event == Event::ArrowLeft) {
                    entry.selected_choice = (entry.selected_choice - 1 + n) % n;
                    return true;
                }
                if (event == Event::ArrowRight || event == Event::Character(' ')) {
                    entry.selected_choice = (entry.selected_choice + 1) % n;
                    return true;
                }
                return false;
            });

            field_components.push_back(enum_comp);
            form_children.push_back(enum_comp);
        } else {
            std::string placeholder = "значение (" + f.def.type + ")";
            if (f.def.min || f.def.max) {
                placeholder += " [";
                if (f.def.min) {
                    placeholder += formatDoubleClean(*f.def.min);
                }
                placeholder += "..";
                if (f.def.max) {
                    placeholder += formatDoubleClean(*f.def.max);
                }
                placeholder += "]";
            }
            auto inp = Input(&f.text_value, placeholder);
            field_components.push_back(inp);
            form_children.push_back(inp);
        }
    }

    auto save_btn = Button(" Сохранить ", [&ctx, state] {
        saveForm(ctx, state);
    });

    auto cancel_btn = Button(" Отмена ", [&ctx] {
        ctx.pop();
    });

    auto action_buttons = Container::Horizontal({
        save_btn,
        cancel_btn,
    });
    form_children.push_back(action_buttons);

    auto container = Container::Vertical(std::move(form_children));

    return Renderer(container, [state, title_comp, parent_comp, field_components, action_buttons] {
        const std::string heading = state->config.is_edit
            ? (" РЕДАКТИРОВАНИЕ ЗАПИСИ #" + std::to_string(state->config.target_id) + " ")
            : " НОВАЯ ЗАПИСЬ ";

        std::vector<Element> rows = {
            text(heading) | bold | color(Color::Cyan),
            separator(),
            hbox({
                text("Название*: ") | bold | size(WIDTH, EQUAL, 18),
                title_comp->Render() | flex,
            }),
            hbox({
                text("Родитель:  ") | size(WIDTH, EQUAL, 18),
                parent_comp->Render() | flex,
            }),
            separator(),
        };

        if (state->fields.empty()) {
            rows.push_back(
                text("Дополнительных полей в реестре пока нет (можно добавить через главное меню или CLI).") | dim
            );
        } else {
            rows.push_back(text("Дополнительные поля:") | bold | color(Color::Yellow));
            for (size_t i = 0; i < state->fields.size(); ++i) {
                const auto& f = state->fields[i];
                std::string label = f.def.name + " (" + f.def.type + "):";
                rows.push_back(hbox({
                    text(label) | size(WIDTH, EQUAL, 22),
                    field_components[i]->Render() | flex,
                }));
            }
        }

        if (!state->local_error.empty()) {
            rows.push_back(separator());
            rows.push_back(text("Ошибка: " + state->local_error) | color(Color::Red) | bold);
        }

        rows.push_back(separator());
        rows.push_back(action_buttons->Render());
        rows.push_back(text(" [↑/↓] переход по полям | [←/→] выбор родителя/enum | [Enter] на кнопке | [Esc] отмена ") | dim);

        return vbox(std::move(rows)) | vscroll_indicator | frame | border;
    });
}