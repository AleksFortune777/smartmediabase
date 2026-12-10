#pragma once
#include <vector>
#include <string>
#include <map>
#include <optional>
#include "Models.h"

// Операторы сравнения для условий
enum class CompareOp {
    EQ,  // ==
    NEQ, // !=
    GT,  // > (только для чисел)
    LT,  // < (только для чисел)
    GE,  // >= (только для чисел)
    LE   // <= (только для чисел)
};

// Условие для фильтрации
struct Condition {
    std::string field_name;
    CompareOp op;
    std::string value;
};

// Направление сортировки
enum class SortOrder {
    ASC,
    DESC
};

enum class HierarchyFilter {
    AllowAny,
    RootOnly,
    LeafOnly
};

// Наш класс-движок статистики
class StatisticsEngine {
public:
    // 1. Отбор по иерархии
    static std::vector<Title> filter_hierarchy(const std::vector<Title>& all_titles, HierarchyFilter filter);
    // 2. Фильтрация (IF)
    // Принимает группы условий. Внутри группы - AND. Между группами - OR.
    static std::vector<Title> filter(const std::vector<Title>& titles, 
                                     const std::vector<std::vector<Condition>>& condition_groups);

    // 3. Подсчет (Count)
    static int count(const std::vector<Title>& titles, const std::string& field_name = "*");

    // 4. Сортировка
    static void sort(std::vector<Title>& titles, 
                     const std::string& field_name, 
                     SortOrder order);

    // 5. Агрегации для чисел (int/double)
    // Возвращают nullopt, если нет числовых данных
    static std::optional<double> sum(const std::vector<Title>& titles, const std::string& field_name);
    static std::optional<double> average(const std::vector<Title>& titles, const std::string& field_name);
    static std::optional<double> median(const std::vector<Title>& titles, const std::string& field_name);
    
    // Мода может быть любого типа, возвращаем строковое представление самого частого значения
    static std::optional<std::string> mode(const std::vector<Title>& titles, const std::string& field_name);

    // 6. Распределение (для гистограмм)
    // Возвращает словарь: "Значение" -> "Количество"
    static std::map<std::string, int> distribution(const std::vector<Title>& titles, const std::string& field_name);
};