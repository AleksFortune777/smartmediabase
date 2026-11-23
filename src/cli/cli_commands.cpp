#include "cli/cli_commands.h"
#include "core/statistics.h"
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <cctype>
#include <algorithm>
#include <set>

static std::string format_double(double val) {
    std::ostringstream out;
    out << val;
    return out.str();
}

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
                "  reset <id> <поле>                 - сбросить (удалить) значение поля\n"
                "  get_id <название>                 - найти id по названию\n"
                "  info <id>                         - полная информация о записи\n"
                "  delete <id>                       - удалить запись (с потомками)\n"
                "  new <ключ> <тип> [min] [max]      - создать поле\n"
                "  new <ключ> enum <v1> <v2> ...     - создать поле-перечисление\n"
                "  delete_field <поле>               - удалить поле из реестра\n"
                "  basic-field-set                   - добавить набор стандартных полей\n"
                "  sum/avg/median/mode <поле> [root_only|leaf_only] [if <условия>] - статистика\n"
                "  count <поле> [root_only|leaf_only] [if <условия>] - подсчет\n"
                "  dist <поле> [root_only|leaf_only] [if <условия>]  - распределение\n"
                "  sort_by <поле> [up|down]          - сортировка\n"
                "  show [root_only|leaf_only] [if <условия>] - вывод дерева с фильтрацией\n"
                "  fields                            - список полей\n"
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

                // --- СТАТИСТИКА И СОРТИРОВКА ---
        // --- ПАРСЕР УСЛОВИЙ ---
        auto parse_conditions = [](std::istringstream& stream) -> std::vector<std::vector<Condition>> {
            std::string rest_cond;
            std::getline(stream, rest_cond);
            auto tokens = splitArgs(rest_cond);
            std::vector<std::vector<Condition>> groups;
            std::vector<Condition> current_group;
            
            size_t i = 0;
            while (i < tokens.size()) {
                if (i + 2 >= tokens.size()) throw std::runtime_error("Ошибка синтаксиса условий");
                
                Condition c;
                c.field_name = tokens[i++];
                std::string op_str = tokens[i++];
                if (op_str == "==") c.op = CompareOp::EQ;
                else if (op_str == "!=") c.op = CompareOp::NEQ;
                else if (op_str == ">") c.op = CompareOp::GT;
                else if (op_str == "<") c.op = CompareOp::LT;
                else if (op_str == ">=") c.op = CompareOp::GE;
                else if (op_str == "<=") c.op = CompareOp::LE;
                else throw std::runtime_error("Неизвестный оператор: " + op_str);
                
                c.value = tokens[i++];
                current_group.push_back(c);

                if (i < tokens.size()) {
                    std::string logic = tokens[i++];
                    std::transform(logic.begin(), logic.end(), logic.begin(), ::tolower);
                    if (logic == "or") {
                        groups.push_back(current_group);
                        current_group.clear();
                    } else if (logic != "and") {
                        throw std::runtime_error("Ожидалось 'and' или 'or', получено: " + logic);
                    }
                }
            }
            if (!current_group.empty()) groups.push_back(current_group);
            return groups;
        };

        // --- СТАТИСТИКА ---
        if (cmd == "sum" || cmd == "avg" || cmd == "median" || cmd == "mode" || cmd == "count" || cmd == "dist") {
            std::string field;
            if (!(iss >> field)) return "Использование: " + cmd + " <поле> [root_only|leaf_only] [if <условия>]";
            
            auto all_titles = db.getAllTitles();
            
            // 1. Фильтр по иерархии
            HierarchyFilter h_filter = HierarchyFilter::AllowAny;
            std::streampos pos = iss.tellg();
            std::string keyword;
            if (iss >> keyword) {
                if (keyword == "root_only") h_filter = HierarchyFilter::RootOnly;
                else if (keyword == "leaf_only") h_filter = HierarchyFilter::LeafOnly;
                else if (keyword == "allow_any") h_filter = HierarchyFilter::AllowAny;
                else iss.seekg(pos); // Возвращаем слово назад, если это не фильтр
            }
            
            std::vector<Title> filtered = StatisticsEngine::filter_hierarchy(all_titles, h_filter);

            // 2. Фильтр по условиям (if)
            pos = iss.tellg();
            if (iss >> keyword) {
                if (keyword == "if") {
                    auto groups = parse_conditions(iss);
                    filtered = StatisticsEngine::filter(filtered, groups);
                }
            }

            // 3. Выполнение команды
                        // 3. Выполнение команды
            if (cmd == "count") return "Количество записей: " + std::to_string(StatisticsEngine::count(filtered));
            
            if (cmd == "sum") { 
                auto res = StatisticsEngine::sum(filtered, field); 
                return res ? "Сумма: " + format_double(*res) : "Нет числовых данных."; 
            }
            if (cmd == "avg") { 
                auto res = StatisticsEngine::average(filtered, field); 
                return res ? "Среднее: " + format_double(*res) : "Нет числовых данных."; 
            }
            if (cmd == "median") { 
                auto res = StatisticsEngine::median(filtered, field); 
                return res ? "Медиана: " + format_double(*res) : "Нет числовых данных."; 
            }
            if (cmd == "mode") { auto res = StatisticsEngine::mode(filtered, field); return res ? "Мода: " + *res : "Нет данных."; }
            if (cmd == "dist") { 
                auto res = StatisticsEngine::distribution(filtered, field);
                if (res.empty()) return "Нет данных.";
                std::string out = "Распределение по '" + field + "':\n";
                for (const auto& [val, count] : res) out += "  " + val + ": " + std::to_string(count) + "\n";
                return out;
            }
        }

        // --- СОРТИРОВКА ---
        if (cmd == "sort_by") {
            std::string field, direction;
            if (!(iss >> field)) return "Использование: sort_by <поле> [up/down]";
            
            SortOrder order = SortOrder::ASC;
            if (iss >> direction) {
                std::transform(direction.begin(), direction.end(), direction.begin(), ::tolower);
                if (direction == "down") order = SortOrder::DESC;
                else if (direction != "up") return "Ошибка: направление должно быть 'up' или 'down'";
            }

            auto titles = db.getAllTitles();
            StatisticsEngine::sort(titles, field, order);

            std::string res = "Сортировка по '" + field + "' (" + (order == SortOrder::ASC ? "up" : "down") + "):\n";
            for (const auto& t : titles) {
                res += "[" + std::to_string(t.id) + "] " + t.title;
                if (auto r = t.extra.find(field); r != t.extra.end()) {
                    res += " (" + (r->is_string() ? r->get<std::string>() : r->dump()) + ")";
                }
                res += "\n";
            }
            return res;
        }

        // --- СПИСОК ЗАПИСЕЙ (TREE) ---
        if (cmd == "show") {
            auto all_titles = db.getAllTitles();
            bool has_condition_filter = false;

            // 1. Фильтр по иерархии
            HierarchyFilter h_filter = HierarchyFilter::AllowAny;
            std::streampos pos = iss.tellg();
            std::string keyword;
            if (iss >> keyword) {
                if (keyword == "root_only") h_filter = HierarchyFilter::RootOnly;
                else if (keyword == "leaf_only") h_filter = HierarchyFilter::LeafOnly;
                else if (keyword == "allow_any") h_filter = HierarchyFilter::AllowAny;
                else iss.seekg(pos);
            }
            
            std::vector<Title> filtered = StatisticsEngine::filter_hierarchy(all_titles, h_filter);

            // 2. Фильтр по условиям (if)
            pos = iss.tellg();
            if (iss >> keyword) {
                if (keyword == "if") {
                    has_condition_filter = true;
                    auto groups = parse_conditions(iss);
                    filtered = StatisticsEngine::filter(filtered, groups);
                }
            }

            if (filtered.empty()) return "Записей по заданным условиям не найдено.";

            // 3. Сбор ID для отрисовки (с сохранением родителей, если был фильтр по if)
            std::set<int> ids_to_show;
            for (const auto& t : filtered) {
                ids_to_show.insert(t.id);
                if (has_condition_filter) {
                    int p = t.parent_id ? *t.parent_id : -1;
                    while (p != -1) {
                        ids_to_show.insert(p);
                        auto it = std::find_if(all_titles.begin(), all_titles.end(), [p](const Title& x){ return x.id == p; });
                        if (it != all_titles.end() && it->parent_id) p = *it->parent_id;
                        else p = -1;
                    }
                }
            }

            // 4. Построение дерева
            std::map<int, std::vector<const Title*>> children;
            std::vector<const Title*> roots;
            for (const auto& t : all_titles) {
                if (ids_to_show.count(t.id)) {
                    if (t.parent_id && ids_to_show.count(*t.parent_id)) children[*t.parent_id].push_back(&t);
                    else roots.push_back(&t);
                }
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

        if (cmd == "show") {
            auto all_titles = db.getAllTitles();
            bool has_condition_filter = false;

            // 1. Читаем фильтр иерархии (root_only, leaf_only, allow_any)
            HierarchyFilter h_filter = HierarchyFilter::AllowAny;
            std::streampos pos = iss.tellg();
            std::string keyword;
            
            if (iss >> keyword) {
                if (keyword == "root_only") h_filter = HierarchyFilter::RootOnly;
                else if (keyword == "leaf_only") h_filter = HierarchyFilter::LeafOnly;
                else if (keyword == "allow_any") h_filter = HierarchyFilter::AllowAny;
                else iss.seekg(pos); // Если это не фильтр, возвращаем курсор чтения назад
            }
            
            // Применяем иерархический фильтр
            std::vector<Title> filtered = StatisticsEngine::filter_hierarchy(all_titles, h_filter);

            // 2. Читаем фильтр условий (if ...)
            pos = iss.tellg();
            if (iss >> keyword) {
                if (keyword == "if") {
                    has_condition_filter = true;
                    try {
                        // Вызываем лямбду parse_conditions, которую мы определили выше
                        auto groups = parse_conditions(iss);
                        filtered = StatisticsEngine::filter(filtered, groups);
                    } catch (const std::exception& e) {
                        return std::string("Ошибка в условиях: ") + e.what();
                    }
                }
            }

            if (filtered.empty()) return "Записей по заданным условиям не найдено.";

            // 3. Собираем ID записей, которые нужно отрисовать.
            // Если был фильтр "if", нам нужно также вытащить всех родителей, 
            // чтобы дерево не "отвалилось" от корня.
            std::set<int> ids_to_show;
            for (const auto& t : filtered) {
                ids_to_show.insert(t.id);
                
                if (has_condition_filter) {
                    int p = t.parent_id ? *t.parent_id : -1;
                    while (p != -1) {
                        ids_to_show.insert(p);
                        auto it = std::find_if(all_titles.begin(), all_titles.end(), [p](const Title& x){ return x.id == p; });
                        if (it != all_titles.end() && it->parent_id) p = *it->parent_id;
                        else p = -1;
                    }
                }
            }

            // 4. Строим дерево (карта: parent_id -> список детей)
            std::map<int, std::vector<const Title*>> children;
            std::vector<const Title*> roots;
            
            for (const auto& t : all_titles) {
                if (ids_to_show.count(t.id)) {
                    if (t.parent_id && ids_to_show.count(*t.parent_id)) {
                        children[*t.parent_id].push_back(&t);
                    } else {
                        roots.push_back(&t); // Корень дерева (или родитель не прошел фильтр)
                    }
                }
            }

            // 5. Рекурсивная отрисовка
            std::string res = "Список записей:\n";
            if (roots.empty() && !filtered.empty()) {
                res = "Список записей (без сохранения структуры):\n";
                for (const auto& t : filtered) {
                    res += "[" + std::to_string(t.id) + "] " + t.title + "\n";
                }
                return res;
            }

            std::function<void(const Title*, int)> walk = [&](const Title* t, int depth) {
                res += std::string(depth * 2, ' ') + "[" + std::to_string(t->id) + "] " + t->title;
                
                // Добавляем базовую информацию, если есть
                if (auto y = t->getInt("year"))   res += " (" + std::to_string(*y) + ")";
                if (auto r = t->getInt("rating")) res += " ★" + std::to_string(*r);
                if (auto s = t->getString("status")) res += " [" + *s + "]";
                
                res += "\n";
                
                // Рекурсивно выводим детей
                for (const auto* c : children[t->id]) {
                    walk(c, depth + 1);
                }
            };

            for (const auto* r : roots) {
                walk(r, 0);
            }
            
            return res;
        }

        if (cmd.empty()) return "";
        return "Неизвестная команда: '" + cmd + "'. Введите 'help' для справки.";
    } catch (const std::exception& e) {
        return std::string("Ошибка: ") + e.what();
    }
}
