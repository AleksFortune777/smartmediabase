#include "ui/ui_router.h"
#include "cli/cli_commands.h"
#include "core/Database.h"
#include <ftxui/dom/elements.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <vector>
#include <string>
#include <map>
#include <set>
#include <deque>
#include <functional>
#include <algorithm>
#include <cctype>

using namespace ftxui;

struct VisibleRow {
    Title title;
    bool has_children;
    bool is_expanded;
};

struct FormField {
    FieldDef def;
    std::string string_val;
    int enum_index = 0;
    std::vector<std::string> display_options;
};

bool validate_field(const FormField& ff, std::string& error) {
    if (ff.def.type == "enum") return true;
    if (ff.string_val.empty()) return true;

    if (ff.def.type == "int") {
        size_t pos;
        try {
            int val = std::stoi(ff.string_val, &pos);
            if (pos != ff.string_val.length()) throw std::runtime_error("Not fully parsed");
            if (ff.def.min && val < static_cast<int>(*ff.def.min)) {
                error = "Поле '" + ff.def.name + "' должно быть >= " + std::to_string(static_cast<int>(*ff.def.min));
                return false;
            }
            if (ff.def.max && val > static_cast<int>(*ff.def.max)) {
                error = "Поле '" + ff.def.name + "' должно быть <= " + std::to_string(static_cast<int>(*ff.def.max));
                return false;
            }
        } catch (...) {
            error = "Поле '" + ff.def.name + "' должно быть целым числом";
            return false;
        }
    } else if (ff.def.type == "double") {
        size_t pos;
        try {
            double val = std::stod(ff.string_val, &pos);
            if (pos != ff.string_val.length()) throw std::runtime_error("Not fully parsed");
            if (ff.def.min && val < *ff.def.min) {
                error = "Поле '" + ff.def.name + "' должно быть >= " + std::to_string(*ff.def.min);
                return false;
            }
            if (ff.def.max && val > *ff.def.max) {
                error = "Поле '" + ff.def.name + "' должно быть <= " + std::to_string(*ff.def.max);
                return false;
            }
        } catch (...) {
            error = "Поле '" + ff.def.name + "' должно быть числом";
            return false;
        }
    }
    return true;
}

void run_tui(Database& db) {
    // 0-Меню, 1-База, 2-Стат, 3-Помощь, 4-Команды, 5-Добавление, 6-Карточка, 7-Редакт, 8-Доб.потомка, 9-Удаление
    int screen_index = 0; 
    std::string form_error = ""; 
    
    // --- 1. ГЛАВНОЕ МЕНЮ ---
    std::vector<std::string> main_menu_entries = {
        "Просмотр базы", "Статистика", "Помощь", "Ввести команду", "Выход"
    };
    int main_menu_selected = 0;
    auto main_menu = Menu(&main_menu_entries, &main_menu_selected);

    // --- 2. ЭКРАН БАЗЫ (ДЕРЕВО) ---
    std::string search_query = "";
    std::set<int> expanded_ids; 
    std::vector<VisibleRow> visible_rows;
    std::vector<std::string> visible_strings;
    int db_selected = 0;
    int current_card_id = -1; 

    auto rebuild_tree = [&]() {
        auto all_titles = db.getAllTitles();
        std::map<int, std::vector<Title>> children;
        std::vector<Title> roots;
        
        for (const auto& t : all_titles) {
            if (t.parent_id) children[*t.parent_id].push_back(t);
            else roots.push_back(t);
        }

        std::set<int> matches;
        if (!search_query.empty()) {
            for (const auto& t : all_titles) {
                std::string lower_title = t.title;
                std::string lower_query = search_query;
                std::transform(lower_title.begin(), lower_title.end(), lower_title.begin(), ::tolower);
                std::transform(lower_query.begin(), lower_query.end(), lower_query.begin(), ::tolower);
                
                if (lower_title.find(lower_query) != std::string::npos) {
                    matches.insert(t.id);
                    int p = t.parent_id ? *t.parent_id : -1;
                    while (p != -1) {
                        matches.insert(p);
                        auto it = std::find_if(all_titles.begin(), all_titles.end(), [p](const Title& x){ return x.id == p; });
                        if (it != all_titles.end() && it->parent_id) p = *it->parent_id;
                        else p = -1;
                    }
                }
            }
        }

        visible_rows.clear();
        visible_strings.clear();

        std::function<void(const Title&, int)> traverse = [&](const Title& t, int depth) {
            if (!search_query.empty() && matches.find(t.id) == matches.end()) return;

            bool has_children = !children[t.id].empty();
            bool is_exp = expanded_ids.count(t.id) > 0 || !search_query.empty();
            
            std::string indent = std::string(depth * 2, ' ');
            std::string icon = has_children ? (is_exp ? "▼ " : "▶ ") : "  ";
            
            std::string row_text = indent + icon + "[" + std::to_string(t.id) + "] " + t.title;
            if (auto r = t.getInt("rating")) row_text += " ★" + std::to_string(*r);
            
            visible_rows.push_back({t, has_children, is_exp});
            visible_strings.push_back(row_text);

            if (has_children && is_exp) {
                for (const auto& child : children[t.id]) traverse(child, depth + 1);
            }
        };

        for (const auto& root : roots) traverse(root, 0);
        if (visible_rows.empty()) visible_strings.push_back(" (ничего не найдено) ");
        
        if (db_selected >= (int)visible_strings.size()) {
            db_selected = visible_strings.empty() ? 0 : (int)visible_strings.size() - 1;
        }
    };
    
    InputOption search_option;
    search_option.on_change = [&]() { rebuild_tree(); };
    auto search_input = Input(&search_query, "Поиск...", search_option);
    
    rebuild_tree();
    auto db_menu = Menu(&visible_strings, &db_selected);

    auto db_menu_event = CatchEvent(db_menu, [&](Event event) {
        if (event == Event::Return) {
            if (db_selected < (int)visible_rows.size() && !visible_rows.empty()) {
                current_card_id = visible_rows[db_selected].title.id;
                screen_index = 6;
            }
            return true;
        }
        if (event == Event::Character(' ')) {
            if (db_selected < (int)visible_rows.size() && !visible_rows.empty()) {
                auto& row = visible_rows[db_selected];
                if (row.has_children) {
                    if (expanded_ids.count(row.title.id)) expanded_ids.erase(row.title.id);
                    else expanded_ids.insert(row.title.id);
                    rebuild_tree();
                }
            }
            return true;
        }
        return false;
    });

    // --- 3. ЭКРАН ДОБАВЛЕНИЯ ---
    std::string new_title = "";
    std::deque<FormField> form_fields; 
    auto add_form_comp = Container::Vertical({});

    auto add_button = Button(" + Добавить запись ", [&] {
        form_fields.clear();
        new_title = "";
        form_error = "";
        add_form_comp->DetachAllChildren(); 
        
        add_form_comp->Add(Input(&new_title, "Название (обязательно)"));
        
        auto fields = db.getAllFields();
        for (const auto& f : fields) {
            form_fields.push_back({f, "", 0, {}});
            auto& ff = form_fields.back(); 
            
            if (f.type == "enum") {
                if (f.options.empty()) continue;
                ff.display_options = f.options;
                ff.display_options.insert(ff.display_options.begin(), "(не выбрано)");
                auto label = Renderer([name = ff.def.name] { return text(name + ": ") | bold; });
                auto rad = Radiobox(&ff.display_options, &ff.enum_index);
                add_form_comp->Add(Container::Horizontal({ label, rad }));
            } else {
                add_form_comp->Add(Input(&ff.string_val, ff.def.name + " (" + ff.def.type + ")"));
            }
        }
        
        auto save_btn = Button(" Сохранить ", [&] {
            if (new_title.empty()) { form_error = "Название не может быть пустым!"; return; }
            for (const auto& ff : form_fields) if (!validate_field(ff, form_error)) return;

            Title t;
            t.title = new_title;
            for (const auto& ff : form_fields) {
                if (ff.def.type == "enum") {
                    if (ff.enum_index > 0) t.extra[ff.def.name] = ff.display_options[ff.enum_index];
                } else {
                    if (ff.string_val.empty()) continue;
                    try {
                        if (ff.def.type == "int") t.extra[ff.def.name] = std::stoi(ff.string_val);
                        else if (ff.def.type == "double") t.extra[ff.def.name] = std::stod(ff.string_val);
                        else t.extra[ff.def.name] = ff.string_val;
                    } catch (...) {}
                }
            }
            db.addTitle(t);
            search_query.clear(); 
            rebuild_tree();
            screen_index = 1;
        }, ButtonOption::Ascii());

        auto cancel_btn = Button(" Отмена ", [&] { screen_index = 1; }, ButtonOption::Ascii());
        add_form_comp->Add(Container::Horizontal({ save_btn, cancel_btn }));
        screen_index = 5;
    }, ButtonOption::Ascii());

    auto db_container = Container::Vertical({ search_input, add_button, db_menu_event });

    // --- 4. КАРТОЧКА ЗАПИСИ ---
    Title active_title;
    std::vector<std::string> card_parts_lines;
    std::vector<std::pair<std::string, std::string>> card_properties;

    auto refresh_card = [&]() {
        try { active_title = db.getTitleById(current_card_id); } 
        catch (...) { screen_index = 1; return; }
        
        card_properties.clear();
        for (auto it = active_title.extra.begin(); it != active_title.extra.end(); ++it) {
            std::string val = it.value().is_string() ? it.value().get<std::string>() : it.value().dump();
            card_properties.push_back({it.key(), val});
        }
        
        card_parts_lines.clear();
        auto all = db.getAllTitles();
        for (const auto& t : all) {
            if (t.parent_id && *t.parent_id == current_card_id) {
                card_parts_lines.push_back(" - [" + std::to_string(t.id) + "] " + t.title);
            }
        }
    };

    // --- 4.1. ФОРМА РЕДАКТИРОВАНИЯ ---
    std::string edit_title_str = "";
    std::deque<FormField> edit_fields;
    auto edit_form_comp = Container::Vertical({});

    auto setup_edit_form = [&]() {
        edit_title_str = active_title.title;
        edit_fields.clear();
        form_error = "";
        edit_form_comp->DetachAllChildren();
        
        edit_form_comp->Add(Input(&edit_title_str, "Название"));
        
        auto fields = db.getAllFields();
        for (const auto& f : fields) {
            edit_fields.push_back({f, "", 0, {}});
            auto& ff = edit_fields.back();
            
            if (active_title.extra.contains(f.name)) {
                if (f.type == "enum") {
                    std::string val = active_title.extra[f.name].get<std::string>();
                    ff.display_options = f.options;
                    ff.display_options.insert(ff.display_options.begin(), "(не выбрано)");
                    auto it = std::find(ff.display_options.begin(), ff.display_options.end(), val);
                    if (it != ff.display_options.end()) ff.enum_index = std::distance(ff.display_options.begin(), it);
                    
                    auto label = Renderer([name = f.name] { return text(name + ": ") | bold; });
                    auto rad = Radiobox(&ff.display_options, &ff.enum_index);
                    edit_form_comp->Add(Container::Horizontal({ label, rad }));
                } else {
                    ff.string_val = active_title.extra[f.name].is_string() ? 
                                    active_title.extra[f.name].get<std::string>() : 
                                    active_title.extra[f.name].dump();
                    edit_form_comp->Add(Input(&ff.string_val, f.name + " (" + f.type + ")"));
                }
            } else {
                if (f.type == "enum") {
                    ff.display_options = f.options;
                    ff.display_options.insert(ff.display_options.begin(), "(не выбрано)");
                    auto label = Renderer([name = f.name] { return text(name + ": ") | bold; });
                    auto rad = Radiobox(&ff.display_options, &ff.enum_index);
                    edit_form_comp->Add(Container::Horizontal({ label, rad }));
                } else {
                    edit_form_comp->Add(Input(&ff.string_val, f.name + " (" + f.type + ")"));
                }
            }
        }

        auto save_btn = Button(" Сохранить ", [&] {
            if (edit_title_str.empty()) { form_error = "Название не может быть пустым!"; return; }
            for (const auto& ff : edit_fields) if (!validate_field(ff, form_error)) return;

            active_title.title = edit_title_str;
            for (const auto& ff : edit_fields) {
                if (ff.def.type == "enum") {
                    if (ff.enum_index > 0) active_title.extra[ff.def.name] = ff.display_options[ff.enum_index];
                    else active_title.extra.erase(ff.def.name);
                } else {
                    if (ff.string_val.empty()) active_title.extra.erase(ff.def.name);
                    else {
                        try {
                            if (ff.def.type == "int") active_title.extra[ff.def.name] = std::stoi(ff.string_val);
                            else if (ff.def.type == "double") active_title.extra[ff.def.name] = std::stod(ff.string_val);
                            else active_title.extra[ff.def.name] = ff.string_val;
                        } catch (...) {}
                    }
                }
            }
            try {
                db.updateTitle(active_title);
                refresh_card();
                rebuild_tree();
                screen_index = 6;
            } catch (const std::exception& e) {
                form_error = e.what(); // Показываем ошибку красным текстом в форме
            }
        }, ButtonOption::Ascii());

        auto cancel_btn = Button(" Отмена ", [&] { screen_index = 6; }, ButtonOption::Ascii());
        edit_form_comp->Add(Container::Horizontal({ save_btn, cancel_btn }));
        screen_index = 7;
    };

    // --- 4.2. ФОРМА ДОБАВЛЕНИЯ ПОТОМКА ---
    std::string child_title_str = "";
    std::deque<FormField> child_fields;
    auto child_form_comp = Container::Vertical({});

    auto setup_child_form = [&]() {
        child_title_str = "";
        child_fields.clear();
        form_error = "";
        child_form_comp->DetachAllChildren();
        
        child_form_comp->Add(Input(&child_title_str, "Название"));
        
        auto fields = db.getAllFields();
        for (const auto& f : fields) {
            child_fields.push_back({f, "", 0, {}});
            auto& ff = child_fields.back();
            
            if (f.type == "enum") {
                ff.display_options = f.options;
                ff.display_options.insert(ff.display_options.begin(), "(не выбрано)");
                auto label = Renderer([name = f.name] { return text(name + ": ") | bold; });
                auto rad = Radiobox(&ff.display_options, &ff.enum_index);
                child_form_comp->Add(Container::Horizontal({ label, rad }));
            } else {
                child_form_comp->Add(Input(&ff.string_val, f.name + " (" + f.type + ")"));
            }
        }

        auto save_btn = Button(" Добавить ", [&] {
            if (child_title_str.empty()) { form_error = "Название не может быть пустым!"; return; }
            for (const auto& ff : child_fields) if (!validate_field(ff, form_error)) return;

            Title t;
            t.title = child_title_str;
            t.parent_id = current_card_id;
            
            for (const auto& ff : child_fields) {
                if (ff.def.type == "enum") {
                    if (ff.enum_index > 0) t.extra[ff.def.name] = ff.display_options[ff.enum_index];
                } else {
                    if (ff.string_val.empty()) continue;
                    try {
                        if (ff.def.type == "int") t.extra[ff.def.name] = std::stoi(ff.string_val);
                        else if (ff.def.type == "double") t.extra[ff.def.name] = std::stod(ff.string_val);
                        else t.extra[ff.def.name] = ff.string_val;
                    } catch (...) {}
                }
            }
            db.addTitle(t);
            refresh_card();
            rebuild_tree();
            screen_index = 6;
        }, ButtonOption::Ascii());

        auto cancel_btn = Button(" Отмена ", [&] { screen_index = 6; }, ButtonOption::Ascii());
        child_form_comp->Add(Container::Horizontal({ save_btn, cancel_btn }));
        screen_index = 8;
    };

    // --- 5. ЗАГЛУШКИ ---
    auto stats_component = Renderer([] { return text("Статистика — в разработке...") | center; });
    auto help_component = Renderer([] { return text("Используйте стрелки, Enter и Esc.") | center; });
    
    std::string command_input;
    std::string command_output = "Введите команду (например, 'help').";
    auto command_field = Input(&command_input, "> ");
    auto command_container = Container::Vertical({ command_field });

    // --- 6. СБОРКА ВКЛАДОК ---
    std::vector<Component> tabs = {
        main_menu, db_container, stats_component, help_component, command_container, 
        add_form_comp, 
        Renderer([] { return text("Загрузка..."); }), // 6
        edit_form_comp,  // 7
        child_form_comp, // 8
        Renderer([] { return text("Подтверждение..."); }) // 9 - Заглушка для экрана удаления
    };
    auto tab_container = Container::Tab(tabs, &screen_index);

    // --- 7. РЕНДЕРЕР ---
    auto renderer = Renderer(tab_container, [&] {
        if (screen_index == 0) {
            return vbox({
                text("Smartmediabase") | bold | center, separator(),
                main_menu->Render() | border,
                text("Стрелки | Enter | Esc: выход") | dim | center
            }) | border | center;
        }
        if (screen_index == 1) {
            return vbox({
                text("База данных") | bold | center, separator(),
                hbox({ text("Поиск: "), search_input->Render() | flex }),
                separator(),
                hbox({ add_button->Render() | center }),
                separator(),
                db_menu_event->Render() | vscroll_indicator | frame | flex | border,
                text("Enter: карточка | Пробел: свернуть/развернуть | Esc: назад") | dim | center
            }) | border;
        }
        if (screen_index == 2) return vbox({ text("Статистика") | bold | center, separator(), stats_component->Render() | flex, text("Esc: назад") | dim | center }) | border;
        if (screen_index == 3) return vbox({ text("Помощь") | bold | center, separator(), help_component->Render() | flex, text("Esc: назад") | dim | center }) | border;
        if (screen_index == 4) {
            return vbox({
                text("Терминал команд") | bold | center, separator(),
                hbox({ text("> "), command_field->Render() | flex }), separator(),
                paragraph(command_output) | border | flex,
                text("Enter: выполнить | Esc: назад") | dim | center
            }) | border;
        }
        if (screen_index == 5) {
            return vbox({
                text("Новая запись") | bold | center, separator(),
                add_form_comp->Render() | frame | flex,
                form_error.empty() ? text("Стрелки/Tab: переход | Enter: сохранить | Esc: отмена") | dim | center : text(form_error) | color(Color::Red) | center
            }) | border | center;
        }
        if (screen_index == 6) {
            std::vector<Element> info_elements;
            info_elements.push_back(hbox({ text(" Название: ") | bold, text(active_title.title) }));
            for (const auto& prop : card_properties) {
                info_elements.push_back(hbox({ text(" " + prop.first + ": ") | bold, text(prop.second) }));
            }
            if (card_properties.empty()) info_elements.push_back(text("  (других свойств нет)") | dim);

            std::vector<Element> parts_elements;
            parts_elements.push_back(text(" Части / Сезоны:") | bold);
            if (card_parts_lines.empty()) parts_elements.push_back(text("  (пусто)") | dim);
            else for (const auto& line : card_parts_lines) parts_elements.push_back(text(line));

            return vbox({
                vbox(info_elements),
                text(""),
                vbox(parts_elements) | flex,
                text(""),
                // Добавили подсказку про удаление
                text(" [e] Редактировать | [a] Добавить часть | [d] Удалить | [Esc] Назад ") | center | dim | color(Color::Cyan)
            }) | border;
        }
        if (screen_index == 7) {
            return vbox({
                text("Редактирование: " + active_title.title) | bold | center, separator(),
                edit_form_comp->Render() | frame | flex,
                form_error.empty() ? text("Enter: сохранить | Esc: отмена") | dim | center : text(form_error) | color(Color::Red) | center
            }) | border;
        }
        if (screen_index == 8) {
            return vbox({
                text("Добавление в: " + active_title.title) | bold | center, separator(),
                child_form_comp->Render() | frame | flex,
                form_error.empty() ? text("Enter: добавить | Esc: отмена") | dim | center : text(form_error) | color(Color::Red) | center
            }) | border;
        }
        if (screen_index == 9) {
            return vbox({
                text(" Подтверждение удаления ") | bold | color(Color::Red) | center,
                text(""),
                text("Вы уверены, что хотите удалить запись:"),
                text(active_title.title) | bold | center,
                text(""),
                text("ВНИМАНИЕ: Все вложенные части/сезоны также будут удалены!") | color(Color::Yellow) | center,
                text(""),
                text("Нажмите [y] для удаления или [n] для отмены.") | bold | center
            }) | border | center;
        }
        return text("");
    });

    // --- 8. ГЛОБАЛЬНЫЕ СОБЫТИЯ ---
    auto component = CatchEvent(renderer, [&](Event event) {
        
        // Обработка экрана ПОДТВЕРЖДЕНИЯ УДАЛЕНИЯ (индекс 9)
        if (screen_index == 9) {
            if (event == Event::Character('y') || event == Event::Character('Y')) {
                db.deleteTitle(current_card_id); // Удаление из базы (с каскадом)
                current_card_id = -1;
                search_query.clear();
                rebuild_tree();
                screen_index = 1; // Возвращаемся в список
                return true;
            }
            if (event == Event::Character('n') || event == Event::Character('N') || event == Event::Escape) {
                screen_index = 6; // Возвращаемся в карточку без удаления
                return true;
            }
            return true; // Блокируем остальные клавиши
        }

        if (event == Event::Escape) {
            if (screen_index == 7 || screen_index == 8) screen_index = 6;
            else if (screen_index == 6) screen_index = 1;
            else if (screen_index != 0) screen_index = 0;
            form_error = ""; 
            return true;
        }

        if (screen_index == 0 && event == Event::Return) {
            if (main_menu_selected == 0) { rebuild_tree(); screen_index = 1; }
            else if (main_menu_selected == 1) screen_index = 2;
            else if (main_menu_selected == 2) screen_index = 3;
            else if (main_menu_selected == 3) screen_index = 4;
            else if (main_menu_selected == 4) ScreenInteractive::Active()->ExitLoopClosure()();
            return true;
        }

        if (screen_index == 4 && event == Event::Return) {
            if (!command_input.empty()) {
                command_output = execute_cli_command(db, command_input);
                command_input.clear();
                rebuild_tree();
            }
            return true;
        }

        // Горячие клавиши в карточке (Экран 6)
        if (screen_index == 6) {
            if (event == Event::Character('e')) { setup_edit_form(); return true; }
            if (event == Event::Character('a')) { setup_child_form(); return true; }
            if (event == Event::Character('d')) { screen_index = 9; return true; } // Переход к подтверждению удаления
        }

        return false;
    });

    auto original_component = component;
    component = Renderer(original_component, [&] {
        if (screen_index == 6 && active_title.id != current_card_id) refresh_card();
        return original_component->Render();
    });

    auto screen = ScreenInteractive::Fullscreen();
    screen.Loop(component);
}