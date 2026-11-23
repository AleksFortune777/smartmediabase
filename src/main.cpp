#include "core/Database.h"
#include "ui/ui_router.h"
#include <iostream>
#include <filesystem>
#include <string>
#include <vector>
#include <limits>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

// Безопасный ввод целого числа
int safeInputInt(const std::string& prompt, int min_val, int max_val) {
    int value;
    while (true) {
        std::cout << prompt;
        if (std::cin >> value && value >= min_val && value <= max_val) {
            // Очищаем буфер после успешного ввода (например, если ввели "2a")
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return value;
        }
        std::cout << "Ошибка! Введите число от " << min_val << " до " << max_val << "." << std::endl;
        std::cin.clear(); // Сбрасываем флаг ошибки
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n'); // Очищаем буфер
    }
}

int main(int argc, char* argv[]) {
    #ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
    #endif
    try {
        // 1. Определяем папку для баз данных: на уровень выше от exe
        fs::path exe_dir = fs::absolute(argv[0]).parent_path();
        fs::path db_dir = exe_dir.parent_path(); 
        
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
        std::cout << "Папка баз данных: " << db_dir.string() << std::endl;
        std::cout << "Выберите базу данных:" << std::endl;
        
        if (db_files.empty()) {
            std::cout << "  (нет существующих баз)" << std::endl;
        } else {
            for (size_t i = 0; i < db_files.size(); ++i) {
                std::cout << "  " << (i + 1) << ". " << db_files[i] << std::endl;
            }
        }
        
        int new_db_option = static_cast<int>(db_files.size()) + 1;
        std::cout << "  " << new_db_option << ". Создать новую..." << std::endl;
        std::cout << "  0. Выход" << std::endl;
        
        // 4. Получаем выбор пользователя (безопасно)
        int choice = safeInputInt("> ", 0, new_db_option);
        
        if (choice == 0) {
            std::cout << "До свидания!" << std::endl;
            return 0;
        }
        
        std::string db_filename;
        if (choice >= 1 && choice <= static_cast<int>(db_files.size())) {
            db_filename = db_files[choice - 1];
        } else if (choice == new_db_option) {
            std::cout << "Имя новой базы (без расширения): ";
            std::getline(std::cin, db_filename); // Используем getline на случай пробелов
            
            // Если пользователь просто нажал Enter
            if (db_filename.empty()) {
                std::cout << "Имя не введено, отмена." << std::endl;
                return 0;
            }
            
            if (db_filename.find(".db") == std::string::npos) {
                db_filename += ".db";
            }
        }
        
        // 5. Формируем полный путь к базе
        fs::path db_path = db_dir / db_filename;
        std::cout << "Открываю базу: " << db_path.string() << std::endl;
        
        // 6. Открываем базу и запускаем TUI
        Database db(db_path.string());
        db.initTables();
        run_tui(db);
        
    } catch (const std::exception& e) {
        std::cerr << "Критическая ошибка: " << e.what() << std::endl;
        std::cout << "Нажмите Enter для выхода...";
        std::cin.get(); 
        return 1;
    }
    return 0;
}