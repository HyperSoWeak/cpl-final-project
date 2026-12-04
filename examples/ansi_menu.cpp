// 範例：純 C++23 標準函式庫 + ANSI 跳脫序列終端機介面
// 不使用任何第三方函式庫、OS API 或 std::system()

#include <iostream>
#include <string>
#include <vector>

namespace ansi {
constexpr const char* kClearScreen = "\x1b[2J\x1b[H";
constexpr const char* kReset = "\x1b[0m";
constexpr const char* kBold = "\x1b[1m";
constexpr const char* kCyan = "\x1b[36m";
constexpr const char* kGreen = "\x1b[32m";
constexpr const char* kYellow = "\x1b[33m";
constexpr const char* kRed = "\x1b[31m";
}  // namespace ansi

void renderHeader(const std::string& title) {
    std::cout << ansi::kClearScreen;
    std::cout << ansi::kBold << ansi::kCyan
              << "========================================\n"
              << "  " << title << "\n"
              << "========================================\n"
              << ansi::kReset;
}

int main() {
    const std::vector<std::string> menuItems = {
        "瀏覽餐廳清單",
        "查看購物車",
        "檢視歷史訂單",
        "離開程式",
    };

    std::string statusMessage = "歡迎使用訂餐系統介面範例！";

    while (true) {
        renderHeader("訂餐系統 — ANSI 介面範例");

        if (!statusMessage.empty()) {
            std::cout << ansi::kYellow << "[訊息] " << statusMessage << ansi::kReset << "\n\n";
        }

        for (std::size_t i = 0; i < menuItems.size(); ++i) {
            std::cout << "  " << ansi::kGreen << (i + 1) << ". " << ansi::kReset
                      << menuItems[i] << "\n";
        }

        std::cout << "\n請輸入選項編號 (1-" << menuItems.size() << "): ";
        std::string input;
        if (!std::getline(std::cin, input)) {
            break;  // EOF
        }

        if (input == "1") {
            statusMessage = "你選擇了「瀏覽餐廳清單」";
        } else if (input == "2") {
            statusMessage = "你選擇了「查看購物車」";
        } else if (input == "3") {
            statusMessage = "你選擇了「檢視歷史訂單」";
        } else if (input == "4" || input == "q" || input == "Q") {
            std::cout << ansi::kCyan << "感謝使用，再見！\n" << ansi::kReset;
            break;
        } else {
            statusMessage = std::string(ansi::kRed) + "無效的選項：" + input + ansi::kReset;
        }
    }

    return 0;
}
