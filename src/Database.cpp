#include "Database.h"
#include <iostream>
#include <stdexcept>


Database::Database(const std::string& db_path) {
    int rc = sqlite3_open(db_path.c_str(), &db_);
    if (rc != SQLITE_OK) {
        std::string err = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        throw std::runtime_error("Cannot open database: " + err);
    }
}

Database::~Database() {
    if (db_) {
        sqlite3_close(db_);
    }
}


void Database::initTables() {
    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS titles (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            title TEXT NOT NULL,
            parent_id INTEGER DEFAULT NULL,
            type TEXT,
            year INTEGER,
            genre TEXT,
            rating INTEGER,
            status TEXT,
            watched_at TEXT,
            extra TEXT
        );
    )";

    char* err_msg = nullptr;
    int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        std::string err = err_msg;
        sqlite3_free(err_msg);
        throw std::runtime_error("SQL error: " + err);
    }
    std::cout << "Database tables initialized successfully." << std::endl;
}

void Database::addTitle(const Title& t) {
    // Используем '?' как плейсхолдеры, чтобы SQLite сам безопасно вставил данные
    const char* sql = "INSERT INTO titles (title, parent_id, type, year, genre, rating, status, watched_at, extra) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error("Failed to prepare statement: " + std::string(sqlite3_errmsg(db_)));
    }

    // Привязываем данные. Если поля нет (nullopt), привязываем NULL
    sqlite3_bind_text(stmt, 1, t.title.c_str(), -1, SQLITE_TRANSIENT);
    
    if (t.parent_id) sqlite3_bind_int(stmt, 2, *t.parent_id); else sqlite3_bind_null(stmt, 2);
    
    if (t.type) sqlite3_bind_text(stmt, 3, t.type->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 3);
    
    if (t.year) sqlite3_bind_int(stmt, 4, *t.year); else sqlite3_bind_null(stmt, 4);
    
    if (t.genre) sqlite3_bind_text(stmt, 5, t.genre->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 5);
    
    if (t.rating) sqlite3_bind_int(stmt, 6, *t.rating); else sqlite3_bind_null(stmt, 6);
    
    if (t.status) sqlite3_bind_text(stmt, 7, t.status->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 7);
    
    if (t.watched_at) sqlite3_bind_text(stmt, 8, t.watched_at->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 8);

    // JSON превращаем в строку
    std::string extra_str = t.extra.dump();
    sqlite3_bind_text(stmt, 9, extra_str.c_str(), -1, SQLITE_TRANSIENT);

    // Выполняем
    if (sqlite3_step(stmt) != SQLITE_DONE) {
        std::string err = sqlite3_errmsg(db_);
        sqlite3_finalize(stmt);
        throw std::runtime_error("Failed to insert title: " + err);
    }
    
    sqlite3_finalize(stmt); // Очищаем память
}

std::vector<Title> Database::getAllTitles() {
    std::vector<Title> titles;
    const char* sql = "SELECT id, title, parent_id, type, year, genre, rating, status, watched_at, extra FROM titles;";
    
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error("Failed to prepare statement: " + std::string(sqlite3_errmsg(db_)));
    }

    // Проходимся по всем найденным строкам
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Title t;
        t.id = sqlite3_column_int(stmt, 0);
        
        // Безопасное чтение текста
        const unsigned char* title_text = sqlite3_column_text(stmt, 1);
        if (title_text) t.title = reinterpret_cast<const char*>(title_text);

        // Проверяем на NULL для остальных полей
        if (sqlite3_column_type(stmt, 2) != SQLITE_NULL) t.parent_id = sqlite3_column_int(stmt, 2);
        if (sqlite3_column_type(stmt, 3) != SQLITE_NULL) t.type = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        if (sqlite3_column_type(stmt, 4) != SQLITE_NULL) t.year = sqlite3_column_int(stmt, 4);
        if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) t.genre = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
        if (sqlite3_column_type(stmt, 6) != SQLITE_NULL) t.rating = sqlite3_column_int(stmt, 6);
        if (sqlite3_column_type(stmt, 7) != SQLITE_NULL) t.status = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
        if (sqlite3_column_type(stmt, 8) != SQLITE_NULL) t.watched_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
        
        if (sqlite3_column_type(stmt, 9) != SQLITE_NULL) {
            std::string extra_str = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
            if (!extra_str.empty()) {
                t.extra = nlohmann::json::parse(extra_str);
            }
        }
        
        titles.push_back(t);
    }
    
    sqlite3_finalize(stmt);
    return titles;
}

// Вспомогательная функция для чтения одной строки из результата SQL (чтобы не дублировать код)
static Title readTitleFromStmt(sqlite3_stmt* stmt) {
    Title t;
    t.id = sqlite3_column_int(stmt, 0);
    
    const unsigned char* title_text = sqlite3_column_text(stmt, 1);
    if (title_text) t.title = reinterpret_cast<const char*>(title_text);

    if (sqlite3_column_type(stmt, 2) != SQLITE_NULL) t.parent_id = sqlite3_column_int(stmt, 2);
    if (sqlite3_column_type(stmt, 3) != SQLITE_NULL) t.type = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    if (sqlite3_column_type(stmt, 4) != SQLITE_NULL) t.year = sqlite3_column_int(stmt, 4);
    if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) t.genre = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
    if (sqlite3_column_type(stmt, 6) != SQLITE_NULL) t.rating = sqlite3_column_int(stmt, 6);
    if (sqlite3_column_type(stmt, 7) != SQLITE_NULL) t.status = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
    if (sqlite3_column_type(stmt, 8) != SQLITE_NULL) t.watched_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
    
    if (sqlite3_column_type(stmt, 9) != SQLITE_NULL) {
        std::string extra_str = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
        if (!extra_str.empty()) {
            try { t.extra = nlohmann::json::parse(extra_str); } catch(...) {}
        }
    }
    return t;
}

// ... (ваши существующие методы addTitle и getAllTitles) ...

Title Database::getTitleById(int id) {
    const char* sql = "SELECT id, title, parent_id, type, year, genre, rating, status, watched_at, extra FROM titles WHERE id = ?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error("Failed to prepare statement");
    }
    
    sqlite3_bind_int(stmt, 1, id);
    Title result;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        result = readTitleFromStmt(stmt);
    }
    sqlite3_finalize(stmt);
    
    if (result.id == 0) throw std::runtime_error("Title not found");
    return result;
}

bool Database::updateTitle(const Title& t) {
    const char* sql = "UPDATE titles SET title=?, parent_id=?, type=?, year=?, genre=?, rating=?, status=?, watched_at=?, extra=? WHERE id=?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, t.title.c_str(), -1, SQLITE_TRANSIENT);
    if (t.parent_id) sqlite3_bind_int(stmt, 2, *t.parent_id); else sqlite3_bind_null(stmt, 2);
    if (t.type) sqlite3_bind_text(stmt, 3, t.type->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 3);
    if (t.year) sqlite3_bind_int(stmt, 4, *t.year); else sqlite3_bind_null(stmt, 4);
    if (t.genre) sqlite3_bind_text(stmt, 5, t.genre->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 5);
    if (t.rating) sqlite3_bind_int(stmt, 6, *t.rating); else sqlite3_bind_null(stmt, 6);
    if (t.status) sqlite3_bind_text(stmt, 7, t.status->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 7);
    if (t.watched_at) sqlite3_bind_text(stmt, 8, t.watched_at->c_str(), -1, SQLITE_TRANSIENT); else sqlite3_bind_null(stmt, 8);
    
    std::string extra_str = t.extra.dump();
    sqlite3_bind_text(stmt, 9, extra_str.c_str(), -1, SQLITE_TRANSIENT);
    
    sqlite3_bind_int(stmt, 10, t.id); // Условие WHERE id = ?

    bool success = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return success;
}

bool Database::deleteTitle(int id) {
    // Сначала каскадно удаляем всех детей (рекурсивно)
    const char* select_children = "SELECT id FROM titles WHERE parent_id = ?;";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db_, select_children, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, id);
        std::vector<int> children_ids;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            children_ids.push_back(sqlite3_column_int(stmt, 0));
        }
        sqlite3_finalize(stmt);
        
        for (int child_id : children_ids) {
            deleteTitle(child_id); // Рекурсивный вызов
        }
    }

    // Теперь удаляем саму запись
    const char* sql = "DELETE FROM titles WHERE id = ?;";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    
    sqlite3_bind_int(stmt, 1, id);
    bool success = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return success;
}

// Добавление/обновление произвольной ячейки в extra
bool Database::addExtraAttribute(int id, const std::string& key, const std::string& value) {
    try {
        Title t = getTitleById(id);
        t.extra[key] = value; // Добавляем или перезаписываем ключ в JSON
        return updateTitle(t);
    } catch (...) { return false; }
}

bool Database::removeExtraAttribute(int id, const std::string& key) {
    try {
        Title t = getTitleById(id);
        t.extra.erase(key); // Удаляем ключ из JSON
        return updateTitle(t);
    } catch (...) { return false; }
}