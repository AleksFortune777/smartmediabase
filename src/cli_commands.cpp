#include "cli_commands.h"
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <cctype>
#include <algorithm>

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Парсинг значения: "2010" -> число, "Нолан" -> строка
static nlohmann::json parseValue(const std::string& s) {
    if (!s.empty()) {
        size_t start = (s[0] == '-') ? 1 : 0;
        bool numeric = start < s.size();
        for (size_t i = start; i < s.size(); ++i)
            if (!std::isdigit(static_cast<unsigned char>(s[i]))) { numeric = false; break; }
        if (numeric) { try { return nlohmann::json(std::stoi(s)); } catch (...) {} }
    }
    return nlohmann::json(s);
}

static std::string valueText(const nlohmann::json& v) {
    return v.is_string() ? v.get<std::string>() : v.dump();
}

// Парсинг строки с кавычками: "Christopher Nolan" -> Christopher Nolan
static std::vector<std::string> splitArgs(const std::string& s) {
    std::vector<std::string> args;
    std::string current;
    bool in_quotes = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '"') {
            in_quotes = !in_quotes;
        } else if (c == ' ' && !in_quotes) {
            if (!current.empty()) {
                args.push_back(current);
                current.clear();
            }
        } else {
            current += c;
        }
    }
    if (!current.empty()) args.push_back(current);
    return args;
}

std::string execute_cli_command(Database& db, const std::string& command_line) {
    std::istringstream iss(command_line);
    std::string cmd;
    iss >> cmd;

    try {
                if (cmd == "help") {
            return
                "Команды:\n"
                "  add <Название> [field=value ...]  - создать запись\n"
                "  set <id> <поле> <значение>        - изменить поле\n"
                "  reset <id> <поле>                 - сбросить значение поля\n"
                "  get_id <название>                 - найти id по названию\n"
                "  info <id>                         - полная информация о записи\n"
                "  delete <id>                       - удалить запись (с потомками)\n"
                "  new <ключ> <тип> [min] [max]      - создать поле\n"
                "  new <ключ> enum <v1> <v2> ...     - создать поле-перечисление\n"
                "  delete_field <ключ>               - удалить поле из реестра\n"
                "  basic-field-set                   - добавить стандартный набор полей (rating, status, year, note)\n"
                "  show                              - список записей (деревом)\n"
                "  fields                            - список зарегистрированных полей\n"
                "  help                              - эта справка";
        }

        if (cmd == "add") {
            iss >> std::ws;
            std::string rest;
            std::getline(iss, rest);
            auto args = splitArgs(rest);
            if (args.empty()) return "Ошибка: укажите название.";
            
            Title t;
            t.title = args[0];
            
            // Парсим field=value
            for (size_t i = 1; i < args.size(); ++i) {
                size_t eq = args[i].find('=');
                if (eq == std::string::npos) continue;
                std::string key = args[i].substr(0, eq);
                std::string val = args[i].substr(eq + 1);
                t.extra[key] = parseValue(val);
            }
            
            int id = db.addTitle(t);
            return "Добавлено [" + std::to_string(id) + "]: " + t.title;
        }

        if (cmd == "set") {
            int id; std::string field;
            if (!(iss >> id >> field)) return "Использование: set <id> <поле> <значение>";
            std::string rest; std::getline(iss, rest); rest = trim(rest);
            if (rest.empty()) return "Ошибка: укажите значение.";
            
            Title t = db.getTitleById(id);
            
            if (field == "title") {
                t.title = rest;
                db.updateTitle(t);
                return "Название обновлено.";
            }
            if (field == "parent") {
                int p = std::stoi(rest);
                if (p == 0) t.parent_id = std::nullopt;
                else { db.getTitleById(p); t.parent_id = p; }
                db.updateTitle(t);
                return "Родитель обновлён.";
            }
            
            // Для остальных полей — через setExtraField (с валидацией реестра)
            db.setExtraField(id, field, parseValue(rest));
            return "Поле '" + field + "' обновлено.";
        }

        if (cmd == "get_id") {
            iss >> std::ws;
            std::string name;
            std::getline(iss, name);
            name = trim(name);
            if (name.empty()) return "Использование: get_id <название>";
            
            auto titles = db.getAllTitles();
            std::vector<int> ids;
            for (const auto& t : titles) {
                if (t.title == name) ids.push_back(t.id);
            }
            if (ids.empty()) return "Записей с названием '" + name + "' не найдено.";
            std::string res = "Найдено:";
            for (int id : ids) res += " " + std::to_string(id);
            return res;
        }

        if (cmd == "info") {
            int id;
            if (!(iss >> id)) return "Использование: info <id>";
            Title t = db.getTitleById(id);
            std::string res = "[" + std::to_string(t.id) + "] " + t.title + "\n";
            if (t.parent_id) res += "  parent: " + std::to_string(*t.parent_id) + "\n";
            if (t.extra.empty()) {
                res += "  (нет дополнительных полей)\n";
            } else {
                for (auto it = t.extra.begin(); it != t.extra.end(); ++it)
                    res += "  " + it.key() + ": " + valueText(it.value()) + "\n";
            }
            return res;
        }

        if (cmd == "delete") {
            int id;
            if (!(iss >> id)) return "Использование: delete <id>";
            return db.deleteTitle(id) ? "Удалено (вместе с вложенными записями)." : "Запись не найдена.";
        }

        if (cmd == "new") {
            std::string key, type;
            if (!(iss >> key >> type)) return "Использование: new <ключ> <тип> [min] [max] или new <ключ> enum <v1> <v2> ...";
            
            FieldDef f;
            f.name = key;
            f.type = type;
            
            if (type == "int" || type == "double") {
                std::string min_str, max_str;
                if (iss >> min_str) {
                    try { f.min = std::stod(min_str); } catch (...) {}
                }
                if (iss >> max_str) {
                    try { f.max = std::stod(max_str); } catch (...) {}
                }
            } else if (type == "string") {
                // Без ограничений
            } else if (type == "enum") {
                std::string val;
                while (iss >> val) f.options.push_back(val);
                if (f.options.empty()) return "Ошибка: для enum укажите хотя бы один вариант.";
            } else {
                return "Ошибка: неизвестный тип '" + type + "'. Допустимые: int, double, string, enum.";
            }
            
            db.createField(f);
            return "Поле '" + key + "' создано.";
        }

        if (cmd == "delete_field") {
            std::string key;
            if (!(iss >> key)) return "Использование: delete_field <ключ>";
            
            // Удаляем из реестра
            if (!db.deleteField(key)) return "Поле '" + key + "' не найдено в реестре.";
            
            // Удаляем из всех записей
            auto titles = db.getAllTitles();
            int removed = 0;
            for (const auto& t : titles) {
                if (t.extra.contains(key)) {
                    db.removeExtraField(t.id, key);
                    ++removed;
                }
            }
            return "Поле '" + key + "' удалено из реестра и из " + std::to_string(removed) + " записей.";
        }

        if (cmd == "reset") {
            int id; std::string field;
            if (!(iss >> id >> field)) return "Использование: reset <id> <поле>";
            
            try {
                Title t = db.getTitleById(id);
                if (!t.extra.contains(field)) return "Поле '" + field + "' у записи " + std::to_string(id) + " и так пустое.";
                
                db.removeExtraField(id, field);
                return "Поле '" + field + "' успешно сброшено (удалено) у записи [" + std::to_string(id) + "].";
            } catch (const std::exception& e) {
                return std::string("Ошибка: ") + e.what();
            }
        }

        if (cmd == "basic-field-set") {
            try {
                FieldDef rating{ "rating", "int", 1.0, 10.0, {} };
                db.createField(rating);

                FieldDef status{ "status", "enum", std::nullopt, std::nullopt, {"Смотрю", "Просмотрено", "Брошено", "В планах", "Новый сезон"} };
                db.createField(status);

                FieldDef year{ "year", "int", std::nullopt, std::nullopt, {} };
                db.createField(year);

                FieldDef note{ "note", "string", std::nullopt, std::nullopt, {} };
                db.createField(note);

                return "Заводские поля (rating, status, year, note) успешно добавлены в реестр.";
            } catch (const std::exception& e) {
                return std::string("Ошибка при создании полей: ") + e.what();
            }
        }

        if (cmd == "show") {
            auto titles = db.getAllTitles();
            if (titles.empty()) return "База данных пуста.";
            std::map<int, std::vector<const Title*>> children;
            std::vector<const Title*> roots;
            for (const auto& t : titles) {
                if (t.parent_id) children[*t.parent_id].push_back(&t);
                else roots.push_back(&t);
            }
            std::string res = "Список записей:\n";
            std::function<void(const Title*, int)> walk = [&](const Title* t, int depth) {
                res += std::string(depth * 2, ' ') + "[" + std::to_string(t->id) + "] " + t->title;
                if (auto y = t->getInt("year"))   res += " (" + std::to_string(*y) + ")";
                if (auto r = t->getInt("rating")) res += " ★" + std::to_string(*r);
                res += "\n";
                for (const auto* c : children[t->id]) walk(c, depth + 1);
            };
            for (const auto* r : roots) walk(r, 0);
            return res;
        }

        if (cmd == "fields") {
            auto fields = db.getAllFields();
            if (fields.empty()) return "В реестре пока нет полей.";
            std::string res = "Зарегистрированные поля:\n";
            for (const auto& f : fields) {
                res += "  " + f.name + " (" + f.type + ")";
                if (f.min) res += " min=" + std::to_string(static_cast<int>(*f.min));
                if (f.max) res += " max=" + std::to_string(static_cast<int>(*f.max));
                if (!f.options.empty()) {
                    res += " [";
                    for (size_t i = 0; i < f.options.size(); ++i) {
                        if (i > 0) res += ", ";
                        res += f.options[i];
                    }
                    res += "]";
                }
                res += "\n";
            }
            return res;
        }

        if (cmd.empty()) return "";
        return "Неизвестная команда: '" + cmd + "'. Введите 'help' для справки.";
    } catch (const std::exception& e) {
        return std::string("Ошибка: ") + e.what();
    }
}
