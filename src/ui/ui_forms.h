// src/ui/ui_forms.h
#pragma once
#include <ftxui/component/component.hpp>
#include "ui/ui_state.h"
class AppContext;
ftxui::Component CreateFormScreen(AppContext& ctx, const FormConfig& config);