#include "ftxui_commands.h"
#include "cli_commands.h"
#include <ftxui/dom/elements.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <vector>
#include <string>
#include <optional>

using namespace ftxui;

void run_tui(Database& db) {
    // Индексы экранов (0 - Меню, 1 - База, 2 - Статистика, 3 - Помощь, 4 - Команды, 5 - Добавление)
    int screen_index = 0; 
    
    // --- Данные для Главного меню ---
    std::vector<std::string> main_menu_entries = {
        "Посмотреть базу",
        "Статистика",
        "Помощь",
        "Ввести команду",
        "Выход"
    };
    int main_menu_selected = 0;
    auto main_menu = Menu(&main_menu_entries, &main_menu_selected);

    // --- Данные для Экрана Базы ---
    std::string search_query = "";
    std::vector<std::string> db_entries;
    int db_selected = 0;
    
    auto refresh_db = [&]() {
        db_entries.clear();
        auto titles = db.getAllTitles();
        for (const auto& t : titles) {
            std::string entry = std::to_string(t.id) + ". " + t.title;
            if (t.year) entry += " (" + std::to_string(*t.year) + ")";
            if (t.rating) entry += " ★" + std::to_string(*t.rating);
            if (entry.find(search_query) != std::string::npos || search_query.empty()) {
                db_entries.push_back(entry);
            }
        }
        if (db_entries.empty()) db_entries.push_back("Ничего не найдено");
    };
    refresh_db();

    auto search_input = Input(&search_query, "Поиск...");
    auto db_menu = Menu(&db_entries, &db_selected);
    
    // Кнопка добавления фильма (открывает экран 5)
    auto add_button = Button(" + Добавить запись ", [&] { screen_index = 5; }, ButtonOption::Ascii());

    // Контейнер для экрана базы (Поиск -> Кнопка -> Список)
    auto db_container = Container::Vertical({ search_input, add_button, db_menu });

    // --- Данные для Экрана Добавления ---
    std::string new_title = "";
    std::string new_year = "";
    std::string new_rating = "";
    
    auto title_input = Input(&new_title, "Название (обязательно)");
    auto year_input  = Input(&new_year, "Год выпуска");
    auto rating_input = Input(&new_rating, "Оценка (1-10)");

    auto save_button = Button(" Сохранить ", [&] {
        if (new_title.empty()) return; // Простейшая защита

        Title t;
        t.title = new_title;
        
        if (!new_year.empty()) {
            try { t.year = std::stoi(new_year); } catch (...) {}
        }
        if (!new_rating.empty()) {
            try { 
                int r = std::stoi(new_rating); 
                if (r >= 1 && r <= 10) t.rating = r;
            } catch (...) {}
        }

        db.addTitle(t);       // Сохраняем в базу данных
        refresh_db();         // Обновляем список в памяти
        screen_index = 1;     // Возвращаемся на экран базы
        
        // Очищаем поля для следующего раза
        new_title = ""; new_year = ""; new_rating = "";
    }, ButtonOption::Ascii());

    auto cancel_button = Button(" Отмена ", [&] { 
        screen_index = 1; 
        new_title = ""; new_year = ""; new_rating = "";
    }, ButtonOption::Ascii());

    auto add_container = Container::Vertical({
        title_input, year_input, rating_input, 
        Container::Horizontal({ save_button, cancel_button })
    });


    // --- Данные для Экрана Команд ---
    std::string command_input = "";
    std::string command_output = "Введите команду (например, 'help'). Нажмите Enter для выполнения.";
    auto command_field = Input(&command_input, "> ");
    auto command_container = Container::Vertical({ command_field });

    // --- Статистика и Помощь (заглушки) ---
    auto stats_component = Renderer([] { return text("Статистика в разработке...") | center; });
    auto help_component = Renderer([] { return text("Помощь: используйте стрелки для навигации.") | center; });

    // --- Объединяем всё в Container::Tab ---
    std::vector<Component> tabs = { 
        main_menu, 
        db_container, 
        stats_component, 
        help_component, 
        command_container,
        add_container // Наш новый экран под индексом 5
    };
    auto tab_container = Container::Tab(tabs, &screen_index);

    // --- Главный рендерер ---
    auto renderer = Renderer(tab_container, [&] {
        if (screen_index == 0) {
            return vbox({
                text("Smartmediabase") | bold | center,
                separator(),
                main_menu->Render() | border,
                text("Стрелки: выбор | Enter: открыть") | dim | center
            }) | border | center;
        }
        else if (screen_index == 1) {
            return vbox({
                text("База данных") | bold | center,
                separator(),
                hbox({ text("Поиск: "), search_input->Render() | flex }),
                separator(),
                hbox({ add_button->Render() | center }),
                separator(),
                db_menu->Render() | vscroll_indicator | frame | flex | border,
                text("Esc: назад в меню") | dim | center
            }) | border;
        }
        else if (screen_index == 2) {
            return vbox({
                text("Статистика") | bold | center,
                separator(),
                stats_component->Render() | flex,
                text("Esc: назад") | dim | center
            }) | border;
        }
        else if (screen_index == 3) {
            return vbox({
                text("Помощь") | bold | center,
                separator(),
                help_component->Render() | flex,
                text("Esc: назад") | dim | center
            }) | border;
        }
        else if (screen_index == 4) {
            return vbox({
                text("Терминал команд") | bold | center,
                separator(),
                hbox({ text("> "), command_field->Render() }),
                separator(),
                paragraph(command_output) | border | flex,
                text("Enter: выполнить | Esc: назад") | dim | center
            }) | border;
        }
        else if (screen_index == 5) {
            // Экран добавления
            return vbox({
                text("Новая запись") | bold | center,
                separator(),
                hbox({ text("Название: "), title_input->Render() }),
                hbox({ text("Год:      "), year_input->Render() }),
                hbox({ text("Оценка:   "), rating_input->Render() }),
                separator(),
                hbox({ save_button->Render(), text("  "), cancel_button->Render() }) | center,
            }) | border | center;
        }
        return text("");
    });

    // --- Обработка глобальных клавиш ---
    auto component = CatchEvent(renderer, [&](Event event) {
        // Обработка Esc (возврат в главное меню или на экран базы)
        if (event == Event::Escape) {
            if (screen_index == 5) screen_index = 1; // Из добавления возвращаемся в базу
            else if (screen_index != 0) screen_index = 0;
            return true;
        }

        // Обработка Enter в Главном меню
        if (screen_index == 0 && event == Event::Return) {
            if (main_menu_selected == 0) { refresh_db(); screen_index = 1; }
            else if (main_menu_selected == 1) screen_index = 2;
            else if (main_menu_selected == 2) screen_index = 3;
            else if (main_menu_selected == 3) screen_index = 4;
            else if (main_menu_selected == 4) ScreenInteractive::Active()->ExitLoopClosure()();
            return true;
        }

        // Обработка Enter на экране Базы (обновление поиска)
        if (screen_index == 1 && event == Event::Return) {
            refresh_db();
            return true;
        }

        // Обработка Enter на экране Команд
        if (screen_index == 4 && event == Event::Return) {
            if (!command_input.empty()) {
                command_output = execute_cli_command(db, command_input);
                command_input = "";
                refresh_db();
            }
            return true;
        }

        return false; 
    });

    auto screen = ScreenInteractive::Fullscreen();
    screen.Loop(component);
}