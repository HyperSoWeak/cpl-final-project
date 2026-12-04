#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace ansi {
constexpr const char* kClear = "\x1b[2J\x1b[H";
constexpr const char* kReset = "\x1b[0m";
constexpr const char* kBold = "\x1b[1m";
constexpr const char* kDim = "\x1b[2m";
constexpr const char* kCyan = "\x1b[36m";
constexpr const char* kGreen = "\x1b[32m";
constexpr const char* kYellow = "\x1b[33m";
constexpr const char* kRed = "\x1b[31m";
constexpr const char* kBgBlue = "\x1b[44m";
constexpr const char* kWhite = "\x1b[97m";
}  // namespace ansi

struct Dish {
    int id;
    std::string name;
    int price;
};

struct CartEntry {
    int dishId;
    int qty;
};

int displayWidth(const std::string& s) {
    // Approximate terminal column width: ASCII = 1, non-ASCII UTF-8 lead bytes = 2
    int width = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) == 0x80) {
            continue;  // UTF-8 continuation byte
        }
        width += (c < 0x80) ? 1 : 2;
    }
    return width;
}

std::string padRight(const std::string& s, int targetWidth) {
    int pad = std::max(0, targetWidth - displayWidth(s));
    return s + std::string(static_cast<std::size_t>(pad), ' ');
}

void drawBoxLine(const std::string& left, const std::string& fill, const std::string& right, int innerWidth) {
    std::cout << ansi::kCyan << left;
    for (int i = 0; i < innerWidth; ++i) {
        std::cout << fill;
    }
    std::cout << right << ansi::kReset << '\n';
}

void drawRow(const std::string& content, int innerWidth) {
    std::cout << ansi::kCyan << "│" << ansi::kReset << " "
              << padRight(content, innerWidth - 2) << " "
              << ansi::kCyan << "│" << ansi::kReset << '\n';
}

void renderScreen(const std::vector<Dish>& menu,
                  const std::vector<CartEntry>& cart,
                  const std::string& status,
                  bool isError) {
    constexpr int kWidth = 58;
    std::cout << ansi::kClear;

    // Top bar
    std::cout << ansi::kBgBlue << ansi::kWhite << ansi::kBold
              << "  NTU Food Delivery — Pure ANSI TUI Example"
              << std::string(17, ' ') << ansi::kReset << "\n\n";

    // Menu panel
    drawBoxLine("┌", "─", "┐", kWidth);
    drawRow("菜單 (Menu)", kWidth);
    drawBoxLine("├", "─", "┤", kWidth);
    for (const auto& d : menu) {
        std::ostringstream line;
        line << "[" << d.id << "] " << padRight(d.name, 26) << "$" << std::setw(4) << d.price;
        drawRow(line.str(), kWidth);
    }
    drawBoxLine("└", "─", "┘", kWidth);

    std::cout << '\n';

    // Cart panel
    drawBoxLine("┌", "─", "┐", kWidth);
    drawRow("購物車 (Cart)", kWidth);
    drawBoxLine("├", "─", "┤", kWidth);
    int total = 0;
    if (cart.empty()) {
        drawRow("(目前為空)", kWidth);
    } else {
        for (const auto& entry : cart) {
            auto it = std::find_if(menu.begin(), menu.end(),
                                   [&](const Dish& d) { return d.id == entry.dishId; });
            if (it == menu.end()) continue;
            int sub = it->price * entry.qty;
            total += sub;
            std::ostringstream line;
            line << "[" << it->id << "] " << padRight(it->name, 20)
                 << "x" << std::setw(2) << entry.qty
                 << "   $" << std::setw(5) << sub;
            drawRow(line.str(), kWidth);
        }
    }
    drawBoxLine("├", "─", "┤", kWidth);
    drawRow("總計 (Total): $" + std::to_string(total), kWidth);
    drawBoxLine("└", "─", "┘", kWidth);

    // Status line
    std::cout << '\n'
              << (isError ? ansi::kRed : ansi::kYellow) << "▶ " << status << ansi::kReset << "\n\n";

    // Command bar
    std::cout << ansi::kDim
              << "指令: [a 編號 數量] 加入  [r 編號] 移除  [c] 結帳  [q] 離開"
              << ansi::kReset << "\n"
              << ansi::kGreen << "> " << ansi::kReset;
}

int main() {
    const std::vector<Dish> menu = {
        {1, "招牌滷肉飯", 45},
        {2, "酥炸雞排便當", 110},
        {3, "牛肉麵 (紅燒)", 150},
        {4, "珍珠奶茶 (微糖)", 60},
    };

    std::vector<CartEntry> cart;
    std::string status = "輸入指令開始點餐，例如: a 1 2";
    bool isError = false;

    while (true) {
        renderScreen(menu, cart, status, isError);

        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }

        isError = false;
        if (cmd == "q" || cmd == "quit") {
            std::cout << ansi::kCyan << "感謝使用，再見！\n" << ansi::kReset;
            break;
        } else if (cmd == "a") {
            int id = 0;
            int qty = 1;
            if (!(iss >> id) || (iss >> qty && qty <= 0)) {
                status = "格式錯誤，請輸入: a <編號> [數量]";
                isError = true;
                continue;
            }
            auto dishIt = std::find_if(menu.begin(), menu.end(),
                                       [&](const Dish& d) { return d.id == id; });
            if (dishIt == menu.end()) {
                status = "找不到編號 " + std::to_string(id) + " 的餐點";
                isError = true;
                continue;
            }
            auto cartIt = std::find_if(cart.begin(), cart.end(),
                                       [&](const CartEntry& e) { return e.dishId == id; });
            if (cartIt != cart.end()) {
                cartIt->qty += qty;
            } else {
                cart.push_back(CartEntry{id, qty});
            }
            status = "已加入 " + dishIt->name + " x" + std::to_string(qty);
        } else if (cmd == "r") {
            int id = 0;
            if (!(iss >> id)) {
                status = "格式錯誤，請輸入: r <編號>";
                isError = true;
                continue;
            }
            auto oldSize = cart.size();
            cart.erase(std::remove_if(cart.begin(), cart.end(),
                                      [&](const CartEntry& e) { return e.dishId == id; }),
                       cart.end());
            if (cart.size() == oldSize) {
                status = "購物車內沒有編號 " + std::to_string(id);
                isError = true;
            } else {
                status = "已從購物車移除編號 " + std::to_string(id);
            }
        } else if (cmd == "c") {
            if (cart.empty()) {
                status = "購物車是空的，無法結帳";
                isError = true;
            } else {
                cart.clear();
                status = "訂單已送出！購物車已清空。";
            }
        } else {
            status = "未知指令: " + cmd;
            isError = true;
        }
    }

    return 0;
}
