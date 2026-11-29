#include "ui/ui_database.h"
#include "ui/ui_state.h"
#include "core/Models.h"
#include "core/statistics.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace ftxui;

namespace {

struct FlatTreeItem {
    int id = 0;
    int depth = 0;
    bool has_children = false;
    bool is_collapsed = false;
    std::string label;
};

struct DatabaseScreenState {
    std::string search_query;
    std::set<int> collapsed_ids;
    std::vector<Title> titles_cache;
    std::vector<FlatTreeItem> visible_items;
    std::vector<std::string> menu_labels;
    std::vector<std::string> sort_fields = {"id", "title"};
    size_t sort_field_idx = 0;
    SortOrder sort_order = SortOrder::ASC;
    int selected_index = 0;
};

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string normalizeSortField(const std::string& field) {
    if (field == "name") {
        return "title";
    }
    return field;
}

void clampSelectedIndex(const std::shared_ptr<DatabaseScreenState>& st) {
    if (st->visible_items.empty()) {
        st->selected_index = 0;
        return;
    }
    if (st->selected_index < 0) {
        st->selected_index = 0;
    } else if (st->selected_index >= static_cast<int>(st->visible_items.size())) {
        st->selected_index = static_cast<int>(st->visible_items.size()) - 1;
    }
}

void refreshSortFields(AppContext& ctx, const std::shared_ptr<DatabaseScreenState>& st) {
    const std::string current_field =
        st->sort_field_idx < st->sort_fields.size() ? st->sort_fields[st->sort_field_idx] : "id";

    std::vector<std::string> fields = {"id", "title"};
    std::set<std::string> seen = {"id", "title"};

    try {
        for (const auto& f : ctx.db().getAllFields()) {
            if (!f.name.empty() && seen.insert(f.name).second) {
                fields.push_back(f.name);
            }
        }
        for (const auto& k : ctx.db().getAllExtraKeys()) {
            if (!k.empty() && seen.insert(k).second) {
                fields.push_back(k);
            }
        }
    } catch (...) {
        // Оставляем базовый список при ошибке чтения схемы
    }

    st->sort_fields = std::move(fields);
    st->sort_field_idx = 0;
    for (size_t i = 0; i < st->sort_fields.size(); ++i) {
        if (st->sort_fields[i] == current_field) {
            st->sort_field_idx = i;
            break;
        }
    }
}

bool containsQuery(const Title& t, const std::string& query_lower) {
    if (query_lower.empty()) {
        return true;
    }
    return toLowerAscii(t.title).find(query_lower) != std::string::npos;
}

std::string formatTitleLine(const Title& t, int depth, bool has_children, bool is_collapsed) {
    std::string indent(static_cast<size_t>(depth) * 2, ' ');
    std::string marker;
    if (has_children) {
        marker = is_collapsed ? "[+] " : "[-] ";
    } else {
        marker = "  * ";
    }

    std::string line = indent + marker + t.title;
    if (auto y = t.getInt("year")) {
        line += " (" + std::to_string(*y) + ")";
    }
    if (auto r = t.getInt("rating")) {
        line += " [" + std::to_string(*r) + "/10]";
    }
    return line;
}

void rebuildTree(AppContext& ctx, const std::shared_ptr<DatabaseScreenState>& st) {
    const int prev_selected_id =
        (!st->visible_items.empty() && st->selected_index >= 0 &&
         st->selected_index < static_cast<int>(st->visible_items.size()))
            ? st->visible_items[static_cast<size_t>(st->selected_index)].id
            : 0;

    st->titles_cache.clear();
    st->visible_items.clear();
    st->menu_labels.clear();

    refreshSortFields(ctx, st);

    try {
        st->titles_cache = ctx.db().getAllTitles();
    } catch (const std::exception& e) {
        ctx.setStatus(std::string("Ошибка загрузки базы: ") + e.what(), true);
        st->selected_index = 0;
        return;
    }

    if (st->titles_cache.empty()) {
        st->selected_index = 0;
        return;
    }

    const std::string query_lower = toLowerAscii(st->search_query);
    const bool has_search = !query_lower.empty();

    std::map<int, const Title*> by_id;
    std::map<int, std::vector<int>> all_children_ids;
    for (const auto& t : st->titles_cache) {
        by_id[t.id] = &t;
        if (t.parent_id) {
            all_children_ids[*t.parent_id].push_back(t.id);
        }
    }

    std::set<int> included_ids;
    if (!has_search) {
        for (const auto& t : st->titles_cache) {
            included_ids.insert(t.id);
        }
    } else {
        std::function<void(int)> addDescendants = [&](int node_id) {
            auto ch_it = all_children_ids.find(node_id);
            if (ch_it == all_children_ids.end()) {
                return;
            }
            for (int child_id : ch_it->second) {
                if (included_ids.insert(child_id).second) {
                    addDescendants(child_id);
                }
            }
        };

        for (const auto& t : st->titles_cache) {
            if (containsQuery(t, query_lower)) {
                included_ids.insert(t.id);

                // Включаем всех потомков найденной записи (например, части франшизы)
                addDescendants(t.id);

                // Включаем предков, чтобы сохранить путь в дереве
                int cur_parent = t.parent_id.value_or(-1);
                std::set<int> visited;
                while (cur_parent != -1 && visited.insert(cur_parent).second) {
                    auto it = by_id.find(cur_parent);
                    if (it == by_id.end()) {
                        break;
                    }
                    included_ids.insert(cur_parent);
                    cur_parent = it->second->parent_id.value_or(-1);
                }
            }
        }
    }

    if (included_ids.empty()) {
        st->selected_index = 0;
        return;
    }

    std::map<int, std::vector<int>> children_ids_map;
    std::vector<Title> root_titles;

    for (const auto& t : st->titles_cache) {
        if (!included_ids.count(t.id)) {
            continue;
        }
        if (t.parent_id && included_ids.count(*t.parent_id)) {
            children_ids_map[*t.parent_id].push_back(t.id);
        } else {
            root_titles.push_back(t);
        }
    }

    const std::string sort_field =
        st->sort_field_idx < st->sort_fields.size() ? st->sort_fields[st->sort_field_idx] : "id";
    StatisticsEngine::sort(root_titles, normalizeSortField(sort_field), st->sort_order);

    std::set<int> active_path;
    std::function<void(int, int)> dfs = [&](int node_id, int depth) {
        auto node_it = by_id.find(node_id);
        if (node_it == by_id.end() || !active_path.insert(node_id).second) {
            return;
        }
        const Title* node = node_it->second;

        auto ch_it = children_ids_map.find(node_id);
        const bool has_children = (ch_it != children_ids_map.end() && !ch_it->second.empty());
        const bool is_collapsed = !has_search && has_children && (st->collapsed_ids.count(node_id) > 0);

        FlatTreeItem item;
        item.id = node->id;
        item.depth = depth;
        item.has_children = has_children;
        item.is_collapsed = is_collapsed;
        item.label = formatTitleLine(*node, depth, has_children, is_collapsed);

        st->visible_items.push_back(item);
        st->menu_labels.push_back(item.label);

        if (has_children && !is_collapsed) {
            for (int child_id : ch_it->second) {
                dfs(child_id, depth + 1);
            }
        }

        active_path.erase(node_id);
    };

    for (const auto& root : root_titles) {
        dfs(root.id, 0);
    }

    if (st->visible_items.empty()) {
        st->selected_index = 0;
        return;
    }

    st->selected_index = 0;
    if (prev_selected_id != 0) {
        for (size_t i = 0; i < st->visible_items.size(); ++i) {
            if (st->visible_items[i].id == prev_selected_id) {
                st->selected_index = static_cast<int>(i);
                break;
            }
        }
    }
    clampSelectedIndex(st);
}

int getSelectedId(const std::shared_ptr<DatabaseScreenState>& st) {
    if (st->visible_items.empty() || st->selected_index < 0 ||
        st->selected_index >= static_cast<int>(st->visible_items.size())) {
        return 0;
    }
    return st->visible_items[static_cast<size_t>(st->selected_index)].id;
}

void openSelectedCard(AppContext& ctx, const std::shared_ptr<DatabaseScreenState>& st) {
    const int target_id = getSelectedId(st);
    if (target_id == 0) {
        return;
    }
    ctx.push(ScreenEntry{ScreenId::Card, nullptr, {}, target_id});
}

void openCreateForm(AppContext& ctx, int preset_parent_id) {
    FormConfig cfg;
    cfg.is_edit = false;
    cfg.target_id = 0;
    cfg.preset_parent_id = preset_parent_id;
    ctx.push(ScreenEntry{ScreenId::Form, nullptr, cfg, 0});
}

void toggleCollapseSelected(AppContext& ctx, const std::shared_ptr<DatabaseScreenState>& st, int force_state) {
    if (st->visible_items.empty() || st->selected_index < 0 ||
        st->selected_index >= static_cast<int>(st->visible_items.size())) {
        return;
    }
    const auto& item = st->visible_items[static_cast<size_t>(st->selected_index)];
    if (!item.has_children) {
        return;
    }

    bool should_collapse = false;
    if (force_state == -1) {
        should_collapse = !item.is_collapsed;
    } else if (force_state == 1) {
        should_collapse = true;
    } else {
        should_collapse = false;
    }

    if (should_collapse) {
        st->collapsed_ids.insert(item.id);
    } else {
        st->collapsed_ids.erase(item.id);
    }

    rebuildTree(ctx, st);
}

void cycleSortField(AppContext& ctx, const std::shared_ptr<DatabaseScreenState>& st) {
    refreshSortFields(ctx, st);
    if (!st->sort_fields.empty()) {
        st->sort_field_idx = (st->sort_field_idx + 1) % st->sort_fields.size();
    }
    rebuildTree(ctx, st);
}

void toggleSortOrder(AppContext& ctx, const std::shared_ptr<DatabaseScreenState>& st) {
    st->sort_order = (st->sort_order == SortOrder::ASC) ? SortOrder::DESC : SortOrder::ASC;
    rebuildTree(ctx, st);
}

} // namespace

Component CreateDatabaseScreen(AppContext& ctx) {
    auto state = std::make_shared<DatabaseScreenState>();
    rebuildTree(ctx, state);

    auto tree_menu = Menu(&state->menu_labels, &state->selected_index);

    InputOption search_opt;
    search_opt.on_change = [&ctx, state] {
        rebuildTree(ctx, state);
    };
    search_opt.on_enter = [&ctx, state, tree_menu] {
        rebuildTree(ctx, state);
        if (!state->visible_items.empty()) {
            tree_menu->TakeFocus();
        }
    };

    auto search_input = Input(&state->search_query, "Поиск...", search_opt);

    auto create_btn = Button(" + Создать запись [N] ", [&ctx] {
        openCreateForm(ctx, 0);
    });

    auto sort_field_btn = Button(" Поле [S] ", [&ctx, state] {
        cycleSortField(ctx, state);
    });

    auto sort_order_btn = Button(" Порядок [R] ", [&ctx, state] {
        toggleSortOrder(ctx, state);
    });

    auto container = Container::Vertical({
        create_btn,
        search_input,
        Container::Horizontal({sort_field_btn, sort_order_btn}),
        tree_menu,
    });

    auto wrapped = CatchEvent(container, [&ctx, state, search_input, tree_menu](Event event) {
        if (!search_input->Focused()) {
            if (event == Event::Character('n') || event == Event::Character('N')) {
                openCreateForm(ctx, 0);
                return true;
            }
            if (event == Event::Character('/')) {
                search_input->TakeFocus();
                return true;
            }
            if (event == Event::Character('s') || event == Event::Character('S')) {
                cycleSortField(ctx, state);
                return true;
            }
            if (event == Event::Character('r') || event == Event::Character('R')) {
                toggleSortOrder(ctx, state);
                return true;
            }
        }

        if (tree_menu->Focused() && !state->visible_items.empty()) {
            if (event == Event::Return) {
                openSelectedCard(ctx, state);
                return true;
            }
            if (event == Event::Character(' ')) {
                toggleCollapseSelected(ctx, state, -1);
                return true;
            }
            if (event == Event::ArrowLeft) {
                toggleCollapseSelected(ctx, state, 1);
                return true;
            }
            if (event == Event::ArrowRight) {
                toggleCollapseSelected(ctx, state, 0);
                return true;
            }
        } else if (search_input->Focused()) {
            if (event == Event::ArrowDown && !state->visible_items.empty()) {
                tree_menu->TakeFocus();
                return true;
            }
        }

        return false;
    });

    return Renderer(wrapped, [&ctx, state, search_input, tree_menu, create_btn, sort_field_btn, sort_order_btn] {
        rebuildTree(ctx, state);
        clampSelectedIndex(state);

        const std::string active_field =
            state->sort_field_idx < state->sort_fields.size() ? state->sort_fields[state->sort_field_idx] : "id";
        const std::string order_label = (state->sort_order == SortOrder::ASC) ? "ASC (↑)" : "DESC (↓)";

        Element create_bar = hbox({
            create_btn->Render() | flex,
        }) | size(HEIGHT, EQUAL, 3);

        Element search_box = hbox({
            text(" Поиск: ") | bold | color(Color::Cyan),
            search_input->Render() | flex,
        }) | border;

        Element sort_bar = hbox({
            text(" Сортировка корней: ") | bold | color(Color::Green),
            text(active_field + " [" + order_label + "]") | bold,
            filler(),
            sort_field_btn->Render(),
            text(" "),
            sort_order_btn->Render(),
        }) | border;

        Element list_content;
        if (state->visible_items.empty()) {
            std::string empty_msg = state->titles_cache.empty()
                ? "В базе пока нет записей. Нажмите [N], чтобы создать первую."
                : "Ничего не найдено по запросу '" + state->search_query + "'.";
            list_content = vbox({
                filler(),
                hbox({filler(), text(empty_msg) | dim, filler()}),
                filler(),
            }) | flex;
        } else {
            list_content = tree_menu->Render() | vscroll_indicator | frame | flex;
        }

        Element list_box = vbox({
            text(" ЗАПИСИ (ДЕРЕВО) ") | bold | color(Color::Yellow),
            separator(),
            list_content,
        }) | border | flex;

        Element hints = text(
            " [N] создать | [/] поиск | [S] поле | [R] порядок | [←/→/Space] свернуть | [Enter] карточка | [Esc] назад "
        ) | dim;

        return vbox({
            create_bar,
            search_box,
            sort_bar,
            list_box,
            hints,
        });
    });
}
