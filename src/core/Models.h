#pragma once
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

using FieldValue = std::variant<int, double, std::string>;

// Универсальные хелперы для работы с FieldValue
inline std::string fieldValueToString(const FieldValue& v) {
    if (const auto* s = std::get_if<std::string>(&v)) return *s;
    if (const auto* i = std::get_if<int>(&v)) return std::to_string(*i);
    if (const auto* d = std::get_if<double>(&v)) {
        std::ostringstream oss;
        oss << *d;
        return oss.str();
    }
    return "";
}

inline std::optional<double> fieldValueToDouble(const FieldValue& v) {
    if (const auto* d = std::get_if<double>(&v)) return *d;
    if (const auto* i = std::get_if<int>(&v)) return static_cast<double>(*i);
    return std::nullopt;
}


struct Title {
    int id = 0;                                  // идентификатор
    std::string title;                           // название (единственное обязательное поле)
    std::optional<int> parent_id;                // указатель на родительскую запись
    std::map<std::string, FieldValue> extra;     // пользовательские поля

    std::optional<std::string> getString(const std::string& key) const {
        auto it = extra.find(key);
        if (it != extra.end()) {
            if (const auto* p = std::get_if<std::string>(&it->second)) return *p;
        }
        return std::nullopt;
    }

    std::optional<int> getInt(const std::string& key) const {
        auto it = extra.find(key);
        if (it != extra.end()) {
            if (const auto* p = std::get_if<int>(&it->second)) return *p;
        }
        return std::nullopt;
    }

    std::optional<double> getDouble(const std::string& key) const {
        auto it = extra.find(key);
        if (it != extra.end()) {
            return fieldValueToDouble(it->second);
        }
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
