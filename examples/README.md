# Examples

這個資料夾放獨立可執行的參考範例（**不會**被編譯進主程式 `build/app`），方便大家快速參考合規寫法。

## 範例清單

- [`ansi_menu.cpp`](ansi_menu.cpp)：示範如何只用 C++ 標準函式庫 + ANSI 跳脫序列（清畫面、顏色、`std::getline`）做出終端機互動選單，完全不呼叫 OS API 或 `std::system`。
- [`file_storage.cpp`](file_storage.cpp)：示範如何用 `std::filesystem::path` 與 `std::fstream` 做跨平台檔案存讀檔。
- **單元測試寫法**：請參考 [`../tests/smoke_test.cpp`](../tests/smoke_test.cpp)（`gtest` 僅限用於 `tests/`）。

## 編譯與執行

### Linux / macOS
```bash
make examples
./build/example_ansi_menu
./build/example_file_storage
```

### Windows (PowerShell)
```powershell
.\build.ps1 examples
.\build\example_ansi_menu.exe
.\build\example_file_storage.exe
```

### CMake（全平台）
```bash
cmake -B build -DBUILD_EXAMPLES=ON
cmake --build build
```
