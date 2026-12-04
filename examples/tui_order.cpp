#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace ansi {
constexpr const char* kClear = "\x1b[2J\x1b[H";
constexpr const char* kReset = "\x1b[0m";
constexpr const char* kBold = "\x1b[1m";

// Modern dark-theme TrueColor palette (24-bit ANSI)
constexpr const char* kBorder = "\x1b[38;2;92;103;115m";
constexpr const char* kBorderAccent = "\x1b[38;2;97;175;239m";
constexpr const char* kBorderCart = "\x1b[38;2;152;195;121m";
constexpr const char* kMuted = "\x1b[38;2;130;140;155m";
constexpr const char* kText = "\x1b[38;2;230;235;245m";
constexpr const char* kAccent = "\x1b[38;2;97;175;239m";
constexpr const char* kPrice = "\x1b[38;2;229;192;123m";
constexpr const char* kGreen = "\x1b[38;2;152;195;121m";
constexpr const char* kRed = "\x1b[38;2;224;108;117m";
constexpr const char* kBannerBg = "\x1b[48;2;30;41;59m\x1b[38;2;248;250;252m";
constexpr const char* kBadgeBlue = "\x1b[48;2;37;99;235m\x1b[38;2;255;255;255m";
constexpr const char* kBadgeGreen = "\x1b[48;2;22;163;74m\x1b[38;2;255;255;255m";
constexpr const char* kKeycap = "\x1b[48;2;51;65;85m\x1b[38;2;226;232;240m";
}  // namespace ansi

struct Dish {
    int id;
    std::string category;
    std::string name;
    int price;
};

struct CartEntry {
    int dishId;
    int qty;
};

// Per-dish cap: keeps the cart layout (setw(2) qty column) intact and totals far from int overflow.
constexpr int kMaxQty = 99;

bool isWideCodepoint(char32_t cp) {
    return (cp >= 0x1100 && cp <= 0x115F) ||
           (cp >= 0x2E80 && cp <= 0xA4CF) ||
           (cp >= 0xAC00 && cp <= 0xD7A3) ||
           (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFE10 && cp <= 0xFE6F) ||
           (cp >= 0xFF00 && cp <= 0xFF60) ||
           (cp >= 0xFFE0 && cp <= 0xFFE6);
}

int visibleWidth(const std::string& s) {
    int width = 0;
    for (std::size_t i = 0; i < s.size();) {
        if (s[i] == '\x1b' && i + 1 < s.size() && s[i + 1] == '[') {
            i += 2;
            while (i < s.size() && (s[i] < '@' || s[i] > '~')) {
                ++i;
            }
            if (i < s.size()) ++i;
            continue;
        }
        unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0;
        if (c < 0x80) {
            cp = c;
            i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0F) << 12) |
                 ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 2]) & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cp = ((c & 0x07) << 18) |
                 ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 3]) & 0x3F);
            i += 4;
        } else {
            ++i;
            continue;
        }
        width += isWideCodepoint(cp) ? 2 : 1;
    }
    return width;
}

std::string padRight(const std::string& s, int targetWidth) {
    int pad = std::max(0, targetWidth - visibleWidth(s));
    return s + std::string(static_cast<std::size_t>(pad), ' ');
}

std::string repeatStr(const std::string& unit, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) out += unit;
    return out;
}

std::string boxTop(const std::string& title, int innerWidth, const char* borderColor) {
    std::string label = " " + title + " ";
    int rightDashes = std::max(0, innerWidth - 1 - visibleWidth(label));
    return std::string(borderColor) + "╭─" + ansi::kReset + label +
           borderColor + repeatStr("─", rightDashes) + "╮" + ansi::kReset;
}

std::string boxDivider(int innerWidth, const char* borderColor) {
    return std::string(borderColor) + "├" + repeatStr("─", innerWidth) + "┤" + ansi::kReset;
}

std::string boxBottom(int innerWidth, const char* borderColor) {
    return std::string(borderColor) + "╰" + repeatStr("─", innerWidth) + "╯" + ansi::kReset;
}

std::string boxRow(const std::string& content, int innerWidth, const char* borderColor) {
    return std::string(borderColor) + "│" + ansi::kReset + " " +
           padRight(content, innerWidth - 2) + " " +
           borderColor + "│" + ansi::kReset;
}

void renderScreen(const std::vector<Dish>& menu,
                  const std::vector<CartEntry>& cart,
                  const std::string& status,
                  bool isError,
                  int orderCount) {
    constexpr int kLeftW = 42;
    constexpr int kRightW = 36;
    constexpr int kGap = 2;
    constexpr int kTotalW = (kLeftW + 2) + kGap + (kRightW + 2);

    std::cout << ansi::kClear;

    // Header banner
    std::string leftTitle = std::string(ansi::kBold) + "  NTU Food Delivery" + ansi::kReset +
                            ansi::kBannerBg + "  •  C++23 ANSI TUI";
    std::string rightMeta = "已完成訂單: " + std::to_string(orderCount) + "  ";
    int midPad = std::max(1, kTotalW - visibleWidth(leftTitle) - visibleWidth(rightMeta));
    std::cout << ansi::kBannerBg << leftTitle << std::string(static_cast<std::size_t>(midPad), ' ')
              << rightMeta << ansi::kReset << "\n\n";

    // Build left panel (Menu)
    std::vector<std::string> left;
    left.push_back(boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " MENU " + ansi::kReset +
                              ansi::kAccent + " 精選菜單" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) + "編號  分類    品項                單價" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));
    for (const auto& d : menu) {
        std::ostringstream row;
        row << ansi::kAccent << ansi::kBold << " [" << d.id << "] " << ansi::kReset
            << ansi::kMuted << padRight(d.category, 6) << ansi::kReset << "  "
            << ansi::kText << padRight(d.name, 16) << ansi::kReset << "  "
            << ansi::kPrice << "$" << std::setw(4) << d.price << ansi::kReset;
        left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) + "提示：輸入 a 1 2 加入 2 份招牌滷肉飯" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    // Build right panel (Cart)
    int total = 0;
    int itemCount = 0;
    for (const auto& entry : cart) {
        auto it = std::find_if(menu.begin(), menu.end(),
                               [&](const Dish& d) { return d.id == entry.dishId; });
        if (it != menu.end()) {
            total += it->price * entry.qty;
            itemCount += entry.qty;
        }
    }

    std::vector<std::string> right;
    right.push_back(boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " CART " + ansi::kReset +
                               ansi::kGreen + " 購物車 (" + std::to_string(itemCount) + ")" + ansi::kReset,
                           kRightW, ansi::kBorderCart));

    if (cart.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "     目前購物車是空的" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "     從左側挑選餐點加入" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    } else {
        for (const auto& entry : cart) {
            auto it = std::find_if(menu.begin(), menu.end(),
                                   [&](const Dish& d) { return d.id == entry.dishId; });
            if (it == menu.end()) continue;
            int sub = it->price * entry.qty;
            std::ostringstream row;
            row << ansi::kGreen << "▸ " << ansi::kReset
                << ansi::kText << padRight(it->name, 16) << ansi::kReset
                << ansi::kMuted << " x" << std::setw(2) << entry.qty << ansi::kReset << "  "
                << ansi::kPrice << "$" << std::setw(5) << sub << ansi::kReset;
            right.push_back(boxRow(row.str(), kRightW, ansi::kBorderCart));
        }
    }

    // Pad right panel to align bottoms nicely with left panel
    while (right.size() + 3 < left.size()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        std::ostringstream totalRow;
        totalRow << ansi::kBold << ansi::kText << "總計金額" << ansi::kReset
                 << std::string(18, ' ')
                 << ansi::kBold << ansi::kPrice << "$" << std::setw(6) << total << ansi::kReset;
        right.push_back(boxRow(totalRow.str(), kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    // Render side-by-side
    const std::size_t maxRows = std::max(left.size(), right.size());
    const std::string leftEmpty(static_cast<std::size_t>(kLeftW + 2), ' ');
    const std::string gap(static_cast<std::size_t>(kGap), ' ');
    for (std::size_t i = 0; i < maxRows; ++i) {
        std::cout << (i < left.size() ? left[i] : leftEmpty)
                  << gap
                  << (i < right.size() ? right[i] : "")
                  << '\n';
    }

    // Status box
    std::cout << '\n';
    const char* statusColor = isError ? ansi::kRed : ansi::kGreen;
    std::string statusIcon = isError ? "✖ " : "✔ ";
    std::cout << boxTop(std::string(ansi::kMuted) + "狀態" + ansi::kReset, kTotalW - 2, ansi::kBorder) << '\n'
              << boxRow(std::string(statusColor) + statusIcon + status + ansi::kReset, kTotalW - 2, ansi::kBorder) << '\n'
              << boxBottom(kTotalW - 2, ansi::kBorder) << "\n\n";

    // Keycap command bar
    std::cout << " " << ansi::kKeycap << " a 編號 數量 " << ansi::kReset << ansi::kMuted << " 加入  " << ansi::kReset
              << ansi::kKeycap << " r 編號 " << ansi::kReset << ansi::kMuted << " 移除  " << ansi::kReset
              << ansi::kKeycap << " c " << ansi::kReset << ansi::kMuted << " 結帳  " << ansi::kReset
              << ansi::kKeycap << " q " << ansi::kReset << ansi::kMuted << " 離開" << ansi::kReset << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;
}

int main() {
    const std::vector<Dish> menu = {
        {1, "飯食", "招牌滷肉飯", 45},
        {2, "便當", "酥炸雞排便當", 110},
        {3, "麵食", "紅燒牛肉麵", 150},
        {4, "飲品", "珍珠奶茶", 60},
        {5, "小菜", "燙青菜", 40},
    };

    std::vector<CartEntry> cart;
    std::string status = "歡迎！請輸入指令開始點餐。";
    bool isError = false;
    int orderCount = 0;

    while (true) {
        renderScreen(menu, cart, status, isError, orderCount);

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
            std::cout << ansi::kAccent << "感謝使用，再見！\n" << ansi::kReset;
            break;
        } else if (cmd == "a") {
            int id = 0;
            int qty = 1;
            std::string qtyToken;
            std::string extra;
            const bool idOk = static_cast<bool>(iss >> id);
            iss >> qtyToken >> extra;
            bool qtyOk = true;
            if (!qtyToken.empty()) {
                const char* end = qtyToken.data() + qtyToken.size();
                auto [ptr, ec] = std::from_chars(qtyToken.data(), end, qty);
                qtyOk = ec == std::errc{} && ptr == end;
            }
            if (!idOk || !qtyOk || !extra.empty() || qty <= 0 || qty > kMaxQty) {
                status = "格式錯誤，請輸入: a <編號> [數量 1-" + std::to_string(kMaxQty) + "]";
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
                if (cartIt->qty + qty > kMaxQty) {
                    status = "單品數量上限為 " + std::to_string(kMaxQty) + " 份";
                    isError = true;
                    continue;
                }
                cartIt->qty += qty;
            } else {
                cart.push_back(CartEntry{id, qty});
            }
            status = "已加入「" + dishIt->name + "」x" + std::to_string(qty);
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
                ++orderCount;
                status = "訂單 #" + std::to_string(orderCount) + " 已送出！購物車已清空。";
            }
        } else {
            status = "未知指令: " + cmd;
            isError = true;
        }
    }

    return 0;
}
