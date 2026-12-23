# 計算機程式語言 (BME1111) 期末專題

延續課程作業的訂餐軟體專案，純 C++23 標準函式庫實作（終端機文字介面）。

- 完整評分與程式碼規範：[`docs/期末專題評分規則：產品募資市場.pdf`](docs/期末專題評分規則：產品募資市場.pdf)
- 合規紅線（也會被 coding agent 自動讀取）：[`AGENTS.md`](AGENTS.md)

---

## 時程
- **繳交截止**：2026/12/23 (三) 23:59（全組交 1 份 ZIP：程式碼 + 報告投影片）
- **Demo Day**：2026/12/24 (四)（12 分鐘報告 + 3 分鐘 QA）

---

## 目前進度

- 買家、賣家與外送員可在終端機操作完整訂單流程，從帶備註下單、備餐到送達。買家可查看餐點資訊、排序和取消待確認訂單，賣家可查看營收，外送員可在取餐前釋出任務。
- 程式會從目前工作目錄的 `data/*.txt` 讀取帳號、店家、商品、訂單與配送。角色操作有變更時，會在返回主選單時存檔，註冊成功也會存檔。僅瀏覽不寫檔。若存檔格式錯誤或進行中的訂單缺少配送資料，程式會顯示出錯的檔案並保留原檔。同一資料目錄請只用一個程式執行個體修改。
- 缺少店家或商品檔案時，以 `data/raw/*.csv` 初始化。商品分類與飲食標記會隨菜單存檔。收藏保留至本次執行結束。
- 買家在臺大周邊地圖上選店家（公館、溫州街・新生南路、118 巷各 5 家），結帳時選送達地點。賣家開新店時在地圖上標位置。外送員開始配送時，地圖會播放沿著街道前進的動畫。
- 找不到 `data/raw/ntu_map.txt` 時，程式改用文字清單，其他功能不受影響。
- 團體訂餐與分帳、會員點數等功能目前在買家模組，尚未接上終端機操作。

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

## 地圖怎麼畫的

- `data/raw/ntu_map.txt` 是 OpenStreetMap 的道路、建築、綠地與水域座標，程式執行時不連網。
- `src/ui/map_view.cpp` 把座標投影成平面，先畫成每格 8×16 個取樣點的細圖，再替每個終端機字元挑出最接近的方塊字元（`▛▚▄`、`▎▃` 等）和兩種顏色。顏色取該區取樣點的平均，所以斜線邊緣是平滑的（anti-aliasing）。小巷的顏色接近底色，才不會搶走店家和大路的焦點。
- 外送路線用 Dijkstra 在街道網路上計算。
- `src/ui/map.cpp` 是選店、選地點與外送動畫的畫面。預設畫面需要 120 × 30 的視窗，按 `-` 可縮成 94 × 28。整個程式建議用 120 × 35 以上，其他選單比較高，視窗太矮時上方會被切掉。
- 舊的 `data/*.txt` 仍可讀取，但會保留舊的店家。想看新的 15 家店，請先刪除 `data/*.txt`。

地圖資料 © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)，採用 ODbL 1.0 授權。

---

## 參考範例（`examples` branch）

main 不放範例，避免 coding agent 直接照抄、限制大家的設計。有興趣的人可以自己切過去看：

```bash
git fetch origin
git switch examples     # 看完切回來：git switch main
```

內含合規的 ANSI 選單、TUI 點餐介面、`std::filesystem` 檔案讀寫範例，各自可獨立編譯執行（說明見該 branch 的 `examples/README.md`）。

---

## 使用 Coding Agent

- [`AGENTS.md`](AGENTS.md) 只放合規紅線、建置指令與少量通用慣例，刻意保持精簡。
- 功能需求、架構設計請自己寫 prompt 跟 agent 溝通；個人化的 agent 設定請放在不會被 commit 的檔案（如 `CLAUDE.local.md`，已列入 `.gitignore`）。
- 不論 agent 產出什麼，commit 前請自己對照下方合規清單檢查。

---

## 目錄結構
```text
.
├── include/          # 標頭檔，依 app、domain、storage、ui 分組
├── src/
│   ├── main.cpp      # 程式入口
│   ├── app/          # 應用程式狀態與載入、存檔流程
│   ├── domain/       # 買家、賣家、外送員的業務規則
│   ├── storage/      # 種子菜單與存檔讀寫
│   └── ui/           # 角色選單、地圖、教學與終端渲染
├── tests/            # GoogleTest 單元測試與端到端測試
├── docs/             # 評分規則與設計文件
├── AGENTS.md         # 合規紅線與建置指令（agent 會自動讀取）
├── CLAUDE.md         # 指向 AGENTS.md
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
