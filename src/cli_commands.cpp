#include "cli_commands.h"
#include <sstream>
#include <string>
#include <vector>

std::string execute_cli_command(Database& db, const std::string& command_line) {
    std::istringstream iss(command_line);
    std::string cmd;
    iss >> cmd;

    if (cmd == "help") {
        return "Доступные команды:\n"
               "  add <Название> [Год] - добавить запись\n"
               "  list - показать все записи\n"
               "  help - показать эту справку";
    }
    
    if (cmd == "add") {
        Title t;
        iss >> std::ws; // Пропускаем пробелы после "add"
        std::string line_rest;
        std::getline(iss, line_rest);
        
        if (line_rest.empty()) return "Ошибка: укажите название.";

        // Пытаемся отделить год от названия (если последнее слово - число)
        size_t last_space = line_rest.find_last_of(' ');
        if (last_space != std::string::npos) {
            std::string potential_year = line_rest.substr(last_space + 1);
            if (potential_year.find_first_not_of("0123456789") == std::string::npos) {
                try {
                    t.year = std::stoi(potential_year);
                    t.title = line_rest.substr(0, last_space);
                } catch (...) {
                    t.title = line_rest;
                }
            } else {
                t.title = line_rest;
            }
        } else {
            t.title = line_rest;
        }

        if (t.title.empty()) return "Ошибка: название пустое.";
        db.addTitle(t);
        return "Успешно добавлено: " + t.title + (t.year ? " (" + std::to_string(*t.year) + ")" : "");
    }

    if (cmd == "list") {
        auto titles = db.getAllTitles();
        if (titles.empty()) return "База данных пуста.";
        std::string res = "Список записей:\n";
        for (const auto& t : titles) {
            res += "[" + std::to_string(t.id) + "] " + t.title;
            if (t.year) res += " (" + std::to_string(*t.year) + ")";
            res += "\n";
        }
        return res;
    }

    return "Неизвестная команда: '" + cmd + "'. Введите 'help' для справки.";
}