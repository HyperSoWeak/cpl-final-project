# 計算機程式語言 (BME1111) 期末專題

延續課程作業的訂餐軟體專案，純 C++23 標準函式庫實作（終端機文字介面）。

- 完整評分與程式碼規範：[`docs/期末專題評分規則：產品募資市場.pdf`](docs/期末專題評分規則：產品募資市場.pdf)
- Coding Agent 開發規範（Cursor / Claude Code / Codex 等）：[`AGENTS.md`](AGENTS.md)
- 參考範例說明：[`examples/README.md`](examples/README.md)

---

## 時程
- **繳交截止**：2026/12/23 (三) 23:59（全組交 1 份 ZIP：程式碼 + 報告投影片）
- **Demo Day**：2026/12/24 (四)（12 分鐘報告 + 3 分鐘 QA）

---

## 快速開始：如何編譯與執行

### Windows

> **重要提醒**：建議使用 **Windows Terminal** 執行（原生支援 ANSI 顏色、框線與清畫面）。如果中文顯示亂碼，請先在終端機執行 `chcp 65001` 切換為 UTF-8。

#### 方法 A：PowerShell 一鍵腳本（最簡單，不需 CMake / Make）
需先安裝 [MinGW-w64 / MSYS2](https://www.msys2.org/)（有 `g++`）或 Visual Studio（Developer PowerShell 有 `cl`）：

```powershell
.\build.ps1 build        # 編譯主程式 -> build\app.exe
.\build.ps1 run          # 編譯並執行主程式
.\build.ps1 clean        # 清除 build/
```

> 若 PowerShell 阻擋執行腳本，可改用：`powershell -ExecutionPolicy Bypass -File .\build.ps1 run`

#### 方法 B：CMake（推薦，VS Code / CLion / Visual Studio 皆適用）
```powershell
cmake -B build
cmake --build build
.\build\app.exe                  # MinGW / Ninja
.\build\Debug\app.exe            # Visual Studio (MSVC)
```

若系統有裝 GoogleTest，可接著跑單元測試：
```powershell
ctest --test-dir build --output-on-failure
```

---

### macOS / Linux

#### 方法 A：Make（最簡單）
```bash
make           # 編譯主程式 -> build/app
make run       # 編譯並執行主程式
make test      # 編譯並執行 gtest 單元測試（需已安裝 gtest）
make clean     # 清除編譯產物
```

#### 方法 B：CMake
```bash
cmake -B build
cmake --build build
./build/app
ctest --test-dir build --output-on-failure
```

---

## 如何執行範例程式 (`examples/`)

`examples/` 內含三個獨立的合規參考範例（不會編譯進主程式）：
- `examples/tui_order.cpp`：純 ANSI 框線面板 TUI 點餐介面（菜單、即時購物車、結帳指令）
- `examples/ansi_menu.cpp`：極簡 ANSI 編號選單與清畫面重繪
- `examples/file_storage.cpp`：`std::filesystem::path` + `std::fstream` 跨平台存讀檔

### macOS / Linux（Makefile 直接跑）
```bash
make run-tui       # 編譯並執行 TUI 點餐範例
make run-ansi      # 編譯並執行極簡 ANSI 選單範例
make run-storage   # 編譯並執行跨平台檔案讀寫範例
make examples      # 一次編譯全部範例（輸出在 build/example_*）
```

### Windows（PowerShell 直接跑）
```powershell
.\build.ps1 run-tui       # 編譯並執行 TUI 點餐範例
.\build.ps1 run-ansi      # 編譯並執行極簡 ANSI 選單範例
.\build.ps1 run-storage   # 編譯並執行跨平台檔案讀寫範例
.\build.ps1 examples      # 一次編譯全部範例（輸出在 build\example_*.exe）
```

### CMake（全平台）
```bash
cmake -B build -DBUILD_EXAMPLES=ON
cmake --build build
```

---

## 目錄結構
```text
.
├── include/          # 標頭檔（.hpp）
├── src/              # 主程式與核心邏輯（.cpp）
├── tests/            # GoogleTest 單元測試
├── examples/         # 獨立參考範例（不編進主程式）
├── docs/             # 評分規則與設計文件
├── AGENTS.md         # Coding Agent 規範與合規紅線
├── CMakeLists.txt    # 跨平台 CMake 設定
├── Makefile          # Linux / macOS 建置腳本
└── build.ps1         # Windows PowerShell 建置腳本
```

---

## 合規檢查清單（違規整組 0 分）
- [ ] 僅使用 C++（最高 C++23）與 C++ 標準函式庫
- [ ] 不使用任何第三方函式庫（包含 header-only）；`gtest` 僅限 `tests/`，主程式不可連結
- [ ] 不使用編譯器擴充功能（包含 inline `asm`）
- [ ] 不呼叫 OS API（POSIX / Windows API）或外部程式（包含 `std::system`）
- [ ] 不連網、不呼叫外部服務或本地資料庫，可完全斷網執行
- [ ] 僅使用終端機文字介面（可用 ANSI escape sequences）與檔案儲存資料
- [ ] 所有原始碼使用 UTF-8 編碼、路徑使用 `std::filesystem::path`
