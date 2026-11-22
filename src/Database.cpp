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