cmake_minimum_required(VERSION 3.15)
project(Smartmediabase VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Ищем установленные библиотеки
find_package(nlohmann_json REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(ftxui REQUIRED)

# Собираем исполняемый файл (указываем новые пути)
   add_executable(smartmediabase
       src/main.cpp
       src/core/Database.cpp
       src/core/statistics.cpp
       src/cli/cli_commands.cpp
       src/ui/ui_state.cpp
       src/ui/ui_router.cpp
       src/ui/ui_main_menu.cpp
       src/ui/ui_database.cpp
       src/ui/ui_stats.cpp
       src/ui/ui_help.cpp
       src/ui/ui_terminal.cpp
       src/ui/ui_card.cpp
       src/ui/ui_forms.cpp
       src/ui/ui_utilits.h
   )

# Подключаем все библиотеки к проекту
target_link_libraries(smartmediabase PRIVATE 
    nlohmann_json::nlohmann_json
    SQLite::SQLite3
    ftxui::screen
    ftxui::dom
    ftxui::component
)

#Указываем, что папка src является корневой для заголовочных файлов
target_include_directories(smartmediabase PRIVATE src)

if(MINGW)
    target_link_options(smartmediabase PRIVATE -static-libgcc -static-libstdc++)
endif()

if(WIN32)
    target_sources(smartmediabase PRIVATE resources/app.rc)
endif()