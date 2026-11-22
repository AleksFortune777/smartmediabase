#pragma once
#include <string>
#include <optional>
#include <vector>
#include <nlohmann/json.hpp>

struct Title {
    int id = 0;                                      // идентификатор
    std::string title;                               // название (единственное обязательное поле)
    std::optional<int> parent_id;                    // указатель на родительскую запись
    nlohmann::json extra = nlohmann::json::object(); // пользовательские поля

    // Удобное чтение полей из JSON(различные getter-ы)
    std::optional<std::string> getString(const std::string& key) const {
        auto it = extra.find(key);
        if (it != extra.end() && it->is_string()) return it->get<std::string>();
        return std::nullopt;
    }
    std::optional<int> getInt(const std::string& key) const {
        auto it = extra.find(key);
        if (it != extra.end() && it->is_number_integer()) return it->get<int>();
        return std::nullopt;
    }

    std::optional<double> getDouble(const std::string& key) const {
        auto it = extra.find(key);
        if (it != extra.end() && it->is_number()) return it->get<double>();
        return std::nullopt;
    }
};

struct FieldDef {
    std::string name;                    // имя поля (например, "rating")
    std::string type;                    // "int", "double", "string", "enum"
    std::optional<double> min;           // для чисел: минимальное значение
    std::optional<double> max;           // для чисел: максимальное значение
    std::vector<std::string> options;    // для enum: список допустимых значений
};