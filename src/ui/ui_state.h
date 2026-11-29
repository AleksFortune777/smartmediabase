#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <ftxui/component/component.hpp>
#include "core/Database.h"

enum class ScreenId {
    MainMenu,
    Database,
    Card,
    Form,
    Stats,
    Terminal,
    Help
};

struct FormConfig {
    bool is_edit = false;
    int target_id = 0;               // для редактирования записи
    int preset_parent_id = 0;        // опционально родитель при создании
};

struct ScreenEntry {
    ScreenId id = ScreenId::MainMenu;
    ftxui::Component component;
    FormConfig form_config;
    int card_id = 0;
};

class AppContext {
public:
    explicit AppContext(Database& db);

    Database& db() { return db_; }
    const Database& db() const { return db_; }

    // Отложенные операции со стеком (применяются на шаге синхронизации)
    void push(ScreenEntry entry);
    void pop();
    void replace(ScreenEntry entry);
    void applyPending();

    bool hasScreen() const { return !stack_.empty(); }
    ScreenEntry& top() { return stack_.back(); }
    const ScreenEntry& top() const { return stack_.back(); }
    size_t depth() const { return stack_.size(); }

    void setStatus(const std::string& msg, bool is_error = false);
    const std::string& statusMessage() const { return status_message_; }
    bool isStatusError() const { return status_error_; }

    void requestQuit() { quit_requested_ = true; }
    bool quitRequested() const { return quit_requested_; }

    // Фабрика экранов (регистрируется роутером)
    using ScreenBuilder = std::function<ftxui::Component(AppContext&, ScreenEntry&)>;
    void setScreenBuilder(ScreenBuilder builder) { builder_ = std::move(builder); }

private:
    Database& db_;
    std::vector<ScreenEntry> stack_;
    ScreenBuilder builder_;

    bool pending_pop_ = false;
    std::vector<ScreenEntry> pending_pushes_;
    bool has_pending_replace_ = false;
    ScreenEntry pending_replace_;

    std::string status_message_;
    bool status_error_ = false;
    bool quit_requested_ = false;
};