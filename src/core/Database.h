#pragma once
#include <string>
#include <vector>
#include <sqlite3.h>
#include "Models.h"

class Database {
public:
    explicit Database(const std::string& db_path);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void initTables();

    // CRUD
    int  addTitle(const Title& t);
    std::vector<Title> getAllTitles();
    Title getTitleById(int id);
    bool updateTitle(const Title& t);
    bool deleteTitle(int id);

    // Поля в JSON
    bool setExtraField(int id, const std::string& key, const FieldValue& value);
    void validateFieldValue(const FieldDef& field, const FieldValue& value) const;
    bool removeExtraField(int id, const std::string& key);
    std::vector<std::string> getAllExtraKeys();

    // Реестр полей
    void createField(const FieldDef& field);           // создать описание поля
    bool deleteField(const std::string& name);         // удалить описание поля
    FieldDef getFieldDef(const std::string& name);     // получить описание по имени
    std::vector<FieldDef> getAllFields();              // получить все описания полей

private:
    sqlite3* db_ = nullptr;
};


