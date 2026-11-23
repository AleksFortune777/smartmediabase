#include "Database.h"
#include <stdexcept>

// Чтение строки SELECT (id, title, parent_id, extra)
static Title readTitleFromStmt(sqlite3_stmt* stmt) {
    Title t;
    t.id = sqlite3_column_int(stmt, 0);
    const unsigned char* txt = sqlite3_column_text(stmt, 1);
    if (txt) t.title = reinterpret_cast<const char*>(txt);
    if (sqlite3_column_type(stmt, 2) != SQLITE_NULL)
        t.parent_id = sqlite3_column_int(stmt, 2);
    const unsigned char* ex = sqlite3_column_text(stmt, 3);
    if (ex) {
        try { t.extra = nlohmann::json::parse(reinterpret_cast<const char*>(ex)); }
        catch (...) { t.extra = nlohmann::json::object(); }
    }
    if (!t.extra.is_object()) t.extra = nlohmann::json::object();
    return t;
}

// Чтение строки SELECT из таблицы fields
static FieldDef readFieldFromStmt(sqlite3_stmt* stmt) {
    FieldDef f;
    const unsigned char* name = sqlite3_column_text(stmt, 0);
    if (name) f.name = reinterpret_cast<const char*>(name);
    
    const unsigned char* type = sqlite3_column_text(stmt, 1);
    if (type) f.type = reinterpret_cast<const char*>(type);
    
    if (sqlite3_column_type(stmt, 2) != SQLITE_NULL)
        f.min = sqlite3_column_double(stmt, 2);
    
    if (sqlite3_column_type(stmt, 3) != SQLITE_NULL)
        f.max = sqlite3_column_double(stmt, 3);
    
    const unsigned char* options = sqlite3_column_text(stmt, 4);
    if (options) {
        try {
            auto json_opts = nlohmann::json::parse(reinterpret_cast<const char*>(options));
            if (json_opts.is_array()) {
                for (const auto& opt : json_opts) {
                    if (opt.is_string()) f.options.push_back(opt.get<std::string>());
                }
            }
        } catch (...) {}
    }
    return f;
}

Database::Database(const std::string& db_path) {
    if (sqlite3_open(db_path.c_str(), &db_) != SQLITE_OK) {
        std::string err = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        throw std::runtime_error("Cannot open database: " + err);
    }
    sqlite3_exec(db_, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr); // нужно для CASCADE
}

Database::~Database() { if (db_) sqlite3_close(db_); }

void Database::initTables() {
    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS titles (
            id        INTEGER PRIMARY KEY AUTOINCREMENT,
            title     TEXT NOT NULL CHECK (length(title) > 0),
            parent_id INTEGER DEFAULT NULL REFERENCES titles(id) ON DELETE CASCADE,
            extra     TEXT NOT NULL DEFAULT '{}' CHECK (json_valid(extra))
        );
        
        CREATE TABLE IF NOT EXISTS fields (
            name TEXT PRIMARY KEY,
            type TEXT NOT NULL,
            min REAL,
            max REAL,
            options TEXT
        );
    )";
    char* err = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "unknown error";
        sqlite3_free(err);
        throw std::runtime_error("SQL error: " + msg);
    }
}

int Database::addTitle(const Title& t) {
    if (t.title.empty()) throw std::runtime_error("Название не может быть пустым");
    const char* sql = "INSERT INTO titles (title, parent_id, extra) VALUES (?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        throw std::runtime_error(std::string("INSERT prepare failed: ") + sqlite3_errmsg(db_));

    sqlite3_bind_text(stmt, 1, t.title.c_str(), -1, SQLITE_TRANSIENT);
    if (t.parent_id) sqlite3_bind_int(stmt, 2, *t.parent_id); else sqlite3_bind_null(stmt, 2);
    std::string ex = t.extra.dump();
    sqlite3_bind_text(stmt, 3, ex.c_str(), -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
        throw std::runtime_error(std::string("INSERT failed: ") + sqlite3_errmsg(db_));
    return static_cast<int>(sqlite3_last_insert_rowid(db_));
}

std::vector<Title> Database::getAllTitles() {
    const char* sql = "SELECT id, title, parent_id, extra FROM titles ORDER BY id;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        throw std::runtime_error(std::string("SELECT prepare failed: ") + sqlite3_errmsg(db_));
    std::vector<Title> result;
    while (sqlite3_step(stmt) == SQLITE_ROW) result.push_back(readTitleFromStmt(stmt));
    sqlite3_finalize(stmt);
    return result;
}

Title Database::getTitleById(int id) {
    const char* sql = "SELECT id, title, parent_id, extra FROM titles WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        throw std::runtime_error("SELECT prepare failed");
    sqlite3_bind_int(stmt, 1, id);
    Title result;
    if (sqlite3_step(stmt) == SQLITE_ROW) result = readTitleFromStmt(stmt);
    sqlite3_finalize(stmt);
    if (result.id == 0) throw std::runtime_error("Запись с id=" + std::to_string(id) + " не найдена");
    return result;
}

bool Database::updateTitle(const Title& t) {
    if (t.title.empty()) throw std::runtime_error("Название не может быть пустым");
    
    // --- ПРОВЕРКА НА ЦИКЛЫ ---
    if (t.parent_id) {
        if (*t.parent_id == t.id) {
            throw std::runtime_error("Запись не может быть родителем самой себе");
        }
        
        // Идем вверх по дереву от нового родителя
        int current_parent = *t.parent_id;
        while (true) {
            if (current_parent == t.id) {
                throw std::runtime_error("Циклическое наследование запрещено");
            }
            // Получаем запись родителя (если её нет, выбросится ошибка "не найдена")
            Title p = getTitleById(current_parent); 
            if (!p.parent_id) break; // Дошли до корня, цикла нет
            current_parent = *p.parent_id;
        }
    }
    // -------------------------

    const char* sql = "UPDATE titles SET title=?, parent_id=?, extra=? WHERE id=?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, t.title.c_str(), -1, SQLITE_TRANSIENT);
    if (t.parent_id) sqlite3_bind_int(stmt, 2, *t.parent_id); else sqlite3_bind_null(stmt, 2);
    std::string ex = t.extra.dump();
    sqlite3_bind_text(stmt, 3, ex.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, t.id);

    int rc = sqlite3_step(stmt);
    int changed = sqlite3_changes(db_);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && changed > 0;
}

bool Database::deleteTitle(int id) {
    const char* sql = "DELETE FROM titles WHERE id = ?;"; // дети удалятся сами (ON DELETE CASCADE)
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    int changed = sqlite3_changes(db_);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && changed > 0;
}

bool Database::setExtraField(int id, const std::string& key, const nlohmann::json& value) {
    if (key.empty()) throw std::runtime_error("Имя поля не может быть пустым");
    
    // Проверяем, есть ли поле в реестре
    FieldDef field = getFieldDef(key);
    if (field.name.empty())
        throw std::runtime_error("Поле '" + key + "' не зарегистрировано. Сначала создайте его: create_field " + key);
    
    // Валидация типа и границ
    if (field.type == "int") {
        if (!value.is_number_integer())
            throw std::runtime_error("Поле '" + key + "' должно быть целым числом");
        int v = value.get<int>();
        if (field.min && v < static_cast<int>(*field.min))
            throw std::runtime_error("Значение должно быть >= " + std::to_string(static_cast<int>(*field.min)));
        if (field.max && v > static_cast<int>(*field.max))
            throw std::runtime_error("Значение должно быть <= " + std::to_string(static_cast<int>(*field.max)));
    } else if (field.type == "double") {
        if (!value.is_number())
            throw std::runtime_error("Поле '" + key + "' должно быть числом");
        double v = value.get<double>();
        if (field.min && v < *field.min)
            throw std::runtime_error("Значение должно быть >= " + std::to_string(*field.min));
        if (field.max && v > *field.max)
            throw std::runtime_error("Значение должно быть <= " + std::to_string(*field.max));
    } else if (field.type == "string") {
        if (!value.is_string())
            throw std::runtime_error("Поле '" + key + "' должно быть строкой");
    } else if (field.type == "enum") {
        if (!value.is_string())
            throw std::runtime_error("Поле '" + key + "' должно быть строкой");
        std::string v = value.get<std::string>();
        if (std::find(field.options.begin(), field.options.end(), v) == field.options.end()) {
            std::string opts;
            for (size_t i = 0; i < field.options.size(); ++i) {
                if (i > 0) opts += ", ";
                opts += "'" + field.options[i] + "'";
            }
            throw std::runtime_error("Значение должно быть одним из: " + opts);
        }
    }
    
    Title t = getTitleById(id);
    t.extra[key] = value;
    return updateTitle(t);
}


bool Database::removeExtraField(int id, const std::string& key) {
    Title t = getTitleById(id);
    t.extra.erase(key);
    return updateTitle(t);
}

std::vector<std::string> Database::getAllExtraKeys() {
    const char* sql = "SELECT DISTINCT key FROM titles, json_each(titles.extra) ORDER BY key;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return {};
    std::vector<std::string> keys;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* k = sqlite3_column_text(stmt, 0);
        if (k) keys.emplace_back(reinterpret_cast<const char*>(k));
    }
    sqlite3_finalize(stmt);
    return keys;
}

// Реестр полей
void Database::createField(const FieldDef& field) {
    if (field.name.empty()) throw std::runtime_error("Имя поля не может быть пустым");
    if (field.type.empty()) throw std::runtime_error("Тип поля не может быть пустым");
    
    const char* sql = "INSERT OR REPLACE INTO fields (name, type, min, max, options) VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        throw std::runtime_error("INSERT prepare failed");
    
    sqlite3_bind_text(stmt, 1, field.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, field.type.c_str(), -1, SQLITE_TRANSIENT);
    
    if (field.min) sqlite3_bind_double(stmt, 3, *field.min);
    else sqlite3_bind_null(stmt, 3);
    
    if (field.max) sqlite3_bind_double(stmt, 4, *field.max);
    else sqlite3_bind_null(stmt, 4);
    
    if (!field.options.empty()) {
        nlohmann::json opts = field.options;
        std::string opts_str = opts.dump();
        sqlite3_bind_text(stmt, 5, opts_str.c_str(), -1, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_null(stmt, 5);
    }
    
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
        throw std::runtime_error("Failed to create field");
}

bool Database::deleteField(const std::string& name) {
    const char* sql = "DELETE FROM fields WHERE name = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT); // ИСПРАВЛЕНО
    int rc = sqlite3_step(stmt);
    int changed = sqlite3_changes(db_);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && changed > 0;
}

FieldDef Database::getFieldDef(const std::string& name) {
    const char* sql = "SELECT name, type, min, max, options FROM fields WHERE name = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        throw std::runtime_error("SELECT prepare failed");
    
    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    
    FieldDef result;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        result = readFieldFromStmt(stmt);
    }
    sqlite3_finalize(stmt);
    return result;
}

std::vector<FieldDef> Database::getAllFields() {
    const char* sql = "SELECT name, type, min, max, options FROM fields ORDER BY name;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        throw std::runtime_error("SELECT prepare failed");
    
    std::vector<FieldDef> result;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        result.push_back(readFieldFromStmt(stmt));
    }
    sqlite3_finalize(stmt);
    return result;
}
