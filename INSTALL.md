# Установка и сборка Smartmediabase

Для сборки приложения из исходного кода требуются:
* Компилятор с поддержкой стандарта **C++17** (GCC 9+ или MinGW-w64)
* **CMake** версии `3.15` или выше
* Установленные библиотеки:
  * **SQLite3**
  * **nlohmann_json**
  * **FTXUI** (`screen`, `dom`, `component`)

---

## 1. Установка зависимостей

### Windows (через MSYS2 / MinGW64)
Откройте терминал **MSYS2 MINGW64** и выполните:
```bash
pacman -Syu
pacman -S mingw-w64-x86_64-toolchain mingw-w64-x86_64-cmake \
          mingw-w64-x86_64-sqlite3 mingw-w64-x86_64-nlohmann-json \
          mingw-w64-x86_64-ftxui
```

### Linux (Ubuntu / Debian)
```bash
sudo apt update
sudo apt install build-essential cmake git libsqlite3-dev nlohmann-json3-dev libftxui-dev
```
> **Примечание:** В некоторых версиях дистрибутивов пакет `libftxui-dev` может отсутствовать в стандартных репозиториях. В этом случае клонируйте библиотеку с GitHub (репозиторий `ArthurSonzogni/FTXUI`) с помощью `git clone` и установите её вручную:
> ```bash
> git clone [https://github.com/ArthurSonzogni/FTXUI.git](https://github.com/ArthurSonzogni/FTXUI.git)
> cmake -S FTXUI -B FTXUI/build -DCMAKE_BUILD_TYPE=Release -DFTXUI_BUILD_EXAMPLES=OFF -DFTXUI_BUILD_TESTS=OFF
> cmake --build FTXUI/build -j
> sudo cmake --install FTXUI/build
> ```

---

## 2. Сборка проекта

Клонируйте репозиторий и перейдите в директорию проекта:
```bash
git clone <URL_вашего_репозитория>
cd Smartmediabase
```

### Windows (MinGW Makefiles)
```bash
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Linux
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

---

## 3. Проверка установки и запуск

После успешной компиляции исполняемый файл появится в папке `build/`:

* **Windows:**
  ```bash
  .\build\smartmediabase.exe
  ```
* **Linux:**
  ```bash
  ./build/smartmediabase
  ```

Дополнительной установки в систему не требуется — программа портативна. При запуске она автоматически сканирует папку на уровень выше исполняемого файла (корневую директорию проекта при запуске из `build/`) на наличие `.db` файлов и предлагает выбрать существующую базу данных или создать новую.
