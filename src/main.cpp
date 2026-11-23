#include "Database.h"
#include "ftxui_commands.h"
#include <iostream>
#include <filesystem>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    #ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
    #endif
    try {
        // 1. Определяем папку для баз данных: на уровень выше от exe
        //    exe лежит в build/, базы храним в Smartmediabase/
        fs::path exe_dir = fs::absolute(argv[0]).parent_path();
        fs::path db_dir = exe_dir.parent_path(); // на уровень выше
        
        std::cout << "Папка баз данных: " << db_dir << std::endl;
        
        // 2. Сканируем папку на наличие .db файлов
        std::vector<std::string> db_files;
        if (fs::exists(db_dir) && fs::is_directory(db_dir)) {
            for (const auto& entry : fs::directory_iterator(db_dir)) {
                if (entry.path().extension() == ".db") {
                    db_files.push_back(entry.path().filename().string());
                }
            }
        }
        
        // 3. Показываем меню выбора
        std::cout << "=== Smartmediabase ===" << std::endl;
        std::cout << "Выберите базу данных:" << std::endl;
        
        if (db_files.empty()) {
            std::cout << "  (нет существующих баз)" << std::endl;
        } else {
            for (size_t i = 0; i < db_files.size(); ++i) {
                std::cout << "  " << (i + 1) << ". " << db_files[i] << std::endl;
            }
        }
        
        std::cout << "  " << (db_files.size() + 1) << ". Создать новую..." << std::endl;
        std::cout << "  0. Выход" << std::endl;
        
        // 4. Получаем выбор пользователя
        int choice = 0;
        std::cout << "> ";
        std::cin >> choice;
        
        if (choice == 0) {
            std::cout << "До свидания!" << std::endl;
            return 0;
        }
        
        std::string db_filename;
        if (choice >= 1 && choice <= static_cast<int>(db_files.size())) {
            // Выбрали существующую базу
            db_filename = db_files[choice - 1];
        } else if (choice == static_cast<int>(db_files.size()) + 1) {
            // Создаём новую
            std::cout << "Имя новой базы (без расширения): ";
            std::cin >> db_filename;
            if (db_filename.find(".db") == std::string::npos) {
                db_filename += ".db";
            }
        } else {
            std::cerr << "Неверный выбор" << std::endl;
            return 1;
        }
        
        // 5. Формируем полный путь к базе
        fs::path db_path = db_dir / db_filename;
        std::cout << "Открываю базу: " << db_path << std::endl;
        
        // 6. Открываем базу и запускаем TUI
        Database db(db_path.string());
        db.initTables();
        run_tui(db);
        
    } catch (const std::exception& e) {
        std::cerr << "Критическая ошибка: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}