cmake_minimum_required(VERSION 3.15)
project(Smartmediabase VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Ищем установленные библиотеки
find_package(nlohmann_json REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(ftxui REQUIRED)

add_executable(smartmediabase 
    src/main.cpp 
    src/Database.cpp
    src/cli_commands.cpp 
    src/ftxui_commands.cpp
)

# Подключаем все библиотеки к проекту
target_link_libraries(smartmediabase PRIVATE 
    nlohmann_json::nlohmann_json
    SQLite::SQLite3
    ftxui::screen
    ftxui::dom
    ftxui::component
)

# Добавьте эту строку в конец вашего CMakeLists.txt
target_link_options(smartmediabase PRIVATE -static)