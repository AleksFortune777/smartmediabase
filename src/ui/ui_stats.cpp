#include "ui/ui_stats.h"
#include "ui/ui_state.h"
#include "core/Models.h"
#include "core/statistics.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace ftxui;

namespace {

enum class StatsMode {
    Selector,
    Overview,
    Analyze,
    Distribution,
};

enum class AnalyzeZone {
    Field,
    Conditions,
    Metric,
};

struct ConditionEntry {
    Condition cond;
    bool new_or_group = false; // false = и, true = или
    std::string display;
};

struct StatsScreenState {
    StatsMode mode = StatsMode::Selector;

    std::vector<std::string> selector_labels = {
        "1. Общая статистика",
        "2. Анализировать данные",
        "3. Построить распределение",
    };
    int selector_index = 0;

    std::vector<Title> titles;
    std::vector<FieldDef> all_fields;
    std::vector<FieldDef> dist_fields;

    // Режим "Анализировать данные"
    AnalyzeZone zone = AnalyzeZone::Field;
    int field_idx = 0;
    int metric_idx = 0;
    int hierarchy_idx = 0;

    std::vector<std::string> metrics = {"count", "sum", "avg", "median", "mode", "all"};
    std::vector<HierarchyFilter> hierarchies = {
        HierarchyFilter::AllowAny,
        HierarchyFilter::RootOnly,
        HierarchyFilter::LeafOnly,
    };
    std::vector<std::string> hierarchy_labels = {
        "все записи",
        "главные записи",
        "подзаписи",
    };

    std::vector<ConditionEntry> conditions;
    int cond_idx = 0;
    bool pending_or = false;
    bool editing_cond = false;
    std::string cond_input_buf;
    std::string cond_error;

    // Режим "Построить распределение"
    int dist_idx = 0;
};

std::string trimCopy(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string formatNum(double v) {
    if (std::fabs(v - std::round(v)) < 1e-9) {
        return std::to_string(static_cast<long long>(std::round(v)));
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << v;
    return oss.str();
}

std::string opToSymbol(CompareOp op) {
    switch (op) {
        case CompareOp::EQ:  return "==";
        case CompareOp::NEQ: return "!=";
        case CompareOp::GT:  return ">";
        case CompareOp::LT:  return "<";
        case CompareOp::GE:  return ">=";
        case CompareOp::LE:  return "<=";
    }
    return "==";
}

bool parseCondition(const std::string& raw, Condition& out) {
    const std::string expr = trimCopy(raw);
    if (expr.empty()) return false;

    const std::vector<std::pair<std::string, CompareOp>> ops = {
        {"==", CompareOp::EQ},
        {"!=", CompareOp::NEQ},
        {">=", CompareOp::GE},
        {"<=", CompareOp::LE},
        {">",  CompareOp::GT},
        {"<",  CompareOp::LT},
    };

    for (const auto& [tok, op] : ops) {
        const size_t pos = expr.find(tok);
        if (pos == std::string::npos) continue;
        const std::string f = trimCopy(expr.substr(0, pos));
        const std::string v = trimCopy(expr.substr(pos + tok.size()));
        if (f.empty() || v.empty()) return false;
        out.field_name = f;
        out.op = op;
        out.value = v;
        return true;
    }
    return false;
}

std::vector<std::vector<Condition>> makeConditionGroups(const std::vector<ConditionEntry>& items) {
    std::vector<std::vector<Condition>> groups;
    for (const auto& item : items) {
        if (groups.empty() || item.new_or_group) {
            groups.push_back({item.cond});
        } else {
            groups.back().push_back(item.cond);
        }
    }
    return groups;
}

void reloadStatsData(AppContext& ctx, const std::shared_ptr<StatsScreenState>& st) {
    st->titles.clear();
    st->all_fields.clear();
    st->dist_fields.clear();

    try {
        st->titles = ctx.db().getAllTitles();
        const auto defs = ctx.db().getAllFields();

        std::set<std::string> known;
        for (const auto& fd : defs) {
            known.insert(fd.name);
            st->all_fields.push_back(fd);

            const bool is_enum = (fd.type == "enum" && !fd.options.empty());
            const bool is_bounded_int =
                (fd.type == "int" && fd.min.has_value() && fd.max.has_value() && *fd.min <= *fd.max);
            if (is_enum || is_bounded_int) {
                st->dist_fields.push_back(fd);
            }
        }

        for (const auto& t : st->titles) {
            if (!t.extra.is_object()) continue;
            for (auto it = t.extra.begin(); it != t.extra.end(); ++it) {
                if (known.count(it.key())) continue;
                known.insert(it.key());
                FieldDef fd;
                fd.name = it.key();
                if (it.value().is_number_integer()) fd.type = "int";
                else if (it.value().is_number()) fd.type = "double";
                else fd.type = "string";
                st->all_fields.push_back(fd);
            }
        }

        if (!st->all_fields.empty()) {
            st->field_idx = std::clamp(st->field_idx, 0, static_cast<int>(st->all_fields.size()) - 1);
        } else {
            st->field_idx = 0;
        }

        if (!st->dist_fields.empty()) {
            st->dist_idx = std::clamp(st->dist_idx, 0, static_cast<int>(st->dist_fields.size()) - 1);
        } else {
            st->dist_idx = 0;
        }
    } catch (const std::exception& e) {
        ctx.setStatus(std::string("Ошибка загрузки: ") + e.what(), true);
    }
}

Element renderOverview(const std::shared_ptr<StatsScreenState>& st) {
    const int total = StatisticsEngine::count(st->titles);
    const int roots = StatisticsEngine::count(
        StatisticsEngine::filter_hierarchy(st->titles, HierarchyFilter::RootOnly));
    const int leaves = StatisticsEngine::count(
        StatisticsEngine::filter_hierarchy(st->titles, HierarchyFilter::LeafOnly));

    auto avg_rating = StatisticsEngine::average(st->titles, "rating");
    auto mode_rating = StatisticsEngine::mode(st->titles, "rating");
    auto status_dist = StatisticsEngine::distribution(st->titles, "status");
    auto year_dist = StatisticsEngine::distribution(st->titles, "year");

    std::string status_str = "нет данных";
    if (!status_dist.empty()) {
        status_str.clear();
        for (const auto& [k, c] : status_dist) {
            if (!status_str.empty()) status_str += ", ";
            status_str += k + ": " + std::to_string(c);
        }
    }

    std::string year_str = "нет данных";
    if (!year_dist.empty()) {
        year_str = year_dist.begin()->first + ".." + year_dist.rbegin()->first;
    }

    Element general_box = vbox({
        text(" ОСНОВНЫЕ ПОКАЗАТЕЛИ ") | bold | color(Color::Cyan),
        separator(),
        hbox({text("Всего записей: ") | size(WIDTH, EQUAL, 22), text(std::to_string(total)) | bold}),
        hbox({text("Главные записи: ") | size(WIDTH, EQUAL, 22), text(std::to_string(roots))}),
        hbox({text("Подзаписи: ") | size(WIDTH, EQUAL, 22), text(std::to_string(leaves))}),
        hbox({text("Полей в базе: ") | size(WIDTH, EQUAL, 22), text(std::to_string(st->all_fields.size()))}),
    }) | border | flex;

    Element basic_box = vbox({
        text(" БАЗОВЫЕ ПОЛЯ ") | bold | color(Color::Yellow),
        separator(),
        hbox({
            text("Рейтинг: ") | bold | size(WIDTH, EQUAL, 12),
            text(avg_rating
                     ? ("среднее " + formatNum(*avg_rating) +
                        (mode_rating ? (", чаще всего " + *mode_rating) : ""))
                     : std::string("нет данных")) |
                flex,
        }),
        hbox({
            text("Статус:  ") | bold | size(WIDTH, EQUAL, 12),
            text(status_str) | flex,
        }),
        hbox({
            text("Годы:    ") | bold | size(WIDTH, EQUAL, 12),
            text(year_str) | flex,
        }),
    }) | border | flex;

    return vbox({
        text(" 1. ОБЩАЯ СТАТИСТИКА ") | bold | color(Color::Green),
        separator(),
        general_box,
        basic_box,
        text(" [Esc] назад к выбору раздела ") | dim,
    }) | flex;
}

Element renderAnalyze(const std::shared_ptr<StatsScreenState>& st, const Component& cond_input) {
    if (st->all_fields.empty()) {
        return vbox({
            text(" 2. АНАЛИЗИРОВАТЬ ДАННЫЕ ") | bold | color(Color::Green),
            separator(),
            text("Нет полей для анализа.") | dim,
            text(" [Esc] назад ") | dim,
        }) | flex;
    }

    const auto& fd = st->all_fields[static_cast<size_t>(st->field_idx)];
    const std::string& metric = st->metrics[static_cast<size_t>(st->metric_idx)];
    const HierarchyFilter h_filter = st->hierarchies[static_cast<size_t>(st->hierarchy_idx)];
    const std::string& h_label = st->hierarchy_labels[static_cast<size_t>(st->hierarchy_idx)];

    std::vector<Title> filtered = StatisticsEngine::filter_hierarchy(st->titles, h_filter);
    if (!st->conditions.empty()) {
        filtered = StatisticsEngine::filter(filtered, makeConditionGroups(st->conditions));
    }

    auto evalMetric = [&](const std::string& m) -> std::string {
        if (m == "count") return std::to_string(StatisticsEngine::count(filtered));
        if (m == "sum") {
            auto r = StatisticsEngine::sum(filtered, fd.name);
            return r ? formatNum(*r) : "нет числовых данных";
        }
        if (m == "avg") {
            auto r = StatisticsEngine::average(filtered, fd.name);
            return r ? formatNum(*r) : "нет числовых данных";
        }
        if (m == "median") {
            auto r = StatisticsEngine::median(filtered, fd.name);
            return r ? formatNum(*r) : "нет числовых данных";
        }
        if (m == "mode") {
            auto r = StatisticsEngine::mode(filtered, fd.name);
            return r ? *r : "нет данных";
        }
        return "—";
    };

    const bool z_field = (st->zone == AnalyzeZone::Field);
    const bool z_cond = (st->zone == AnalyzeZone::Conditions);
    const bool z_metric = (st->zone == AnalyzeZone::Metric);

    Element field_box = vbox({
        text(z_field ? " > 1. ПОЛЕ " : "   1. ПОЛЕ ") | bold | color(z_field ? Color::Cyan : Color::GrayDark),
        separator(),
        text("< " + fd.name + " >") | bold | color(Color::Yellow),
        text("Выборка: " + h_label + " ([H] сменить)") | dim,
        text("[←/→] выбрать поле") | dim,
    }) | border | flex;

    Element metric_box = vbox({
        text(z_metric ? " > 3. СТАТИСТИКА " : "   3. СТАТИСТИКА ") | bold | color(z_metric ? Color::Cyan : Color::GrayDark),
        separator(),
        text("< " + metric + " >") | bold | color(Color::Green),
        text("count / sum / avg / median / mode / all") | dim,
        text("[←/→] выбрать расчёт") | dim,
    }) | border | flex;

    std::vector<Element> cond_lines;
    if (st->conditions.empty()) {
        cond_lines.push_back(text("Условий нет — учитываются все записи выбранной выборки.") | dim);
    } else {
        for (size_t i = 0; i < st->conditions.size(); ++i) {
            const bool sel = (static_cast<int>(i) == st->cond_idx);
            const std::string conn = (i == 0) ? "Если " : (st->conditions[i].new_or_group ? "Или  " : "И    ");
            Element row = text((sel ? "> " : "  ") + conn + st->conditions[i].display);
            if (sel) row = row | bold | (z_cond ? inverted : color(Color::Green));
            cond_lines.push_back(row);
        }
    }

    if (st->editing_cond) {
        cond_lines.push_back(hbox({
            text(st->pending_or ? "Или: " : "И:   ") | bold | color(Color::Cyan),
            cond_input->Render() | flex,
        }));
    } else {
        cond_lines.push_back(text("[A] добавить (И) | [O] добавить (ИЛИ) | [X/Del] удалить выбранное") | dim);
    }
    if (!st->cond_error.empty()) {
        cond_lines.push_back(text(st->cond_error) | color(Color::Red));
    }

    Element cond_box = vbox({
        text(z_cond ? " > 2. УСЛОВИЯ " : "   2. УСЛОВИЯ ") | bold | color(z_cond ? Color::Cyan : Color::GrayDark),
        separator(),
        vbox(std::move(cond_lines)),
    }) | border;

    std::vector<Element> out_lines;
    out_lines.push_back(text("Подходящих записей: " + std::to_string(filtered.size())) | bold);
    if (metric == "all") {
        for (const auto& m : st->metrics) {
            if (m == "all") continue;
            out_lines.push_back(hbox({
                text("  " + m + ": ") | bold | size(WIDTH, EQUAL, 10),
                text(evalMetric(m)) | color(Color::Cyan),
            }));
        }
    } else {
        out_lines.push_back(hbox({
            text("  " + metric + " (" + fd.name + "): ") | bold | size(WIDTH, EQUAL, 24),
            text(evalMetric(metric)) | bold | color(Color::Green),
        }));
    }

    return vbox({
        text(" 2. АНАЛИЗИРОВАТЬ ДАННЫЕ ") | bold | color(Color::Green),
        separator(),
        hbox({field_box, metric_box}),
        cond_box,
        vbox({
            text(" РЕЗУЛЬТАТ ") | bold | color(Color::Yellow),
            separator(),
            vbox(std::move(out_lines)),
        }) | border | flex,
        text(" [Tab] переключить блок | [H] выборка записей | [Esc] назад ") | dim,
    }) | flex;
}

Element renderDistribution(const std::shared_ptr<StatsScreenState>& st) {
    if (st->dist_fields.empty()) {
        return vbox({
            text(" 3. ПОСТРОИТЬ РАСПРЕДЕЛЕНИЕ ") | bold | color(Color::Green),
            separator(),
            text("Нет подходящих полей для гистограммы (нужны поля с выбором вариантов или числовым диапазоном).") | dim,
            text(" [Esc] назад ") | dim,
        }) | flex;
    }

    const auto& fd = st->dist_fields[static_cast<size_t>(st->dist_idx)];
    const std::map<std::string, int> dist = StatisticsEngine::distribution(st->titles, fd.name);

    struct BarItem {
        std::string label;
        int count = 0;
    };
    std::vector<BarItem> items;
    int total = 0;

    if (fd.type == "enum") {
        for (const auto& opt : fd.options) {
            auto it = dist.find(opt);
            const int c = (it != dist.end()) ? it->second : 0;
            items.push_back({opt, c});
            total += c;
        }
    } else if (fd.type == "int" && fd.min && fd.max) {
        const int lo = static_cast<int>(std::floor(*fd.min));
        const int hi = static_cast<int>(std::floor(*fd.max));
        for (int v = lo; v <= hi; ++v) {
            auto it = dist.find(std::to_string(v));
            const int c = (it != dist.end()) ? it->second : 0;
            items.push_back({std::to_string(v), c});
            total += c;
        }
    }

    int max_c = 0;
    for (const auto& it : items) max_c = std::max(max_c, it.count);

    const int bar_w = 24;
    std::vector<Element> bars;
    for (const auto& it : items) {
        const double ratio = (max_c > 0) ? static_cast<double>(it.count) / static_cast<double>(max_c) : 0.0;
        const double pct = (total > 0) ? (100.0 * static_cast<double>(it.count)) / static_cast<double>(total) : 0.0;
        int fill = static_cast<int>(std::round(ratio * bar_w));
        if (it.count > 0 && fill == 0) fill = 1;
        fill = std::clamp(fill, 0, bar_w);

        bars.push_back(hbox({
            text(it.label) | size(WIDTH, EQUAL, 16),
            text(" [" + std::string(static_cast<size_t>(fill), '#') +
                 std::string(static_cast<size_t>(bar_w - fill), '.') + "] ") | color(Color::Cyan),
            text(std::to_string(it.count) + " (" + formatNum(pct) + "%)") | bold,
        }));
    }

    return vbox({
        text(" 3. ПОСТРОИТЬ РАСПРЕДЕЛЕНИЕ ") | bold | color(Color::Green),
        separator(),
        text("< " + fd.name + " >   [←/→] сменить поле") | bold | color(Color::Yellow),
        separator(),
        vbox(std::move(bars)) | vscroll_indicator | frame | flex,
        text(" [Esc] назад ") | dim,
    }) | flex;
}

} // namespace

Component CreateStatsScreen(AppContext& ctx) {
    auto state = std::make_shared<StatsScreenState>();
    reloadStatsData(ctx, state);

    auto selector = Menu(&state->selector_labels, &state->selector_index);

    InputOption cond_opt;
    cond_opt.on_enter = [state] {
        const std::string raw = trimCopy(state->cond_input_buf);
        if (raw.empty()) {
            state->editing_cond = false;
            state->cond_error.clear();
            return;
        }
        Condition c;
        if (!parseCondition(raw, c)) {
            state->cond_error = "Формат: поле==знач, поле!=знач, поле>=число, поле<=число, поле>число, поле<число";
            return;
        }
        ConditionEntry entry;
        entry.cond = c;
        entry.new_or_group = state->conditions.empty() ? false : state->pending_or;
        entry.display = c.field_name + " " + opToSymbol(c.op) + " " + c.value;
        state->conditions.push_back(entry);
        state->cond_idx = static_cast<int>(state->conditions.size()) - 1;
        state->cond_input_buf.clear();
        state->cond_error.clear();
        state->editing_cond = false;
    };
    auto cond_input = Input(&state->cond_input_buf, "например: rating>=8 или status==Просмотрено", cond_opt);

    auto container = Container::Vertical({selector, cond_input});

    auto wrapped = CatchEvent(container, [&ctx, state, selector, cond_input](Event event) {
        if (state->mode == StatsMode::Selector) {
            if (event == Event::Return) {
                if (state->selector_index == 0) state->mode = StatsMode::Overview;
                else if (state->selector_index == 1) state->mode = StatsMode::Analyze;
                else state->mode = StatsMode::Distribution;
                reloadStatsData(ctx, state);
                return true;
            }
            if (event == Event::Character('1')) { state->mode = StatsMode::Overview; reloadStatsData(ctx, state); return true; }
            if (event == Event::Character('2')) { state->mode = StatsMode::Analyze; reloadStatsData(ctx, state); return true; }
            if (event == Event::Character('3')) { state->mode = StatsMode::Distribution; reloadStatsData(ctx, state); return true; }
            return selector->OnEvent(event);
        }

        if (state->mode == StatsMode::Analyze && state->editing_cond) {
            if (event == Event::Escape) {
                state->editing_cond = false;
                state->cond_error.clear();
                return true;
            }
            return cond_input->OnEvent(event);
        }

        if (event == Event::Escape) {
            state->mode = StatsMode::Selector;
            state->editing_cond = false;
            state->cond_error.clear();
            return true;
        }

        if (state->mode == StatsMode::Analyze) {
            if (event == Event::Tab) {
                if (state->zone == AnalyzeZone::Field) state->zone = AnalyzeZone::Conditions;
                else if (state->zone == AnalyzeZone::Conditions) state->zone = AnalyzeZone::Metric;
                else state->zone = AnalyzeZone::Field;
                return true;
            }
            if (event == Event::Character('h') || event == Event::Character('H')) {
                state->hierarchy_idx = (state->hierarchy_idx + 1) % static_cast<int>(state->hierarchies.size());
                return true;
            }
            if (event == Event::Character('a') || event == Event::Character('A')) {
                state->zone = AnalyzeZone::Conditions;
                state->pending_or = false;
                state->editing_cond = true;
                state->cond_error.clear();
                cond_input->TakeFocus();
                return true;
            }
            if (event == Event::Character('o') || event == Event::Character('O')) {
                state->zone = AnalyzeZone::Conditions;
                state->pending_or = true;
                state->editing_cond = true;
                state->cond_error.clear();
                cond_input->TakeFocus();
                return true;
            }

            if (state->zone == AnalyzeZone::Field && !state->all_fields.empty()) {
                const int n = static_cast<int>(state->all_fields.size());
                if (event == Event::ArrowLeft) { state->field_idx = (state->field_idx - 1 + n) % n; return true; }
                if (event == Event::ArrowRight) { state->field_idx = (state->field_idx + 1) % n; return true; }
            } else if (state->zone == AnalyzeZone::Conditions && !state->conditions.empty()) {
                const int n = static_cast<int>(state->conditions.size());
                if (event == Event::ArrowDown) { state->cond_idx = (state->cond_idx + 1) % n; return true; }
                if (event == Event::ArrowUp) { state->cond_idx = (state->cond_idx - 1 + n) % n; return true; }
                if (event == Event::Character('x') || event == Event::Character('X') || event == Event::Delete) {
                    state->conditions.erase(state->conditions.begin() + state->cond_idx);
                    if (state->conditions.empty()) state->cond_idx = 0;
                    else {
                        state->cond_idx = std::clamp(state->cond_idx, 0, static_cast<int>(state->conditions.size()) - 1);
                        state->conditions.front().new_or_group = false;
                    }
                    return true;
                }
            } else if (state->zone == AnalyzeZone::Metric) {
                const int n = static_cast<int>(state->metrics.size());
                if (event == Event::ArrowLeft) { state->metric_idx = (state->metric_idx - 1 + n) % n; return true; }
                if (event == Event::ArrowRight) { state->metric_idx = (state->metric_idx + 1) % n; return true; }
            }
            return true;
        }

        if (state->mode == StatsMode::Distribution && !state->dist_fields.empty()) {
            const int n = static_cast<int>(state->dist_fields.size());
            if (event == Event::ArrowLeft) { state->dist_idx = (state->dist_idx - 1 + n) % n; return true; }
            if (event == Event::ArrowRight) { state->dist_idx = (state->dist_idx + 1) % n; return true; }
            return true;
        }

        return false;
    });

    return Renderer(wrapped, [&ctx, state, selector, cond_input] {
        reloadStatsData(ctx, state);

        if (state->mode == StatsMode::Selector) {
            return vbox({
                text(" СТАТИСТИКА ") | bold | color(Color::Yellow),
                separator(),
                selector->Render() | flex,
                separator(),
                text(" [↑/↓] выбор | [Enter или 1/2/3] открыть | [Esc] в меню ") | dim,
            }) | border;
        }

        Element body;
        if (state->mode == StatsMode::Overview) body = renderOverview(state);
        else if (state->mode == StatsMode::Analyze) body = renderAnalyze(state, cond_input);
        else body = renderDistribution(state);

        return vbox({body}) | border;
    });
}