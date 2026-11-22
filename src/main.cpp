#include "Database.h"
#include "ftxui_commands.h"
#include <iostream>

int main() {
    try {
        Database db("smartmedia.db");
        db.initTables();
        
        // По умолчанию запускаем FTXUI
        run_tui(db);

    } catch (const std::exception& e) {
        std::cerr << "Критическая ошибка: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}