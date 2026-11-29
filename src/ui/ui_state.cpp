#include "ui/ui_state.h"

AppContext::AppContext(Database& db) : db_(db) {}

void AppContext::push(ScreenEntry entry) {
    pending_pushes_.push_back(std::move(entry));
}

void AppContext::pop() {
    pending_pop_ = true;
}

void AppContext::replace(ScreenEntry entry) {
    has_pending_replace_ = true;
    pending_replace_ = std::move(entry);
}

void AppContext::applyPending() {
    if (pending_pop_ && !stack_.empty()) {
        stack_.pop_back();
    }
    pending_pop_ = false;

    if (has_pending_replace_) {
        if (!stack_.empty()) {
            stack_.pop_back();
        }
        if (!pending_replace_.component && builder_) {
            pending_replace_.component = builder_(*this, pending_replace_);
        }
        stack_.push_back(std::move(pending_replace_));
        has_pending_replace_ = false;
    }

    for (auto& item : pending_pushes_) {
        if (!item.component && builder_) {
            item.component = builder_(*this, item);
        }
        stack_.push_back(std::move(item));
    }
    pending_pushes_.clear();
}

void AppContext::setStatus(const std::string& msg, bool is_error) {
    status_message_ = msg;
    status_error_ = is_error;
}