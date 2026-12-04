// 範例：純 C++23 標準函式庫跨平台檔案讀寫（std::filesystem + std::fstream）
// 示範如何將資料存成純文字 / CSV 檔並重新載入

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct MenuItem {
    std::string name;
    int price = 0;
};

bool saveMenu(const fs::path& filePath, const std::vector<MenuItem>& items) {
    if (filePath.has_parent_path()) {
        fs::create_directories(filePath.parent_path());
    }
    std::ofstream out(filePath);
    if (!out) {
        return false;
    }
    for (const auto& item : items) {
        out << item.name << ',' << item.price << '\n';
    }
    return static_cast<bool>(out);
}

std::vector<MenuItem> loadMenu(const fs::path& filePath) {
    std::vector<MenuItem> items;
    std::ifstream in(filePath);
    if (!in) {
        return items;
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) {
            continue;
        }
        std::istringstream iss(line);
        std::string name;
        std::string priceStr;
        if (std::getline(iss, name, ',') && std::getline(iss, priceStr)) {
            try {
                items.push_back(MenuItem{name, std::stoi(priceStr)});
            } catch (const std::exception&) {
                // 忽略格式錯誤的行
            }
        }
    }
    return items;
}

int main() {
    // 使用 std::filesystem::path 確保 Windows / macOS / Linux 路徑皆相容
    const fs::path dataFile = fs::path("build") / "sample_menu.csv";

    const std::vector<MenuItem> initialMenu = {
        {"滷肉飯", 45},
        {"雞排便當", 110},
        {"珍珠奶茶", 60},
    };

    if (!saveMenu(dataFile, initialMenu)) {
        std::cerr << "存檔失敗：" << dataFile << '\n';
        return 1;
    }
    std::cout << "已存檔至：" << dataFile.string() << "\n\n";

    const auto loaded = loadMenu(dataFile);
    std::cout << "重新讀取菜單（共 " << loaded.size() << " 筆）：\n";
    for (const auto& item : loaded) {
        std::cout << "  - " << item.name << " : $" << item.price << '\n';
    }

    return 0;
}
