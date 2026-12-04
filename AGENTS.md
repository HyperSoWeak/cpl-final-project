# AGENTS.md — 專案開發與 Coding Agent 規範

這份文件定義本專案的架構、編譯方式與**不可違反的課程合規紅線**。所有在本 repo 協助開發的 coding agent（Claude Code、Codex、Cursor、Copilot 等）都必須嚴格遵守以下規則。

## 1. 絕對合規紅線（違反任一項會導致整組 0 分）

1. **語言與標準**：只能使用 **C++**（最高 **C++23**），不可使用其他程式語言或透過 ABI 呼叫外部語言。
2. **僅限 C++ 標準函式庫**：
   - **禁止**引入任何第三方函式庫，**包含 header-only 函式庫**（例如 `nlohmann/json`、`fmt`、`spdlog`、`FTXUI`、`ncurses`、`sqlite3` 等皆不可使用）。
   - **唯一例外是 GoogleTest（`gtest`）**，且 `gtest` **只能**用在 `tests/` 的測試程式碼中；主程式執行檔（`app`）絕對不可 `#include <gtest/gtest.h>` 或連結 `gtest`。
3. **禁止編譯器擴充功能**：不可使用 compiler extensions（包含 inline `asm`、GNU 專屬擴充等），編譯一律開啟 `-std=c++23 -Wall -Wextra -Wpedantic`（或 MSVC `/std:c++latest /W4 /utf-8`）。
4. **禁止呼叫 OS API 與外部程式**：
   - 不可呼叫任何作業系統 API（包含 POSIX `<unistd.h>`、`<termios.h>`、`<sys/ioctl.h>`，以及 Windows `<windows.h>`、`<conio.h>`、`SetConsoleOutputCP`、`_getch()` 等）。
   - 不可執行任何外部程式，**包含禁止使用 `std::system()`**（例如不可用 `std::system("clear")` 或 `std::system("cls")`）。
5. **禁止連網與外部服務**：不可透過網路、socket、HTTP API 或本地資料庫連線；程式必須能在完全斷網環境下執行。
6. **介面與資料儲存**：
   - 終端機文字介面，使用標準 I/O（`std::cin` / `std::getline` / `std::cout`）搭配 **ANSI escape sequences**（如 `\x1b[2J\x1b[H` 清畫面、色碼、游標定位）。
   - 資料持久化請使用標準函式庫檔案 I/O（`<fstream>`）與 `<filesystem>`。
7. **程式碼來源**：若參考外部公開程式碼片段，必須在註解中明確標註出處。

## 2. 專案目錄結構

```text
.
├── include/          # 專案標頭檔（.hpp）
├── src/              # 主程式與核心邏輯實作（.cpp）
├── tests/            # GoogleTest 單元測試（可連結 gtest）
├── examples/         # 獨立參考範例（不編譯進主程式）
├── docs/             # 課程規則與設計文件
├── CMakeLists.txt    # 跨平台建置設定（Windows / macOS / Linux）
├── Makefile          # Linux / macOS 快速建置腳本
└── build.ps1         # Windows PowerShell 快速建置腳本
```

- 核心邏輯請拆到 `include/` 與 `src/`（不要全部塞在 `src/main.cpp`），這樣 `tests/` 才能直接連結並做單元測試。
- `examples/` 僅放獨立範例，不要在 `src/` 中引用 `examples/` 的檔案。

## 3. 跨平台注意事項（Windows / macOS / Linux）

- 所有原始碼與資料檔一律使用 **UTF-8（無 BOM）** 編碼。
- 檔案路徑一律使用 `std::filesystem::path`（用 `/` 運算子組合路徑），不要寫死 `/` 或 `\` 字串。
- 處理文字檔換行時注意 Windows CRLF（`\r\n`）與 Unix LF（`\n`）的差異（讀取後可視情況去除尾端 `\r`）。

## 4. 建置與驗證指令

修改程式碼後，請確認編譯無警告且測試通過：

- **Linux / macOS（Make）**：`make && make test`
- **全平台（CMake）**：`cmake -B build && cmake --build build && ctest --test-dir build --output-on-failure`
- **Windows（PowerShell）**：`.\build.ps1 build`
