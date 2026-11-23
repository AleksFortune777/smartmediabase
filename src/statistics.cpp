#include "statistics.h"
#include <algorithm>
#include <numeric>
#include <map>
#include <cmath>
#include <set>

// --- Вспомогательные функции ---

// Извлечь значение поля
static std::optional<nlohmann::json> getFieldValue(const Title& t, const std::string& field) {
    // 1. Системные поля (не JSON)
    if (field == "id") return nlohmann::json(t.id);
    if (field == "title") return nlohmann::json(t.title);
    if (field == "parent_id") {
        if (t.parent_id) return nlohmann::json(*t.parent_id);
        return std::nullopt;
    }
    
    // 2. Пользовательские поля из JSON
    if (t.extra.contains(field)) {
        return t.extra[field];
    }
    return std::nullopt;
}
// Попытаться превратить JSON в число
static std::optional<double> jsonToDouble(const nlohmann::json& j) {
    if (j.is_number()) return j.get<double>();
    if (j.is_string()) {
        try { return std::stod(j.get<std::string>()); } catch (...) {}
    }
    return std::nullopt;
}

// Превратить JSON в строку (для алфавитной сортировки и моды)
static std::string jsonToString(const nlohmann::json& j) {
    if (j.is_string()) return j.get<std::string>();
    return j.dump();
}

// Оценка одного условия
static bool evaluateCondition(const Title& t, const Condition& cond) {
    auto val_opt = getFieldValue(t, cond.field_name);
    if (!val_opt) return false; // Если поля нет, условие не выполняется

    const auto& val = *val_opt;
    std::string str_val = jsonToString(val);

    switch (cond.op) {
        case CompareOp::EQ:  return str_val == cond.value;
        case CompareOp::NEQ: return str_val != cond.value;
        case CompareOp::GT:  
        case CompareOp::LT:  
        case CompareOp::GE:  
        case CompareOp::LE: {
            // Для операций сравнения нужны числа
            auto num_val = jsonToDouble(val);
            double target_num;
            try { target_num = std::stod(cond.value); } catch (...) { return false; }
            
            if (!num_val) return false;
            
            if (cond.op == CompareOp::GT) return *num_val > target_num;
            if (cond.op == CompareOp::LT) return *num_val < target_num;
            if (cond.op == CompareOp::GE) return *num_val >= target_num;
            if (cond.op == CompareOp::LE) return *num_val <= target_num;
            break;
        }
    }
    return false;
}

// --- Реализация методов StatisticsEngine ---

std::vector<Title> StatisticsEngine::filter(const std::vector<Title>& titles, 
                                            const std::vector<std::vector<Condition>>& condition_groups) {
    if (condition_groups.empty()) return titles;

    std::vector<Title> result;
    for (const auto& t : titles) {
        bool matches_any_group = false; // Это наш внешний OR

        for (const auto& group : condition_groups) {
            if (group.empty()) continue;

            bool matches_group = true; // Это наш внутренний AND
            for (const auto& cond : group) {
                if (!evaluateCondition(t, cond)) {
                    matches_group = false;
                    break; // Если хотя бы одно условие в группе не прошло, группа провалена
                }
            }

            if (matches_group) {
                matches_any_group = true;
                break; // Если хотя бы одна группа прошла, запись подходит (OR)
            }
        }

        if (matches_any_group) {
            result.push_back(t);
        }
    }
    return result;
}

std::vector<Title> StatisticsEngine::filter_hierarchy(const std::vector<Title>& all_titles, HierarchyFilter filter) {
    if (filter == HierarchyFilter::AllowAny) return all_titles;

    // Собираем ID всех записей, у которых есть дети
    std::set<int> parents;
    for (const auto& t : all_titles) {
        if (t.parent_id) {
            parents.insert(*t.parent_id);
        }
    }

    std::vector<Title> result;
    for (const auto& t : all_titles) {
        if (filter == HierarchyFilter::RootOnly) {
            if (!t.parent_id) result.push_back(t);
        } 
        else if (filter == HierarchyFilter::LeafOnly) {
            if (parents.find(t.id) == parents.end()) result.push_back(t);
        }
    }
    return result;
}

int StatisticsEngine::count(const std::vector<Title>& titles) {
    return static_cast<int>(titles.size());
}

void StatisticsEngine::sort(std::vector<Title>& titles, const std::string& field_name, SortOrder order) {
    std::sort(titles.begin(), titles.end(), [&](const Title& a, const Title& b) {
        auto val_a = getFieldValue(a, field_name);
        auto val_b = getFieldValue(b, field_name);

        // Если поля нет, отправляем в конец
        if (!val_a && !val_b) return false;
        if (!val_a) return false;
        if (!val_b) return true;

        bool is_less = false;
        
        // Если оба числа - сравниваем как числа
        auto num_a = jsonToDouble(*val_a);
        auto num_b = jsonToDouble(*val_b);
        
        if (num_a && num_b) {
            is_less = *num_a < *num_b;
        } else {
            // Иначе сравниваем как строки
            is_less = jsonToString(*val_a) < jsonToString(*val_b);
        }

        return order == SortOrder::ASC ? is_less : !is_less;
    });
}

std::optional<double> StatisticsEngine::sum(const std::vector<Title>& titles, const std::string& field_name) {
    double total = 0.0;
    bool found = false;
    for (const auto& t : titles) {
        auto val = getFieldValue(t, field_name);
        if (val) {
            if (auto num = jsonToDouble(*val)) {
                total += *num;
                found = true;
            }
        }
    }
    if (!found) return std::nullopt;
    return total;
}

std::optional<double> StatisticsEngine::average(const std::vector<Title>& titles, const std::string& field_name) {
    double total = 0.0;
    int count = 0;
    for (const auto& t : titles) {
        auto val = getFieldValue(t, field_name);
        if (val) {
            if (auto num = jsonToDouble(*val)) {
                total += *num;
                count++;
            }
        }
    }
    if (count == 0) return std::nullopt;
    return total / count;
}

std::optional<double> StatisticsEngine::median(const std::vector<Title>& titles, const std::string& field_name) {
    std::vector<double> values;
    for (const auto& t : titles) {
        auto val = getFieldValue(t, field_name);
        if (val) {
            if (auto num = jsonToDouble(*val)) {
                values.push_back(*num);
            }
        }
    }
    
    if (values.empty()) return std::nullopt;
    
    std::sort(values.begin(), values.end());
    size_t n = values.size();
    if (n % 2 == 0) {
        return (values[n / 2 - 1] + values[n / 2]) / 2.0;
    } else {
        return values[n / 2];
    }
}

std::optional<std::string> StatisticsEngine::mode(const std::vector<Title>& titles, const std::string& field_name) {
    std::map<std::string, int> frequencies;
    for (const auto& t : titles) {
        auto val = getFieldValue(t, field_name);
        if (val) {
            frequencies[jsonToString(*val)]++;
        }
    }

    if (frequencies.empty()) return std::nullopt;

    std::string best_mode;
    int max_count = 0;
    for (const auto& [val, count] : frequencies) {
        if (count > max_count) {
            max_count = count;
            best_mode = val;
        }
    }
    return best_mode;
}

std::map<std::string, int> StatisticsEngine::distribution(const std::vector<Title>& titles, const std::string& field_name) {
    std::map<std::string, int> dist;
    for (const auto& t : titles) {
        auto val = getFieldValue(t, field_name);
        if (val) {
            dist[jsonToString(*val)]++;
        }
    }
    return dist;
}