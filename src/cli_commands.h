#pragma once
#include <string>
#include "Database.h"

std::string execute_cli_command(Database& db, const std::string& command_line);