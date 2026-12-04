# Examples

這個資料夾放獨立可執行的參考範例（**不會**被編譯進主程式 `build/app`），方便快速參考合規寫法。

## 範例清單

- [`tui_order.cpp`](tui_order.cpp)：純 C++23 + ANSI 跳脫序列的 TUI 點餐介面（Unicode 框線、標題列、菜單與購物車面板、加入／移除／結帳指令），完全不呼叫 OS API 或 `std::system`。
- [`ansi_menu.cpp`](ansi_menu.cpp)：極簡 ANSI 跳脫序列編號選單與清畫面重繪範例。
- [`file_storage.cpp`](file_storage.cpp)：`std::filesystem::path` 與 `std::fstream` 跨平台檔案存讀檔範例。
- **單元測試寫法**：請參考 [`../tests/smoke_test.cpp`](../tests/smoke_test.cpp)（`gtest` 僅限用於 `tests/`）。

## 編譯與執行

### Linux / macOS
```bash
make run-tui
make run-ansi
make run-storage
```

### Windows (PowerShell)
```powershell
.\build.ps1 run-tui
.\build.ps1 run-ansi
.\build.ps1 run-storage
```

### CMake（全平台）
```bash
cmake -B build -DBUILD_EXAMPLES=ON
cmake --build build
```
