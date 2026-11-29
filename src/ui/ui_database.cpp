#include "ui/ui_database.h"
#include "ui/ui_state.h"
#include "core/Models.h"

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
    std::string last_query;
    std::set<int> collapsed_ids;
    std::vector<Title> titles_cache;
    std::vector<FlatTreeItem> visible_items;
    std::vector<std::string> menu_labels;
    int selected_index = 0;
    size_t known_stack_depth = 0;
};

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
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
    st->last_query = st->search_query;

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
    for (const auto& t : st->titles_cache) {
        by_id[t.id] = &t;
    }

    std::set<int> included_ids;
    if (!has_search) {
        for (const auto& t : st->titles_cache) {
            included_ids.insert(t.id);
        }
    } else {
        for (const auto& t : st->titles_cache) {
            if (containsQuery(t, query_lower)) {
                included_ids.insert(t.id);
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

    std::map<int, std::vector<const Title*>> children_map;
    std::vector<const Title*> roots;

    for (const auto& t : st->titles_cache) {
        if (!included_ids.count(t.id)) {
            continue;
        }
        if (t.parent_id && included_ids.count(*t.parent_id)) {
            children_map[*t.parent_id].push_back(&t);
        } else {
            roots.push_back(&t);
        }
    }

    std::set<int> active_path;
    std::function<void(const Title*, int)> dfs = [&](const Title* node, int depth) {
        if (!node || !active_path.insert(node->id).second) {
            return;
        }

        auto ch_it = children_map.find(node->id);
        const bool has_children = (ch_it != children_map.end() && !ch_it->second.empty());
        const bool is_collapsed = !has_search && has_children && (st->collapsed_ids.count(node->id) > 0);

        FlatTreeItem item;
        item.id = node->id;
        item.depth = depth;
        item.has_children = has_children;
        item.is_collapsed = is_collapsed;
        item.label = formatTitleLine(*node, depth, has_children, is_collapsed);

        st->visible_items.push_back(item);
        st->menu_labels.push_back(item.label);

        if (has_children && !is_collapsed) {
            for (const Title* child : ch_it->second) {
                dfs(child, depth + 1);
            }
        }

        active_path.erase(node->id);
    };

    for (const Title* root : roots) {
        dfs(root, 0);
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

} // namespace

Component CreateDatabaseScreen(AppContext& ctx) {
    auto state = std::make_shared<DatabaseScreenState>();
    state->known_stack_depth = ctx.depth();
    rebuildTree(ctx, state);

    InputOption search_opt;
    search_opt.on_enter = [&ctx, state] {
        rebuildTree(ctx, state);
        if (!state->visible_items.empty()) {
            openSelectedCard(ctx, state);
        }
    };

    auto search_input = Input(&state->search_query, "Поиск...", search_opt);
    auto tree_menu = Menu(&state->menu_labels, &state->selected_index);

    auto create_btn = Button(" + Создать запись [N] ", [&ctx] {
        openCreateForm(ctx, 0);
    });

    auto container = Container::Vertical({
        create_btn,
        search_input,
        tree_menu,
    });

    auto wrapped = CatchEvent(container, [&ctx, state, search_input, tree_menu](Event event) {
        if (state->search_query != state->last_query) {
            rebuildTree(ctx, state);
        }

        if (!search_input->Focused()) {
            if (event == Event::Character('n') || event == Event::Character('N')) {
                openCreateForm(ctx, 0);
                return true;
            }
            if (event == Event::Character('/')) {
                search_input->TakeFocus();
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

    return Renderer(wrapped, [&ctx, state, search_input, tree_menu, create_btn] {
        const size_t current_depth = ctx.depth();
        if (current_depth != state->known_stack_depth) {
            state->known_stack_depth = current_depth;
            rebuildTree(ctx, state);
        } else if (state->search_query != state->last_query) {
            rebuildTree(ctx, state);
        }

        Element create_bar = hbox({
            create_btn->Render() | flex,
        }) | size(HEIGHT, EQUAL, 3);

        Element search_box = hbox({
            text(" Поиск: ") | bold | color(Color::Cyan),
            search_input->Render() | flex,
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
            " [N] создать | [/] поиск | [←/→/Space] свернуть | [Enter] карточка | [Esc] назад "
        ) | dim;

        return vbox({
            create_bar,
            search_box,
            list_box,
            hints,
        });
    });
}