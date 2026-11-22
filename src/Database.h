#pragma once
#include <string>
#include <vector>
#include <sqlite3.h>
#include "Models.h"

class Database {
public:
    Database(const std::string& db_path);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void initTables();
    
    // CRUD операции
    void addTitle(const Title& t);               // Добавить запись
    std::vector<Title> getAllTitles();           // Получить все записи
    Title getTitleById(int id);                  // Получить одну запись
    bool updateTitle(const Title& t);            // Обновить запись
    bool deleteTitle(int id);                    // Удалить запись (и её потомков)

    // Работа с опциональными ячейками (JSON)
    bool addExtraAttribute(int id, const std::string& key, const std::string& value);
    bool removeExtraAttribute(int id, const std::string& key);

private:
    sqlite3* db_ = nullptr;
};