#include "core/Database.h"
#include "ui/ui_router.h"

#include <filesystem>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

// Безопасный ввод целого числа в диапазоне [min_val, max_val]
int safeInputInt(const std::string& prompt, int min_val, int max_val) {
    int value = 0;
    while (true) {
        std::cout << prompt;
        if (std::cin >> value && value >= min_val && value <= max_val) {
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return value;
        }
        std::cout << "Ошибка! Введите число от " << min_val << " до " << max_val << "." << std::endl;
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
}

// Формирует имя файла БД с расширением .db
std::string normalizeDbFilename(std::string name) {
    // Убираем ведущие и замыкающие пробелы
    const auto first = name.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = name.find_last_not_of(" \t\r\n");
    name = name.substr(first, last - first + 1);

    // Если имя уже заканчивается на ".db" (без учёта регистра), оставляем как есть
    if (name.size() >= 3) {
        std::string tail = name.substr(name.size() - 3);
        for (char& ch : tail) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        if (tail == ".db") {
            return name;
        }
    }
    return name + ".db";
}

} // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    try {
        // 1. Определяем папку для баз данных: Smartmediabase/users_library
        fs::path exe_path = (argc > 0 && argv[0] != nullptr)
            ? fs::weakly_canonical(fs::absolute(argv[0]))
            : fs::current_path();
        fs::path exe_dir = exe_path.parent_path();
        fs::path project_dir = exe_dir.has_parent_path() ? exe_dir.parent_path() : exe_dir;
        fs::path db_dir = project_dir / "users_library";

        // Создаем директорию, если её вдруг нет
        fs::create_directories(db_dir);

        // 2. Сканируем папку на наличие .db файлов
        std::vector<std::string> db_files;
        if (fs::exists(db_dir) && fs::is_directory(db_dir)) {
            for (const auto& entry : fs::directory_iterator(db_dir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".db") {
                    db_files.push_back(entry.path().filename().string());
                }
            }
        }

        // 3. Показываем меню выбора базы
        std::cout << "=== SmartMediaBase ===" << std::endl;
        std::cout << "Папка баз данных: " << db_dir.string() << std::endl;
        std::cout << "Выберите базу данных:" << std::endl;

        if (db_files.empty()) {
            std::cout << "  (нет существующих баз)" << std::endl;
        } else {
            for (size_t i = 0; i < db_files.size(); ++i) {
                std::cout << "  " << (i + 1) << ". " << db_files[i] << std::endl;
            }
        }

        const int new_db_option = static_cast<int>(db_files.size()) + 1;
        std::cout << "  " << new_db_option << ". Создать новую..." << std::endl;
        std::cout << "  0. Выход" << std::endl;

        // 4. Получаем выбор пользователя
        const int choice = safeInputInt("> ", 0, new_db_option);
        if (choice == 0) {
            std::cout << "До свидания!" << std::endl;
            return 0;
        }

        std::string db_filename;
        if (choice >= 1 && choice <= static_cast<int>(db_files.size())) {
            db_filename = db_files[static_cast<size_t>(choice - 1)];
        } else if (choice == new_db_option) {
            std::cout << "Имя новой базы (без расширения): ";
            std::string raw_name;
            std::getline(std::cin, raw_name);

            db_filename = normalizeDbFilename(raw_name);
            if (db_filename.empty()) {
                std::cout << "Имя не введено, отмена." << std::endl;
                return 0;
            }
        }

        // 5. Открываем базу, инициализируем таблицы и запускаем TUI
        const fs::path db_path = db_dir / db_filename;
        std::cout << "Открываю базу: " << db_path.string() << std::endl;

        Database db(db_path.string());
        db.initTables();

        return run_ui(db);
    } catch (const std::exception& e) {
        std::cerr << "Критическая ошибка: " << e.what() << std::endl;
        std::cout << "Нажмите Enter для выхода...";
        std::cin.get();
        return 1;
    }
}