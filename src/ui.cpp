#include "ui.hpp"

#include "buyer.hpp"
#include "seller.hpp"
#include "storage.hpp"
#include "text.hpp"
#include "ui_detail.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace cpl::food {

namespace ui {

// Lookup mutable Order / Delivery references by orderId (since getters return copies).
Order* findMutableOrder(std::vector<Order>& orders, const std::string& orderId) {
    for (auto& o : orders) {
        if (o.orderId == orderId) {
            return &o;
        }
    }
    return nullptr;
}

Delivery* findMutableDelivery(std::vector<Delivery>& deliveries, const std::string& orderId) {
    for (auto& d : deliveries) {
        if (d.orderId == orderId) {
            return &d;
        }
    }
    return nullptr;
}

std::string summarizeOrderItems(const Order& order) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < order.items.size(); ++i) {
        if (i > 0) oss << "、";
        oss << order.items[i].productName << " x" << order.items[i].quantity;
        if (!order.items[i].note.empty()) {
            oss << "(" << order.items[i].note << ")";
        }
    }
    return oss.str();
}

} // namespace ui

namespace {

using namespace ui;

using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

// ============================================================================
// ANSI TrueColor Theme (Christmas Winter Snowfall 24-bit palette)
// ============================================================================
constexpr int kMaxQty         = 99;
constexpr int kMaxFilterWidth = 16;

std::string formatDietTag(const Product& product) {
    std::string tag;
    if (product.isVegetarian) {
        tag += "素";
    }
    if (product.spicyLevel == 1) {
        tag += "辣";
    } else if (product.spicyLevel >= 2) {
        tag += "辣" + std::to_string(product.spicyLevel);
    }
    return tag;
}

std::string formatDietTagColored(const Product& product) {
    std::string out;
    if (product.isVegetarian) {
        out += std::string(ansi::kGreen) + "素" + ansi::kReset;
    }
    if (product.spicyLevel == 1) {
        out += std::string(ansi::kRed) + "辣" + ansi::kReset;
    } else if (product.spicyLevel >= 2) {
        out += std::string(ansi::kRed) + "辣" + std::to_string(product.spicyLevel) + ansi::kReset;
    }
    if (out.empty()) {
        return std::string(ansi::kMuted) + "·" + ansi::kReset;
    }
    return out;
}

std::string orderStatusLabel(OrderStatus st) {
    switch (st) {
        case OrderStatus::PendingSeller:    return "待確認";
        case OrderStatus::Preparing:        return "備餐中";
        case OrderStatus::WaitingDriver:    return "待取餐";
        case OrderStatus::AcceptedByDriver: return "取餐中";
        case OrderStatus::Delivering:       return "配送中";
        case OrderStatus::Completed:        return "已完成";
        case OrderStatus::Cancelled:        return "已取消";
    }
    return "未知";
}

std::string orderStatusLabelLong(OrderStatus st) {
    switch (st) {
        case OrderStatus::PendingSeller:    return "待店家確認";
        case OrderStatus::Preparing:        return "備餐中";
        case OrderStatus::WaitingDriver:    return "等待外送員";
        case OrderStatus::AcceptedByDriver: return "外送員取餐中";
        case OrderStatus::Delivering:       return "配送中";
        case OrderStatus::Completed:        return "已完成";
        case OrderStatus::Cancelled:        return "已取消";
    }
    return "未知";
}

const char* orderStatusColor(OrderStatus st) {
    switch (st) {
        case OrderStatus::PendingSeller:    return ansi::kPrice;
        case OrderStatus::Preparing:        return ansi::kAccent;
        case OrderStatus::WaitingDriver:    return ansi::kGreen;
        case OrderStatus::AcceptedByDriver: return ansi::kAccent;
        case OrderStatus::Delivering:       return ansi::kAccent;
        case OrderStatus::Completed:        return ansi::kGreen;
        case OrderStatus::Cancelled:        return ansi::kRed;
    }
    return ansi::kMuted;
}

std::string roleLabel(Role role) {
    switch (role) {
        case Role::Buyer:  return "買家";
        case Role::Seller: return "賣家";
        case Role::Driver: return "外送員";
    }
    return "未知";
}

std::string renderOrderProgressBar(OrderStatus st) {
    if (st == OrderStatus::Cancelled) {
        return std::string(ansi::kRed) + "   ✖ 訂單已取消" + ansi::kReset;
    }

    int step = 0;
    switch (st) {
        case OrderStatus::PendingSeller:    step = 0; break;
        case OrderStatus::Preparing:        step = 1; break;
        case OrderStatus::WaitingDriver:    step = 2; break;
        case OrderStatus::AcceptedByDriver: step = 2; break;
        case OrderStatus::Delivering:       step = 3; break;
        case OrderStatus::Completed:        step = 4; break;
        case OrderStatus::Cancelled:        step = -1; break;
    }

    constexpr const char* kStages[5] = {"待確認", "備餐中", "待取餐", "配送中", "已完成"};
    std::ostringstream bar;
    bar << "   ";
    for (int i = 0; i < 5; ++i) {
        if (i > 0) {
            bar << (i <= step ? ansi::kGreen : ansi::kMuted) << " ── " << ansi::kReset;
        }
        if (i < step || (i == step && st == OrderStatus::Completed)) {
            bar << ansi::kGreen << "● " << kStages[i] << ansi::kReset;
        } else if (i == step) {
            bar << ansi::kAccent << ansi::kBold << "◉ " << kStages[i] << ansi::kReset;
        } else {
            bar << ansi::kMuted << "○ " << kStages[i] << ansi::kReset;
        }
    }
    return bar.str();
}

// ============================================================================
// CSV Helpers (for loading data/raw/shops.csv & products.csv)
// ============================================================================

bool matchesFilter(const Product& p, const Shop& shop, const std::string& keyword) {
    if (keyword.empty()) {
        return true;
    }
    const std::string kw = toLowerAscii(keyword);
    if (toLowerAscii(p.name).find(kw) != std::string::npos) {
        return true;
    }
    const auto& category = p.category.empty() ? shop.category : p.category;
    if (toLowerAscii(category).find(kw) != std::string::npos) {
        return true;
    }
    if (toLowerAscii(formatDietTag(p)).find(kw) != std::string::npos) {
        return true;
    }
    if (toLowerAscii(p.allergens).find(kw) != std::string::npos) {
        return true;
    }
    return false;
}

bool isFavoriteShop(const BuyerPreferences& prefs, const std::string& shopId) {
    return std::find(prefs.favoriteShopIds.begin(), prefs.favoriteShopIds.end(), shopId) !=
           prefs.favoriteShopIds.end();
}

// ============================================================================
// Dual-Panel Buyer Ordering View
// ============================================================================

struct IndexedDish {
    int menuIndex = 0; // Stable 1-based index within current shop's available menu.
    const Product* product = nullptr;
};

std::string buildOrderScreen(const User& currentUser,
                             const BuyerPreferences& prefs,
                             const Shop& currentShop,
                             std::size_t shopPos,
                             std::size_t totalOpenShops,
                             const std::vector<Product>& shopMenu,
                             const Cart& cart,
                             const std::string& status,
                             StatusKind statusKind,
                             int orderCount,
                             const std::string& filter) {
    std::ostringstream frame;

    const std::string rightMeta = "買家: " + currentUser.username + "  •  訂單: " + std::to_string(orderCount);
    frame << renderBanner("買家點餐", rightMeta);

    std::vector<IndexedDish> shown;
    shown.reserve(shopMenu.size());
    for (std::size_t i = 0; i < shopMenu.size(); ++i) {
        if (matchesFilter(shopMenu[i], currentShop, filter)) {
            shown.push_back(IndexedDish{static_cast<int>(i + 1), &shopMenu[i]});
        }
    }

    // Left Panel (Menu)
    std::vector<std::string> left;
    const std::string favMark = isFavoriteShop(prefs, currentShop.shopId)
                                    ? (std::string(ansi::kPrice) + "★ " + ansi::kReset)
                                    : "";
    const std::string shopBadge = std::string(ansi::kBadgeBlue) + ansi::kBold + " MENU " + ansi::kReset +
                                  " " + favMark + ansi::kAccent + currentShop.name +
                                  ansi::kMuted + " (" + std::to_string(shopPos + 1) + "/" +
                                  std::to_string(totalOpenShops) + ")" + ansi::kReset;
    left.push_back(boxTop(shopBadge, kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) +
                          "編號 分類   品項                  標籤      單價" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));

    if (shown.empty()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "      目前沒有符合條件的上架餐點" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    } else {
        for (const auto& entry : shown) {
            const Product& p = *entry.product;
            const auto& category = p.category.empty() ? currentShop.category : p.category;
            const std::string cat = category.empty() ? "精選" : category;
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(entry.menuIndex) << ansi::kReset << " "
                << ansi::kMuted << padRight(cat, 6) << ansi::kReset << " "
                << ansi::kText << padRight(p.name, 21) << ansi::kReset << " "
                << padRight(formatDietTagColored(p), 5) << " "
                << ansi::kPrice << padLeft(formatMoney(p.price), 8) << ansi::kReset;
            left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
        }
    }

    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    {
        std::ostringstream info;
        if (filter.empty()) {
            info << ansi::kMuted << "顯示全部 " << shown.size() << " 項餐點";
            if (!currentShop.address.empty()) {
                info << "  •  " << currentShop.address;
            }
            info << ansi::kReset;
        } else {
            info << ansi::kAccent << ansi::kBold << "篩選：「" << filter << "」共 "
                 << shown.size() << " / " << shopMenu.size() << " 項"
                 << ansi::kReset << ansi::kMuted << "（單獨輸入 f 清除）" << ansi::kReset;
        }
        left.push_back(boxRow(info.str(), kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxRow(std::string(ansi::kAccent) + "快速點餐：" + ansi::kText + "a 1 2 少冰" +
                          ansi::kMuted + "（編號 數量 備註）｜" + ansi::kText + "c" + ansi::kMuted + " 結帳" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kAccent) + "更多功能：" + ansi::kText + "f soy" +
                          ansi::kMuted + " 搜過敏原/素/辣｜" + ansi::kText + "h" + ansi::kMuted + " 完整教學" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel (Cart — reuses cpl::food::Cart::totalPrice())
    long long itemCount = 0;
    for (const auto& ci : cart.items) {
        itemCount += ci.quantity;
    }

    std::vector<std::string> right;
    const std::string cartTitle = std::string(ansi::kBadgeGreen) + ansi::kBold + " CART " + ansi::kReset +
                                  ansi::kGreen + " 購物車 (" + std::to_string(itemCount) + ")" + ansi::kReset;
    right.push_back(boxTop(cartTitle, kRightW, ansi::kBorderCart));

    if (cart.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "        目前購物車是空的" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "      從左側輸入編號加入餐點" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    } else {
        std::map<std::string, int> idToIndex;
        for (std::size_t i = 0; i < shopMenu.size(); ++i) {
            idToIndex[shopMenu[i].productId] = static_cast<int>(i + 1);
        }

        for (const auto& ci : cart.items) {
            const long long subLL = static_cast<long long>(ci.unitPrice) * static_cast<long long>(ci.quantity);
            const int sub = static_cast<int>(std::min<long long>(subLL, std::numeric_limits<int>::max()));
            const auto it = idToIndex.find(ci.productId);
            const std::string idxTag = (it != idToIndex.end())
                                           ? formatIndexBracket(it->second)
                                           : "[--]";
            std::ostringstream row;
            row << ansi::kGreen << "▸ " << ansi::kReset
                << ansi::kAccent << idxTag << ansi::kReset << " "
                << ansi::kText << padRight(ci.productName, 15) << ansi::kReset << " "
                << ansi::kMuted << "x" << padLeft(std::to_string(ci.quantity), 3) << ansi::kReset << " "
                << ansi::kPrice << padLeft(formatMoney(sub), 8) << ansi::kReset;
            right.push_back(boxRow(row.str(), kRightW, ansi::kBorderCart));

            if (!ci.note.empty()) {
                right.push_back(boxRow(std::string(ansi::kMuted) + "   ↳ " + ci.note + ansi::kReset,
                                       kRightW, ansi::kBorderCart));
            }
        }
    }

    // Align bottom borders of both panels regardless of which side is taller.
    const std::size_t targetBodyRows = std::max(left.size(), right.size() + 2);
    while (left.size() < targetBodyRows) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    while (right.size() + 2 < targetBodyRows) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        const std::string label = "總計金額";
        const std::string totalStr = formatMoney(cart.totalPrice());
        const int innerUsable = kRightW - 2;
        const int spaceBetween = std::max(1, innerUsable - visibleWidth(label) - visibleWidth(totalStr));
        std::ostringstream totalRow;
        totalRow << ansi::kBold << ansi::kText << label << ansi::kReset
                 << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                 << ansi::kBold << ansi::kPrice << totalStr << ansi::kReset;
        right.push_back(boxRow(totalRow.str(), kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("a 1 2 少冰", "加入(可加備註)")
          << keycap("m 1 3", "改量")
          << keycap("r 1", "移除")
          << keycap("x", "清空")
          << keycap("i 1", "看詳情")
          << keycap("p 200", "湊單") << "\n"
          << " "
          << keycap("f 素", "篩選")
          << keycap("z", "排序")
          << keycap("s", "切店")
          << keycap("v", "收藏")
          << keycap("g", "隨機")
          << keycap("l", "再點")
          << keycap("o", "訂單")
          << keycap("c", "結帳")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

// Sub-view: Shop Selector (Buyer)
std::size_t runShopSelector(const std::vector<Shop>& openShops,
                            const std::vector<Product>& allProducts,
                            const BuyerPreferences& prefs,
                            std::size_t currentIdx,
                            Cart& cart,
                            std::string& outStatus,
                            StatusKind& outKind) {
    std::string msg = "請輸入店家編號（1-" + std::to_string(openShops.size()) + "），或按 Enter 返回。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        std::ostringstream frame;
        frame << renderBanner("切換餐廳", "營業中: " + std::to_string(openShops.size()) + " 家");

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " SHOPS " + ansi::kReset +
                        ansi::kAccent + " 選擇營業中店家" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow(std::string(ansi::kMuted) +
                        "編號 分類    店家名稱                   品項  地址" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';

        for (std::size_t i = 0; i < openShops.size(); ++i) {
            const Shop& s = openShops[i];
            const std::size_t dishCount = getAvailableProductsByShop(allProducts, s.shopId).size();
            const std::string cat = s.category.empty() ? "餐飲" : s.category;
            const std::string marker = isFavoriteShop(prefs, s.shopId) ? "★"
                                       : (i == currentIdx ? "▸" : " ");
            const char* markerColor = isFavoriteShop(prefs, s.shopId) ? ansi::kPrice : ansi::kAccent;
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset
                << markerColor << marker << ansi::kReset
                << ansi::kMuted << padRight(cat, 6) << ansi::kReset << "  "
                << ansi::kText << padRight(s.name, 24) << ansi::kReset << "  "
                << ansi::kGreen << padLeft(std::to_string(dishCount) + "項", 5) << ansi::kReset << "  "
                << ansi::kMuted << s.address << ansi::kReset;
            frame << boxRow(row.str(), innerW, ansi::kBorderAccent) << '\n';
        }
        frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("1-" + std::to_string(openShops.size()), "選擇店家")
              << keycap("Enter", "返回菜單") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;

        std::string line;
        if (!std::getline(std::cin, line)) {
            return currentIdx;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "b" || line == "q") {
            outStatus = "已返回「" + openShops[currentIdx].name + "」";
            outKind = StatusKind::Info;
            return currentIdx;
        }

        int choice = 0;
        if (!parseInt(line, choice) || choice < 1 || choice > static_cast<int>(openShops.size())) {
            msg = "請輸入有效的店家編號（1-" + std::to_string(openShops.size()) + "）";
            msgKind = StatusKind::Error;
            continue;
        }

        const std::size_t targetIdx = static_cast<std::size_t>(choice - 1);
        if (targetIdx == currentIdx) {
            outStatus = "目前已在「" + openShops[currentIdx].name + "」";
            outKind = StatusKind::Info;
            return currentIdx;
        }
        if (!cart.empty() && cart.shopId != openShops[targetIdx].shopId) {
            clearCart(cart);
            outStatus = "已切換至「" + openShops[targetIdx].name + "」（已清空原店家購物車）";
            outKind = StatusKind::Info;
            return targetIdx;
        }
        outStatus = "已切換至「" + openShops[targetIdx].name + "」";
        outKind = StatusKind::Ok;
        return targetIdx;
    }
}

// Sub-view: Buyer Order History (live reflects Seller status updates + supports cancelBuyerOrder)
void showOrderHistory(const User& currentUser,
                      const std::vector<Shop>& shops,
                      std::vector<Order>& orders,
                      std::vector<Delivery>& deliveries) {
    std::map<std::string, std::string> shopNames;
    for (const auto& s : shops) {
        shopNames[s.shopId] = s.name;
    }

    std::string msg = "輸入 c <序號> 可取消「待店家確認」的訂單，或按 Enter 返回點餐畫面。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        std::vector<Order> myOrders = getOrdersByBuyer(orders, currentUser.userId);
        std::reverse(myOrders.begin(), myOrders.end()); // newest first
        const BuyerOrderStats stats = summarizeBuyerOrders(orders, currentUser.userId);
        const int spendClamped = static_cast<int>(
            std::min<long long>(stats.totalSpend, std::numeric_limits<int>::max()));

        std::ostringstream frame;
        frame << renderBanner("訂單紀錄", currentUser.username + "  •  共 " +
                              std::to_string(stats.totalOrders) + " 筆  •  消費 " +
                              formatMoney(spendClamped));

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeAmber) + ansi::kBold + " ORDERS " + ansi::kReset +
                        ansi::kPrice + " 我的訂單" + ansi::kReset + ansi::kMuted +
                        "（進行中 " + std::to_string(stats.activeOrders) +
                        " / 完成 " + std::to_string(stats.completedOrders) +
                        " / 取消 " + std::to_string(stats.cancelledOrders) + "）" + ansi::kReset,
                        innerW, ansi::kBorderAmber) << '\n';

        if (myOrders.empty()) {
            frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + "目前還沒有任何訂單紀錄，快去點餐吧！" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';
        } else {
            for (std::size_t i = 0; i < myOrders.size(); ++i) {
                const Order& o = myOrders[i];
                const std::string sName = shopNames.contains(o.shopId) ? shopNames[o.shopId] : o.shopId;
                std::ostringstream leftHeader;
                leftHeader << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                           << ansi::kBold << ansi::kAccent << o.orderId << ansi::kReset << "  "
                           << ansi::kText << padRight(sName, 20) << ansi::kReset << "  "
                           << orderStatusColor(o.status) << "[" << orderStatusLabelLong(o.status) << "]" << ansi::kReset << "  "
                           << ansi::kMuted << padRight(o.createdAt, 16) << ansi::kReset;
                const std::string totalStr = formatMoney(o.totalPrice);
                const std::string leftStr = leftHeader.str();
                const int spaceBetween = std::max(1, (innerW - 2) - visibleWidth(leftStr) - visibleWidth(totalStr));
                std::ostringstream header;
                header << leftStr << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                       << ansi::kBold << ansi::kPrice << totalStr << ansi::kReset;
                frame << boxRow(header.str(), innerW, ansi::kBorderAmber) << '\n';

                frame << boxRow(std::string(ansi::kMuted) + "   " + summarizeOrderItems(o) + ansi::kReset,
                                innerW, ansi::kBorderAmber) << '\n';
                frame << boxRow(renderOrderProgressBar(o.status), innerW, ansi::kBorderAmber) << '\n';
                if (i + 1 < myOrders.size()) {
                    frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
                }
            }
        }

        frame << boxBottom(innerW, ansi::kBorderAmber) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("c 序號", "取消待確認訂單")
              << keycap("Enter", "返回點餐畫面") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "q" || line == "b") {
            return;
        }
        std::istringstream iss(line);
        std::string subCmd;
        std::string idxToken;
        std::string extra;
        iss >> subCmd >> idxToken >> extra;
        subCmd = toLowerAscii(subCmd);
        int idx = 0;
        if (subCmd != "c" || !parseInt(idxToken, idx) || !extra.empty() ||
            idx < 1 || idx > static_cast<int>(myOrders.size())) {
            msg = "格式錯誤，請輸入 c <序號> 取消待確認訂單，或按 Enter 返回。";
            msgKind = StatusKind::Error;
            continue;
        }
        const std::string targetOrderId = myOrders[static_cast<std::size_t>(idx - 1)].orderId;
        Order* mutOrder = findMutableOrder(orders, targetOrderId);
        Delivery* mutDelivery = findMutableDelivery(deliveries, targetOrderId);
        if (mutOrder == nullptr || mutDelivery == nullptr) {
            msg = "找不到訂單 " + targetOrderId + " 或其外送紀錄。";
            msgKind = StatusKind::Error;
            continue;
        }
        std::string errMsg;
        if (!cancelBuyerOrder(currentUser.userId, *mutOrder, *mutDelivery, errMsg)) {
            msg = errMsg;
            msgKind = StatusKind::Error;
        } else {
            msg = "已取消訂單 " + targetOrderId + "。";
            msgKind = StatusKind::Ok;
        }
    }
}

// ============================================================================
// Dual-Panel Seller Management View
// ============================================================================

std::string buildSellerScreen(const User& currentUser,
                              const Shop& shop,
                              std::size_t shopPos,
                              std::size_t totalOwnedShops,
                              const std::vector<Product*>& shopProducts,
                              const std::vector<Order>& allShopOrders,
                              const std::vector<Order>& visibleOrders,
                              bool activeOrdersOnly,
                              const std::string& status,
                              StatusKind statusKind) {
    std::ostringstream frame;

    int pendingCount = 0;
    for (const auto& o : allShopOrders) {
        if (o.status == OrderStatus::PendingSeller) {
            ++pendingCount;
        }
    }
    const std::string rightMeta = "賣家: " + currentUser.username + "  •  待處理: " + std::to_string(pendingCount);
    frame << renderBanner("賣家管理後台", rightMeta);

    // Left Panel (Products — all items, including off-shelf)
    std::vector<std::string> left;
    const std::string openBadge = shop.isOpen
                                      ? (std::string(ansi::kBadgeGreen) + ansi::kBold + " 營業中 " + ansi::kReset)
                                      : (std::string(ansi::kBadgeRed) + ansi::kBold + " 休息中 " + ansi::kReset);
    const std::string shopTitle = std::string(ansi::kBadgeBlue) + ansi::kBold + " SHOP " + ansi::kReset +
                                  " " + openBadge + " " + ansi::kAccent + shop.name +
                                  (totalOwnedShops > 1
                                       ? (ansi::kMuted + std::string(" (") + std::to_string(shopPos + 1) + "/" +
                                          std::to_string(totalOwnedShops) + ")" + ansi::kReset)
                                       : std::string(ansi::kReset));
    left.push_back(boxTop(shopTitle, kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) +
                          "編號 狀態 品項                              單價" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));

    if (shopProducts.empty()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "         尚無商品，請輸入 a 新增餐點" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    } else {
        for (std::size_t i = 0; i < shopProducts.size(); ++i) {
            const Product& p = *shopProducts[i];
            const std::string stLabel = p.isAvailable
                                            ? (std::string(ansi::kGreen) + "上架" + ansi::kReset)
                                            : (std::string(ansi::kRed) + "下架" + ansi::kReset);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << stLabel << " "
                << (p.isAvailable ? ansi::kText : ansi::kMuted) << padRight(p.name, 30) << ansi::kReset << " "
                << ansi::kPrice << padLeft(formatMoney(p.price), 7) << ansi::kReset;
            left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
        }
    }

    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    {
        int availableCount = 0;
        for (const Product* p : shopProducts) {
            if (p->isAvailable) ++availableCount;
        }
        std::ostringstream info;
        info << ansi::kMuted << "上架 " << availableCount << " / " << shopProducts.size()
             << " 項  •  " << (shop.isOpen ? "買家可瀏覽下單" : "目前已對買家隱藏")
             << ansi::kReset;
        left.push_back(boxRow(info.str(), kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxRow(std::string(ansi::kPrice) + "處理訂單：" + ansi::kText + "y 1" +
                          ansi::kMuted + " 接單 → " + ansi::kText + "d 1" + ansi::kMuted + " 備餐完成（通知外送員）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kPrice) + "管理商品：" + ansi::kText + "a" +
                          ansi::kMuted + " 新增｜" + ansi::kText + "e 1" + ansi::kMuted + " 改價｜" +
                          ansi::kText + "m 1" + ansi::kMuted + " 屬性｜" + ansi::kText + "h" + ansi::kMuted + " 教學" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel (Orders — newest first, index matches y/n/d/i commands)
    std::vector<std::string> right;
    const std::string filterTag = activeOrdersOnly
                                      ? (std::string(ansi::kBadgeBlue) + ansi::kBold + " 進行中 " + ansi::kReset)
                                      : (std::string(ansi::kMuted) + "全部" + ansi::kReset);
    const std::string countLabel = activeOrdersOnly
                                       ? (" (" + std::to_string(visibleOrders.size()) + "/" +
                                          std::to_string(allShopOrders.size()) + ")")
                                       : (" (" + std::to_string(allShopOrders.size()) + ")");
    const std::string ordBadge = std::string(ansi::kBadgeAmber) + ansi::kBold + " ORDERS " + ansi::kReset +
                                 ansi::kPrice + countLabel + ansi::kReset + " " + filterTag;
    right.push_back(boxTop(ordBadge, kRightW, ansi::kBorderAmber));

    if (visibleOrders.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderAmber));
        if (activeOrdersOnly && !allShopOrders.empty()) {
            right.push_back(boxRow(std::string(ansi::kMuted) + "     目前沒有待處理／進行中訂單" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
            right.push_back(boxRow(std::string(ansi::kMuted) + "       輸入 f 切換顯示全部訂單" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
        } else {
            right.push_back(boxRow(std::string(ansi::kMuted) + "           目前尚無訂單" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
            right.push_back(boxRow(std::string(ansi::kMuted) + "     買家下單後會即時顯示於此" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
        }
    } else {
        for (std::size_t i = 0; i < visibleOrders.size(); ++i) {
            const Order& o = visibleOrders[i];
            std::ostringstream leftPart;
            leftPart << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                     << ansi::kText << o.orderId << ansi::kReset << " "
                     << orderStatusColor(o.status) << "[" << orderStatusLabel(o.status) << "]" << ansi::kReset;
            const std::string leftStr = leftPart.str();
            const std::string totalStr = formatMoney(o.totalPrice);
            const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(leftStr) - visibleWidth(totalStr));
            std::ostringstream head;
            head << leftStr << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                 << ansi::kBold << ansi::kPrice << totalStr << ansi::kReset;
            right.push_back(boxRow(head.str(), kRightW, ansi::kBorderAmber));
            right.push_back(boxRow(std::string(ansi::kMuted) + "   " + summarizeOrderItems(o) + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
        }
    }

    const std::size_t targetBodyRows = std::max(left.size(), right.size() + 2);
    while (left.size() < targetBodyRows) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    while (right.size() + 2 < targetBodyRows) {
        right.push_back(boxRow("", kRightW, ansi::kBorderAmber));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderAmber));
    {
        const long long activeRevenue = calculateShopRevenueStats(allShopOrders, shop.shopId).activeRevenue;
        const int revClamped = static_cast<int>(std::min<long long>(activeRevenue, std::numeric_limits<int>::max()));
        const std::string label = "有效訂單金額";
        const std::string revStr = formatMoney(revClamped);
        const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(label) - visibleWidth(revStr));
        std::ostringstream revRow;
        revRow << ansi::kBold << ansi::kText << label << ansi::kReset
               << std::string(static_cast<std::size_t>(spaceBetween), ' ')
               << ansi::kBold << ansi::kPrice << revStr << ansi::kReset;
        right.push_back(boxRow(revRow.str(), kRightW, ansi::kBorderAmber));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderAmber));

    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("t", "開關店")
          << keycap("a", "新增")
          << keycap("e 1", "改價")
          << keycap("m 1", "屬性")
          << keycap("u 1", "上下架")
          << keycap("x 1", "刪除")
          << keycap("p 10", "調價%")
          << keycap("w", "店資訊")
          << keycap("s", "分店") << "\n"
          << " "
          << keycap("y 1", "接單")
          << keycap("n 1", "拒單")
          << keycap("d 1", "備餐完")
          << keycap("f", activeOrdersOnly ? "全部訂單" : "只看進行中")
          << keycap("i 1", "詳情")
          << keycap("k", "營收")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

std::size_t runSellerShopSelector(const std::vector<Shop*>& ownedShops,
                                  const std::vector<Product>& allProducts,
                                  const std::vector<Order>& orders,
                                  std::size_t currentIdx,
                                  std::string& outStatus,
                                  StatusKind& outKind) {
    std::string msg = "請輸入分店編號（1-" + std::to_string(ownedShops.size()) + "），或按 Enter 返回。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        std::ostringstream frame;
        frame << renderBanner("切換管理分店", "分店數: " + std::to_string(ownedShops.size()));

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " SHOPS " + ansi::kReset +
                        ansi::kAccent + " 我的店家列表" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow(std::string(ansi::kMuted) +
                        "編號 狀態   店家名稱                     商品   總單  待處理" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';

        for (std::size_t i = 0; i < ownedShops.size(); ++i) {
            const Shop& s = *ownedShops[i];
            int prodCount = 0;
            for (const auto& p : allProducts) {
                if (p.shopId == s.shopId) ++prodCount;
            }
            const auto sOrders = getOrdersByShop(orders, s.shopId);
            int pending = 0;
            for (const auto& o : sOrders) {
                if (o.status == OrderStatus::PendingSeller) ++pending;
            }
            const std::string stLabel = s.isOpen
                                            ? (std::string(ansi::kGreen) + "營業中" + ansi::kReset)
                                            : (std::string(ansi::kRed) + "休息中" + ansi::kReset);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << stLabel << " "
                << ansi::kText << padRight(s.name, 26) << ansi::kReset << " "
                << ansi::kMuted << padLeft(std::to_string(prodCount) + "項", 5) << ansi::kReset << "  "
                << ansi::kMuted << padLeft(std::to_string(sOrders.size()) + "筆", 5) << ansi::kReset << "  "
                << (pending > 0 ? ansi::kPrice : ansi::kMuted) << padLeft(std::to_string(pending) + "筆", 5) << ansi::kReset;
            frame << boxRow(row.str(), innerW, ansi::kBorderAccent) << '\n';
        }
        frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("1-" + std::to_string(ownedShops.size()), "選擇分店")
              << keycap("Enter", "返回後台") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return currentIdx;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "b" || line == "q") {
            return currentIdx;
        }
        int choice = 0;
        if (!parseInt(line, choice) || choice < 1 || choice > static_cast<int>(ownedShops.size())) {
            msg = "請輸入有效的分店編號（1-" + std::to_string(ownedShops.size()) + "）";
            msgKind = StatusKind::Error;
            continue;
        }
        const std::size_t nextIdx = static_cast<std::size_t>(choice - 1);
        outStatus = "已切換管理分店至「" + ownedShops[nextIdx]->name + "」";
        outKind = StatusKind::Ok;
        return nextIdx;
    }
}

bool createShopForSeller(const User& currentUser, std::vector<Shop>& shops) {
    std::cout << renderBanner("建立新店家", currentUser.username)
              << renderStatusBox("此賣家帳號尚未建立店家，請先填寫店家資訊（直接按 Enter 可取消）。", StatusKind::Info)
              << std::flush;
    const std::string name = readLineTrimmed(std::string(ansi::kAccent) + "❯ 店家名稱: " + ansi::kReset);
    if (name.empty()) {
        return false;
    }
    const std::string address = readLineTrimmed(std::string(ansi::kAccent) + "❯ 店家地址: " + ansi::kReset);
    const std::string category = readLineTrimmed(std::string(ansi::kAccent) + "❯ 餐點分類（例：便當、麵食）: " + ansi::kReset);

    std::vector<std::string> ids;
    ids.reserve(shops.size());
    for (const auto& s : shops) {
        ids.push_back(s.shopId);
    }
    const std::string shopId = Storage::nextId("S", ids);
    shops.push_back(Shop{shopId, currentUser.userId, name, address, true, category.empty() ? "精選" : category});
    return true;
}

// ============================================================================
// Main Hub View (Buyer <-> Seller live switch + Login/Register)
// ============================================================================

const User* findDefaultUserByRole(const std::vector<User>& users, Role role) {
    for (const auto& u : users) {
        if (u.role == role) {
            return &u;
        }
    }
    return nullptr;
}

std::string buildMainMenuScreen(const User& activeBuyer,
                                const User& activeSeller,
                                const User& activeDriver,
                                const std::vector<Shop>& shops,
                                const std::vector<Product>& products,
                                const std::vector<Order>& orders,
                                const std::string& status,
                                StatusKind statusKind) {
    const std::size_t openShopCount = getOpenShops(shops).size();
    std::size_t availProdCount = 0;
    for (const auto& p : products) {
        if (p.isAvailable) ++availProdCount;
    }
    int pendingOrders = 0;
    int waitingDriverOrders = 0;
    int activeOrders = 0;
    for (const auto& o : orders) {
        if (o.status == OrderStatus::PendingSeller) ++pendingOrders;
        if (o.status == OrderStatus::WaitingDriver) ++waitingDriverOrders;
        if (o.status != OrderStatus::Completed && o.status != OrderStatus::Cancelled) ++activeOrders;
    }

    std::ostringstream frame;
    frame << renderBanner("C++23 ANSI TUI  •  主選單", "訂單: " + std::to_string(orders.size()) +
                          "  •  待確認: " + std::to_string(pendingOrders) +
                          "  •  待取餐: " + std::to_string(waitingDriverOrders));

    const int innerW = kTotalW - 2;
    std::vector<std::string> left;
    left.push_back(boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " ROLES " + ansi::kReset +
                          ansi::kAccent + " 選擇操作模式" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kAccent) + ansi::kBold + "[ 1] " + ansi::kReset +
                          ansi::kText + "買家端  " + ansi::kReset +
                          ansi::kMuted + "瀏覽菜單、購物車、結帳（" + activeBuyer.username + "）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kPrice) + ansi::kBold + "[ 2] " + ansi::kReset +
                          ansi::kText + "賣家端  " + ansi::kReset +
                          ansi::kMuted + "開關店、管理商品與接單（" + activeSeller.username + "）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kSnowIce) + ansi::kBold + "[ 3] " + ansi::kReset +
                          ansi::kText + "外送員  " + ansi::kReset +
                          ansi::kMuted + "接單、取餐、配送與收益（" + activeDriver.username + "）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ 4] " + ansi::kReset +
                          ansi::kText + "帳號登入  " + ansi::kReset +
                          ansi::kMuted + "切換買家／賣家／外送員帳號" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ 5] " + ansi::kReset +
                          ansi::kText + "註冊新帳號" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kSnowIce) + ansi::kBold + "[ *] " + ansi::kReset +
                          ansi::kText + "聖誕雪景  " + ansi::kReset +
                          ansi::kMuted + "切換飄雪／暴風雪／關閉" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ h] " + ansi::kReset +
                          ansi::kText + "使用教學  " + ansi::kReset +
                          ansi::kMuted + "30秒快速上手・完整三角色流程" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    std::vector<std::string> right;
    right.push_back(boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " LIVE " + ansi::kReset +
                           ansi::kGreen + " 即時系統狀態" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "營業中店家    " + ansi::kReset +
                           ansi::kGreen + ansi::kBold + std::to_string(openShopCount) +
                           ansi::kMuted + " / " + std::to_string(shops.size()) + " 家" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "上架餐點數    " + ansi::kReset +
                           ansi::kText + ansi::kBold + std::to_string(availProdCount) +
                           ansi::kMuted + " / " + std::to_string(products.size()) + " 項" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "進行中訂單    " + ansi::kReset +
                           ansi::kAccent + ansi::kBold + std::to_string(activeOrders) + " 筆" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "待賣家確認    " + ansi::kReset +
                           (pendingOrders > 0 ? ansi::kPrice : ansi::kMuted) + ansi::kBold +
                           std::to_string(pendingOrders) + " 筆" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "待外送接單    " + ansi::kReset +
                           (waitingDriverOrders > 0 ? ansi::kGreen : ansi::kMuted) + ansi::kBold +
                           std::to_string(waitingDriverOrders) + " 筆" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "聖誕雪景      " + ansi::kReset +
                           ansi::kSnowIce + ansi::kBold + snowModeLabel(currentSnowMode()) + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        const int t = snowTick();
        const char* o1 = (t % 2 == 0) ? ansi::kXmasRed : ansi::kXmasGold;
        const char* o2 = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowIce;
        const char* star = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowBright;
        // Pure 1-cell ASCII tree so alignment is strictly straight on every terminal.
        right.push_back(boxRow(std::string("   ") + star + ansi::kBold + "*" + ansi::kReset + "     " +
                               ansi::kMuted + "聖誕限定下雪版" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string("  ") + ansi::kXmasGreen + "/" + o1 + "o" + ansi::kXmasGreen + "\\" + ansi::kReset + "    " +
                               ansi::kMuted + "按 Enter 更新雪景" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(" ") + ansi::kXmasGreen + "/" + o2 + "*" + ansi::kXmasGreen + "+" + o1 + "o" + ansi::kXmasGreen + "\\" + ansi::kReset + "   " +
                               ansi::kMuted + "輸入 * 切換飄雪／暴風雪" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string("  ") + ansi::kPrice + "|#|" + ansi::kReset + "    " +
                               ansi::kMuted + "三個角色共用即時訂單資料" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    (void)innerW;
    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);
    frame << renderSnowGround(kTotalW) << '\n';

    frame << " "
          << keycap("1", "買家點餐")
          << keycap("2", "賣家後台")
          << keycap("3", "外送員")
          << keycap("4", "登入")
          << keycap("5", "註冊")
          << keycap("h", "教學")
          << keycap("*", "雪景")
          << keycap("q", "離開") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

} // namespace

// ============================================================================
// Public Interface (include/ui.hpp)
// ============================================================================

std::string readLineTrimmed(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) {
        return "";
    }
    return trim(stripCr(line));
}

bool readIntInRange(const std::string& prompt, int minVal, int maxVal, int& outVal) {
    if (minVal > maxVal) {
        return false;
    }
    constexpr int kMaxAttempts = 5;
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        std::cout << prompt << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return false;
        }
        const std::string raw = trim(stripCr(line));
        const std::string lower = toLowerAscii(raw);
        if (lower == "q" || lower == "cancel") {
            return false;
        }
        int parsed = 0;
        if (parseInt(raw, parsed) && parsed >= minVal && parsed <= maxVal) {
            outVal = parsed;
            return true;
        }
        std::cout << ansi::kRed << "✖ 請輸入 " << minVal << " 到 " << maxVal
                  << " 之間的整數（或輸入 q 取消）\n" << ansi::kReset;
    }
    return false;
}

bool loginFlow(const std::vector<User>& users, User& outLoggedInUser) {
    std::cout << renderBanner("帳號登入", "Login");
    const std::string username = readLineTrimmed(std::string(ansi::kAccent) + "❯ 帳號: " + ansi::kReset);
    const std::string password = readLineTrimmed(std::string(ansi::kAccent) + "❯ 密碼: " + ansi::kReset);
    for (const auto& u : users) {
        if (u.username == username && u.password == password) {
            outLoggedInUser = u;
            return true;
        }
    }
    return false;
}

bool registerFlow(std::vector<User>& users, User& outNewUser) {
    std::cout << renderBanner("註冊帳號", "Register");
    const std::string username = readLineTrimmed(std::string(ansi::kAccent) + "❯ 新帳號: " + ansi::kReset);
    if (username.empty()) {
        return false;
    }
    for (const auto& u : users) {
        if (u.username == username) {
            return false;
        }
    }
    const std::string password = readLineTrimmed(std::string(ansi::kAccent) + "❯ 密碼: " + ansi::kReset);
    if (password.empty()) {
        return false;
    }
    int roleChoice = 1;
    if (!readIntInRange("選擇角色 [1] 買家  [2] 賣家  [3] 外送員: ", 1, 3, roleChoice)) {
        return false;
    }
    Role role = Role::Buyer;
    if (roleChoice == 2) role = Role::Seller;
    if (roleChoice == 3) role = Role::Driver;

    std::vector<std::string> ids;
    ids.reserve(users.size());
    for (const auto& u : users) {
        ids.push_back(u.userId);
    }
    outNewUser = User{Storage::nextId("U", ids), username, password, role};
    users.push_back(outNewUser);
    return true;
}

void runBuyerMenu(const User& currentUser,
                  BuyerPreferences& prefs,
                  std::vector<Shop>& shops,
                  std::vector<Product>& products,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries) {
    std::vector<Shop> openShops = getOpenShops(shops);
    if (openShops.empty()) {
        std::cout << renderBanner("買家點餐", currentUser.username)
                  << renderStatusBox("目前沒有營業中的店家，請等待賣家開店。", StatusKind::Info)
                  << " " << keycap("Enter", "返回主選單") << "\n\n"
                  << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset << std::flush;
        std::string dummy;
        std::getline(std::cin, dummy);
        return;
    }

    std::size_t currentShopIdx = 0;
    Cart cart;
    std::string filter;
    int sortMode = 0; // 0: default, 1: PriceAsc, 2: PriceDesc, 3: NameAsc
    std::string status = "歡迎！先輸入 a 1 1 加入餐點，選好後輸入 c 結帳（輸入 h 看完整教學）";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        // Refresh open shops so Seller opening/closing a shop reflects live.
        const std::string activeShopId = openShops[currentShopIdx].shopId;
        openShops = getOpenShops(shops);
        if (openShops.empty()) {
            break;
        }
        auto sit = std::find_if(openShops.begin(), openShops.end(),
                                [&](const Shop& s) { return s.shopId == activeShopId; });
        currentShopIdx = (sit != openShops.end())
                             ? static_cast<std::size_t>(std::distance(openShops.begin(), sit))
                             : 0;

        const Shop& currentShop = openShops[currentShopIdx];
        std::vector<Product> shopMenu = getAvailableProductsByShop(products, currentShop.shopId);
        if (sortMode == 1) {
            shopMenu = sortProducts(shopMenu, ProductSortOrder::PriceAsc);
        } else if (sortMode == 2) {
            shopMenu = sortProducts(shopMenu, ProductSortOrder::PriceDesc);
        } else if (sortMode == 3) {
            shopMenu = sortProducts(shopMenu, ProductSortOrder::NameAsc);
        }
        const int myOrderCount = static_cast<int>(getOrdersByBuyer(orders, currentUser.userId).size());

        std::cout << buildOrderScreen(currentUser, prefs, currentShop, currentShopIdx, openShops.size(),
                                      shopMenu, cart, status, statusKind, myOrderCount, filter)
                  << std::flush;

        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
        line = stripCr(line);
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }
        cmd = toLowerAscii(cmd);

        statusKind = StatusKind::Ok;

        if (cmd == "q" || cmd == "quit" || cmd == "b") {
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(std::cin, std::cout, TutorialPage::Buyer);
            status = "已返回點餐畫面（試試看輸入 a 1 2 少冰 加入購物車）";
            statusKind = StatusKind::Info;
        } else if (cmd == "s" || cmd == "shop") {
            std::string arg;
            std::string extra;
            iss >> arg >> extra;
            if (!arg.empty()) {
                int target = 0;
                if (!extra.empty() || !parseInt(arg, target) ||
                    target < 1 || target > static_cast<int>(openShops.size())) {
                    status = "格式錯誤，請輸入 s（開啟選單）或 s <1-" +
                             std::to_string(openShops.size()) + ">";
                    statusKind = StatusKind::Error;
                    continue;
                }
                const std::size_t nextIdx = static_cast<std::size_t>(target - 1);
                if (nextIdx != currentShopIdx) {
                    const bool cleared = !cart.empty() && cart.shopId != openShops[nextIdx].shopId;
                    if (cleared) clearCart(cart);
                    currentShopIdx = nextIdx;
                    filter.clear();
                    status = "已切換至「" + openShops[currentShopIdx].name + "」" +
                             (cleared ? "（已清空原店家購物車）" : "");
                } else {
                    status = "目前已在「" + openShops[currentShopIdx].name + "」";
                    statusKind = StatusKind::Info;
                }
            } else {
                const std::size_t prevIdx = currentShopIdx;
                currentShopIdx = runShopSelector(openShops, products, prefs, currentShopIdx, cart, status, statusKind);
                if (currentShopIdx != prevIdx) {
                    filter.clear();
                }
            }
        } else if (cmd == "v" || cmd == "fav") {
            bool isNowFav = false;
            std::string errMsg;
            if (!toggleFavoriteShop(prefs, currentShop.shopId, isNowFav, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                status = isNowFav
                             ? ("已將「" + currentShop.name + "」加入收藏 ★")
                             : ("已取消收藏「" + currentShop.name + "」");
            }
        } else if (cmd == "g" || cmd == "random") {
            Shop picked;
            std::string errMsg;
            if (!pickRandomOpenShop(shops, picked, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                auto pit = std::find_if(openShops.begin(), openShops.end(),
                                        [&](const Shop& s) { return s.shopId == picked.shopId; });
                if (pit != openShops.end()) {
                    const std::size_t nextIdx = static_cast<std::size_t>(std::distance(openShops.begin(), pit));
                    const bool cleared = !cart.empty() && cart.shopId != picked.shopId;
                    if (cleared) clearCart(cart);
                    currentShopIdx = nextIdx;
                    filter.clear();
                    status = "隨機抽選到「" + picked.name + "」！" +
                             (cleared ? "（已清空原店家購物車）" : "");
                }
            }
        } else if (cmd == "l" || cmd == "reorder") {
            int added = 0;
            std::string errMsg;
            Cart nextCart = cart;
            if (!reorderLastOrder(currentUser.userId, orders, shops, products, nextCart, added, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                bool clamped = false;
                for (auto& ci : nextCart.items) {
                    if (ci.quantity > kMaxQty) {
                        ci.quantity = kMaxQty;
                        clamped = true;
                    }
                }
                cart = std::move(nextCart);
                auto pit = std::find_if(openShops.begin(), openShops.end(),
                                        [&](const Shop& s) { return s.shopId == cart.shopId; });
                if (pit != openShops.end()) {
                    currentShopIdx = static_cast<std::size_t>(std::distance(openShops.begin(), pit));
                    filter.clear();
                }
                status = "已照上次訂單加入 " + std::to_string(added) + " 項餐點到購物車！" +
                         (clamped ? ("（部分品項已限制為上限 " + std::to_string(kMaxQty) + " 份）") : "");
            }
        } else if (cmd == "z" || cmd == "sort") {
            sortMode = (sortMode + 1) % 4;
            const char* modeNames[] = {"預設順序", "價格由低到高", "價格由高到低", "名稱排序"};
            status = std::string("菜單排序已切換為「") + modeNames[sortMode] + "」";
            statusKind = StatusKind::Info;
        } else if (cmd == "o" || cmd == "orders") {
            showOrderHistory(currentUser, shops, orders, deliveries);
            status = "已返回點餐畫面";
            statusKind = StatusKind::Info;
        } else if (cmd == "a") {
            std::string idToken;
            std::string qtyToken;
            iss >> idToken >> qtyToken;
            std::string note;
            std::getline(iss, note);
            note = trim(note);

            int idx = 0;
            int qty = 1;
            const bool qtyOk = qtyToken.empty() || parseInt(qtyToken, qty);
            if (!parseInt(idToken, idx) || !qtyOk || qty <= 0 || qty > kMaxQty) {
                status = "格式錯誤，請輸入: a <編號> [數量 1-" + std::to_string(kMaxQty) + "] [備註]";
                statusKind = StatusKind::Error;
                continue;
            }
            if (shopMenu.empty()) {
                status = "目前此店家沒有上架餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點（範圍 1-" +
                         std::to_string(shopMenu.size()) + "）";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            int existingQty = 0;
            for (const auto& ci : cart.items) {
                if (ci.productId == p.productId && ci.note == note) {
                    existingQty = ci.quantity;
                    break;
                }
            }
            if (qty > kMaxQty - existingQty) {
                status = "單品數量上限為 " + std::to_string(kMaxQty) + " 份（目前已有 " +
                         std::to_string(existingQty) + " 份）";
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (!addToCart(cart, p, qty, note, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已加入「" + p.name + "」x" + std::to_string(qty) +
                     (note.empty() ? "" : ("（備註：" + note + "）"));
        } else if (cmd == "m") {
            std::string idToken;
            std::string qtyToken;
            iss >> idToken >> qtyToken;
            std::string note;
            std::getline(iss, note);
            note = trim(note);

            int idx = 0;
            int qty = 0;
            if (!parseInt(idToken, idx) || !parseInt(qtyToken, qty) ||
                qty < 0 || qty > kMaxQty) {
                status = "格式錯誤，請輸入: m <編號> <數量 0-" + std::to_string(kMaxQty) + "> [備註]（0 = 移除）";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            std::string errMsg;
            const bool ok = note.empty()
                                ? updateCartQuantity(cart, p.productId, qty, errMsg)
                                : updateCartQuantity(cart, p.productId, note, qty, errMsg);
            if (!ok) {
                int matchCount = 0;
                for (const auto& ci : cart.items) {
                    if (ci.productId == p.productId) ++matchCount;
                }
                status = errMsg;
                if (note.empty() && matchCount > 1) {
                    status += "\n提示：此品項有多筆不同備註，請輸入 m " + std::to_string(idx) + " " +
                              std::to_string(qty) + " <備註>";
                }
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string noteTag = note.empty() ? "" : ("（備註：" + note + "）");
            status = (qty == 0)
                         ? ("已將「" + p.name + "」" + noteTag + "從購物車移除")
                         : ("已將「" + p.name + "」" + noteTag + "數量改為 " + std::to_string(qty));
        } else if (cmd == "r") {
            std::string idToken;
            iss >> idToken;
            std::string note;
            std::getline(iss, note);
            note = trim(note);

            int idx = 0;
            if (!parseInt(idToken, idx)) {
                status = "格式錯誤，請輸入: r <編號> [備註]";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            std::string errMsg;
            const bool ok = note.empty()
                                ? removeFromCart(cart, p.productId, errMsg)
                                : removeFromCart(cart, p.productId, note, errMsg);
            if (!ok) {
                int matchCount = 0;
                for (const auto& ci : cart.items) {
                    if (ci.productId == p.productId) ++matchCount;
                }
                status = errMsg;
                if (note.empty() && matchCount > 1) {
                    status += "\n提示：此品項有多筆不同備註，請輸入 r " + std::to_string(idx) + " <備註>";
                }
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string noteTag = note.empty() ? "" : ("（備註：" + note + "）");
            status = "已從購物車移除「" + p.name + "」" + noteTag;
        } else if (cmd == "i" || cmd == "info") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty()) {
                status = "格式錯誤，請輸入: i <編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點（範圍 1-" +
                         std::to_string(shopMenu.size()) + "）";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            const auto& category = p.category.empty() ? currentShop.category : p.category;
            const std::string cat = category.empty() ? "精選" : category;
            const std::string vegText = p.isVegetarian ? "素食" : "素食未標示";
            const std::string spicyText = (p.spicyLevel <= 0)
                                              ? "不辣"
                                              : ("辣度 " + std::to_string(p.spicyLevel));
            const std::string allergenText = p.allergens.empty() ? "無標示" : p.allergens;
            status = "【" + p.name + "】" + formatMoney(p.price) +
                     "  ｜分類：" + cat + "  ｜" + vegText + "、" + spicyText +
                     "\n過敏原：" + allergenText + "  ｜商品編號：" + p.productId;
            statusKind = StatusKind::Info;
        } else if (cmd == "p" || cmd == "plan" || cmd == "addon") {
            std::string targetToken;
            std::string extra;
            iss >> targetToken >> extra;
            int targetThreshold = 0;
            if (!parseInt(targetToken, targetThreshold) || !extra.empty() || targetThreshold <= 0) {
                status = "格式錯誤，請輸入: p <目標金額>（例：p 200）";
                statusKind = StatusKind::Error;
                continue;
            }
            Cart queryCart = cart;
            if (queryCart.shopId.empty()) {
                queryCart.shopId = currentShop.shopId;
            }
            const AddOnRecommendation rec = suggestItemsForThreshold(queryCart, products, targetThreshold, 3);
            if (rec.thresholdReached) {
                status = "已達標！目前購物車 " + formatMoney(rec.currentTotal) +
                         " ≥ 目標 " + formatMoney(rec.targetThreshold);
                statusKind = StatusKind::Ok;
            } else {
                std::map<std::string, int> idToIndex;
                for (std::size_t mi = 0; mi < shopMenu.size(); ++mi) {
                    idToIndex[shopMenu[mi].productId] = static_cast<int>(mi + 1);
                }
                std::ostringstream msg;
                msg << "目前 " << formatMoney(rec.currentTotal)
                    << "，距離目標 " << formatMoney(rec.targetThreshold)
                    << " 還差 " << formatMoney(rec.amountNeeded) << "\n";
                if (rec.recommendedItems.empty()) {
                    msg << "目前此店家沒有可推薦的加購餐點";
                } else {
                    msg << "推薦湊單：";
                    for (std::size_t ri = 0; ri < rec.recommendedItems.size(); ++ri) {
                        if (ri > 0) msg << "、";
                        const auto& rp = rec.recommendedItems[ri];
                        const auto mit = idToIndex.find(rp.productId);
                        if (mit != idToIndex.end()) {
                            msg << "[" << mit->second << "] ";
                        }
                        msg << rp.name << " " << formatMoney(rp.price);
                    }
                }
                status = msg.str();
                statusKind = StatusKind::Info;
            }
        } else if (cmd == "x" || cmd == "clear") {
            if (cart.empty()) {
                status = "購物車已經是空的";
                statusKind = StatusKind::Info;
            } else {
                clearCart(cart);
                status = "已清空購物車";
            }
        } else if (cmd == "f") {
            std::string keyword;
            std::string extra;
            iss >> keyword >> extra;
            if (keyword.empty()) {
                filter.clear();
                status = "已清除篩選，顯示全部餐點";
                statusKind = StatusKind::Info;
            } else if (!extra.empty()) {
                status = "關鍵字請不要包含空白，例如: f 麵";
                statusKind = StatusKind::Error;
            } else if (visibleWidth(keyword) > kMaxFilterWidth) {
                status = "關鍵字太長了（最多約 " + std::to_string(kMaxFilterWidth / 2) + " 個中文字）";
                statusKind = StatusKind::Error;
            } else {
                const auto matchCount = std::count_if(
                    shopMenu.begin(), shopMenu.end(),
                    [&](const Product& p) { return matchesFilter(p, currentShop, keyword); });
                if (matchCount == 0) {
                    status = "找不到符合「" + keyword + "」的餐點，已保留原本的畫面";
                    statusKind = StatusKind::Error;
                } else {
                    filter = keyword;
                    status = "已篩選「" + keyword + "」，共 " + std::to_string(matchCount) + " 項";
                }
            }
        } else if (cmd == "c") {
            Order createdOrder;
            std::string errMsg;
            if (!checkoutCart(currentUser.userId, cart, orders, deliveries, createdOrder, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "訂單 " + createdOrder.orderId + " 已送出！共 " +
                     formatMoney(createdOrder.totalPrice) + "（按 q 回主選單 → 按 2 進賣家端接單）";
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
}

void runSellerMenu(User& currentUser,
                   std::vector<Shop>& shops,
                   std::vector<Product>& products,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries) {
    auto collectOwned = [&]() {
        std::vector<Shop*> owned;
        for (auto& s : shops) {
            if (s.sellerId == currentUser.userId) {
                owned.push_back(&s);
            }
        }
        return owned;
    };

    std::vector<Shop*> ownedShops = collectOwned();
    if (ownedShops.empty()) {
        if (!createShopForSeller(currentUser, shops)) {
            return;
        }
        ownedShops = collectOwned();
    }

    const auto pendingShop = std::ranges::find_if(ownedShops, [&](const Shop* shop) {
        return std::ranges::any_of(orders, [&](const Order& order) {
            return order.shopId == shop->shopId && order.status == OrderStatus::PendingSeller;
        });
    });
    std::size_t currentShopIdx = pendingShop == ownedShops.end()
                                     ? 0
                                     : static_cast<std::size_t>(pendingShop - ownedShops.begin());
    bool activeOrdersOnly = false;
    std::string status = "依畫面編號輸入 y 接單、d 備餐完成｜s 切換店家｜h 看完整教學";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        ownedShops = collectOwned();
        if (ownedShops.empty()) {
            break;
        }
        if (currentShopIdx >= ownedShops.size()) {
            currentShopIdx = 0;
        }
        Shop& shop = *ownedShops[currentShopIdx];

        std::vector<Product*> shopProducts;
        for (auto& p : products) {
            if (p.shopId == shop.shopId) {
                shopProducts.push_back(&p);
            }
        }

        // Order list shown newest first for quick handling of incoming orders.
        std::vector<Order> allShopOrders = getOrdersByShop(orders, shop.shopId);
        std::reverse(allShopOrders.begin(), allShopOrders.end());

        std::vector<Order> visibleOrders;
        if (activeOrdersOnly) {
            for (const auto& o : allShopOrders) {
                if (o.status != OrderStatus::Completed && o.status != OrderStatus::Cancelled) {
                    visibleOrders.push_back(o);
                }
            }
        } else {
            visibleOrders = allShopOrders;
        }

        std::cout << buildSellerScreen(currentUser, shop, currentShopIdx, ownedShops.size(),
                                       shopProducts, allShopOrders, visibleOrders, activeOrdersOnly,
                                       status, statusKind)
                  << std::flush;

        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
        line = stripCr(line);
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }
        cmd = toLowerAscii(cmd);
        statusKind = StatusKind::Ok;

        if (cmd == "q" || cmd == "quit" || cmd == "b") {
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(std::cin, std::cout, TutorialPage::Seller);
            status = "已返回賣家後台（依畫面編號輸入 y 接單、d 備餐完成）";
            statusKind = StatusKind::Info;
        } else if (cmd == "t") {
            toggleShopOpen(shop, !shop.isOpen);
            status = shop.isOpen
                         ? ("已將「" + shop.name + "」切換為營業中（買家可瀏覽下單）")
                         : ("已將「" + shop.name + "」暫停營業（已對買家隱藏）");
        } else if (cmd == "s" || cmd == "shop") {
            std::string arg;
            std::string extra;
            iss >> arg >> extra;
            if (!arg.empty()) {
                int target = 0;
                if (!extra.empty() || !parseInt(arg, target) ||
                    target < 1 || target > static_cast<int>(ownedShops.size())) {
                    status = "格式錯誤，請輸入 s 或 s <1-" + std::to_string(ownedShops.size()) + ">";
                    statusKind = StatusKind::Error;
                    continue;
                }
                currentShopIdx = static_cast<std::size_t>(target - 1);
                status = "已切換管理分店至「" + ownedShops[currentShopIdx]->name + "」";
            } else {
                currentShopIdx = runSellerShopSelector(ownedShops, products, orders, currentShopIdx, status, statusKind);
            }
        } else if (cmd == "a") {
            const std::string name = readLineTrimmed(std::string(ansi::kAccent) + "❯ 新商品名稱（Enter 取消）: " + ansi::kReset);
            if (name.empty()) {
                status = "已取消新增商品";
                statusKind = StatusKind::Info;
                continue;
            }
            const std::string priceRaw = readLineTrimmed(std::string(ansi::kAccent) + "❯ 商品單價: " + ansi::kReset);
            int price = 0;
            if (!parseInt(priceRaw, price)) {
                status = "單價必須為正整數";
                statusKind = StatusKind::Error;
                continue;
            }
            Product created;
            std::string errMsg;
            if (!addProduct(products, shop.shopId, name, price, created, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已新增商品「" + created.name + "」" + formatMoney(created.price) +
                     "（" + created.productId + "）";
        } else if (cmd == "e") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: e <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const std::string targetId = target.productId;
            const std::string oldName = target.name;
            const int oldPrice = target.price;

            const std::string newNameInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新名稱（目前：" + oldName + "，Enter 保持不變）: " + ansi::kReset);
            const std::string newPriceInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新單價（目前：" + std::to_string(oldPrice) + "，Enter 保持不變）: " + ansi::kReset);
            const std::string finalName = newNameInput.empty() ? oldName : newNameInput;
            int finalPrice = oldPrice;
            if (!newPriceInput.empty() && !parseInt(newPriceInput, finalPrice)) {
                status = "單價必須為正整數";
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (!editProduct(products, targetId, finalName, finalPrice, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已更新商品「" + finalName + "」" + formatMoney(finalPrice);
        } else if (cmd == "m") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: m <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const std::string targetId = target.productId;
            const std::string targetName = target.name;
            const std::string oldCat = target.category;
            const bool oldVeg = target.isVegetarian;
            const int oldSpicy = target.spicyLevel;
            const std::string oldAllergens = target.allergens;

            const std::string catInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 分類（目前：" + (oldCat.empty() ? "未設定" : oldCat) +
                "，Enter 保持不變）: " + ansi::kReset);
            const std::string vegInput = toLowerAscii(readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 素食（目前：" + (oldVeg ? "yes" : "no") +
                "，輸入 y/n，Enter 保持不變）: " + ansi::kReset));
            bool finalVeg = oldVeg;
            if (!vegInput.empty()) {
                if (vegInput == "y" || vegInput == "yes" || vegInput == "1" || vegInput == "素") {
                    finalVeg = true;
                } else if (vegInput == "n" || vegInput == "no" || vegInput == "0" || vegInput == "否") {
                    finalVeg = false;
                } else {
                    status = "素食選項格式錯誤，請輸入 y 或 n";
                    statusKind = StatusKind::Error;
                    continue;
                }
            }
            const std::string spicyInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 辣度（目前：" + std::to_string(oldSpicy) +
                "，0 以上整數，Enter 保持不變）: " + ansi::kReset);
            int finalSpicy = oldSpicy;
            if (!spicyInput.empty() && (!parseInt(spicyInput, finalSpicy) || finalSpicy < 0)) {
                status = "辣度必須為 0 以上的整數";
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string allergenInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 過敏原（目前：" + (oldAllergens.empty() ? "無" : oldAllergens) +
                "，Enter 保持不變）: " + ansi::kReset);

            const std::string finalCat = catInput.empty() ? oldCat : catInput;
            const std::string finalAllergens = allergenInput.empty() ? oldAllergens : allergenInput;
            std::string errMsg;
            if (!updateProductMetadata(products, targetId, finalCat, finalVeg, finalSpicy, finalAllergens, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已更新「" + targetName + "」屬性（分類：" + (finalCat.empty() ? "未設定" : finalCat) +
                     "｜" + (finalVeg ? "素" : "葷/未標") + "｜辣度 " + std::to_string(finalSpicy) +
                     "｜過敏原：" + (finalAllergens.empty() ? "無" : finalAllergens) + "）";
        } else if (cmd == "u") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: u <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const bool nextAvail = !target.isAvailable;
            std::string errMsg;
            if (!setProductAvailability(products, target.productId, nextAvail, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已將「" + target.name + "」設為" + (nextAvail ? "上架供應中" : "已下架");
        } else if (cmd == "x" || cmd == "del") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: x <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const std::string targetId = target.productId;
            const std::string targetName = target.name;
            std::string errMsg;
            if (!deleteProduct(products, shop.shopId, targetId, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已永久刪除商品「" + targetName + "」（" + targetId + "）";
        } else if (cmd == "w") {
            const std::string newNameInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新店名（目前：" + shop.name + "，Enter 保持不變）: " + ansi::kReset);
            const std::string newAddrInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新地址（目前：" + shop.address + "，Enter 保持不變）: " + ansi::kReset);
            const std::string finalName = newNameInput.empty() ? shop.name : newNameInput;
            const std::string finalAddr = newAddrInput.empty() ? shop.address : newAddrInput;
            std::string errMsg;
            if (!editShopInfo(shop, finalName, finalAddr, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已更新店家資訊：「" + shop.name + "」" +
                     (shop.address.empty() ? "" : ("｜" + shop.address));
        } else if (cmd == "p" || cmd == "price") {
            std::string pctToken;
            std::string extra;
            iss >> pctToken >> extra;
            int delta = 0;
            if (!parseInt(pctToken, delta) || !extra.empty()) {
                status = "格式錯誤，請輸入: p <調整百分比>（例：p 10 漲價10%、p -10 折扣10%）";
                statusKind = StatusKind::Error;
                continue;
            }
            int updatedCount = 0;
            std::string errMsg;
            if (!adjustShopPricesByPercent(products, shop.shopId, delta, updatedCount, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已將本店 " + std::to_string(updatedCount) + " 項商品價格調整 " +
                     (delta >= 0 ? ("+" + std::to_string(delta)) : std::to_string(delta)) + "%";
        } else if (cmd == "k" || cmd == "stats") {
            const SellerRevenueStats st = calculateShopRevenueStats(orders, shop.shopId);
            const int activeClamped = static_cast<int>(
                std::min<long long>(st.activeRevenue, std::numeric_limits<int>::max()));
            const int completedClamped = static_cast<int>(
                std::min<long long>(st.completedRevenue, std::numeric_limits<int>::max()));
            std::ostringstream report;
            report << "訂單總計 " << st.totalOrders << " 筆（待確認 " << st.pendingOrders
                   << "｜備餐 " << st.preparingOrders << "｜待取 " << st.waitingDriverOrders
                   << "｜完成 " << st.completedOrders << "｜取消 " << st.cancelledOrders << "）\n"
                   << "有效營收 " << formatMoney(activeClamped)
                   << "｜已完成營收 " << formatMoney(completedClamped)
                   << "｜平均客單價 " << formatMoney(st.averageOrderValue);
            if (!st.topProductName.empty()) {
                report << "｜熱銷：" << st.topProductName << " x" << st.topProductQuantity;
            }
            status = report.str();
            statusKind = StatusKind::Info;
        } else if (cmd == "f" || cmd == "filter") {
            activeOrdersOnly = !activeOrdersOnly;
            status = activeOrdersOnly
                         ? "訂單列表已切換為「僅顯示待處理／進行中訂單」"
                         : "訂單列表已切換為「顯示全部訂單」";
            statusKind = StatusKind::Info;
        } else if (cmd == "i" || cmd == "info") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(visibleOrders.size())) {
                status = "格式錯誤，請輸入: i <訂單編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Order& o = visibleOrders[static_cast<std::size_t>(idx - 1)];
            status = "訂單 " + o.orderId + "｜狀態：" + orderStatusLabelLong(o.status) +
                     "｜買家：" + o.buyerId + "｜時間：" + o.createdAt +
                     "｜總計：" + formatMoney(o.totalPrice) +
                     "\n餐點：" + summarizeOrderItems(o);
            statusKind = StatusKind::Info;
        } else if (cmd == "y" || cmd == "n" || cmd == "d") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(visibleOrders.size())) {
                status = "格式錯誤，請輸入: " + cmd + " <訂單編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string orderId = visibleOrders[static_cast<std::size_t>(idx - 1)].orderId;
            Order* mutOrder = findMutableOrder(orders, orderId);
            if (mutOrder == nullptr) {
                status = "找不到訂單 " + orderId;
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (cmd == "y") {
                if (!acceptOrder(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "已接單 " + orderId + "，狀態更新為「備餐中」";
                }
            } else if (cmd == "n") {
                Delivery* mutDelivery = findMutableDelivery(deliveries, orderId);
                if (mutDelivery == nullptr) {
                    status = "找不到訂單 " + orderId + " 對應的外送紀錄";
                    statusKind = StatusKind::Error;
                } else if (!rejectOrder(*mutOrder, *mutDelivery, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "已拒絕訂單 " + orderId + "（訂單與外送狀態皆已取消）";
                    statusKind = StatusKind::Info;
                }
            } else {
                if (!markReadyForDriver(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "訂單 " + orderId + " 備餐完成！狀態更新為「等待外送員」";
                }
            }
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
}

bool runMainMenu(std::vector<User>& users,
                 std::vector<Shop>& shops,
                 std::vector<Product>& products,
                 std::vector<Order>& orders,
                 std::vector<Delivery>& deliveries,
                 std::map<std::string, BuyerPreferences>& buyerPreferences,
                 const std::function<bool(std::string&)>& saveChanges) {
    User activeBuyer{"U0001", "buyer", "1234", Role::Buyer};
    User activeSeller{"U0002", "seller", "1234", Role::Seller};
    User activeDriver{"U0003", "driver", "1234", Role::Driver};

    if (const User* u = findDefaultUserByRole(users, Role::Buyer)) activeBuyer = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Seller)) activeSeller = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Driver)) activeDriver = *u;

    const auto openBuyerMenu = [&] {
        auto& prefs = buyerPreferences[activeBuyer.userId];
        prefs.buyerId = activeBuyer.userId;
        runBuyerMenu(activeBuyer, prefs, shops, products, orders, deliveries);
    };

    std::string status = "❄ 第一次使用？輸入 h 看完整教學！快速體驗：1 買家下單 → 2 賣家接單 → 3 外送員送達";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        std::cout << buildMainMenuScreen(activeBuyer, activeSeller, activeDriver, shops, products, orders, status, statusKind)
                  << std::flush;

        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }
        const std::string cmd = toLowerAscii(trim(stripCr(line)));
        if (cmd.empty()) {
            continue;
        }

        bool checkpoint = false;
        statusKind = StatusKind::Info;
        if (cmd == "q" || cmd == "quit") {
            std::cout << ansi::kSnowIce << "❄ 感謝使用 NTU Food Delivery，祝你聖誕快樂 Merry Christmas! ❄\n" << ansi::kReset;
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(std::cin, std::cout, TutorialPage::Overview);
            status = "已完成使用教學！按 1 買家點餐、2 賣家後台、3 外送員開始體驗";
            statusKind = StatusKind::Ok;
        } else if (cmd == "*" || cmd == "snow") {
            SnowMode& mode = currentSnowMode();
            if (mode == SnowMode::Gentle) {
                mode = SnowMode::Blizzard;
            } else if (mode == SnowMode::Blizzard) {
                mode = SnowMode::Off;
            } else {
                mode = SnowMode::Gentle;
            }
            status = std::string("聖誕雪景已切換為「") + snowModeLabel(mode) + "」";
            statusKind = StatusKind::Ok;
        } else if (cmd == "1") {
            openBuyerMenu();
            status = "已從買家端返回主選單（資料已自動儲存）";
            checkpoint = true;
        } else if (cmd == "2") {
            runSellerMenu(activeSeller, shops, products, orders, deliveries);
            status = "已從賣家端返回主選單（資料已自動儲存）";
            checkpoint = true;
        } else if (cmd == "3") {
            runDriverMenu(std::cin, std::cout, activeDriver, shops, orders, deliveries);
            status = "已返回主選單";
            checkpoint = true;
        } else if (cmd == "4") {
            User loggedIn;
            if (!loginFlow(users, loggedIn)) {
                status = "帳號或密碼錯誤，請再試一次（預設帳號：buyer / seller，密碼：1234）";
                statusKind = StatusKind::Error;
            } else {
                status = "已登入 " + loggedIn.username + "（" + roleLabel(loggedIn.role) + "）";
                statusKind = StatusKind::Ok;
                if (loggedIn.role == Role::Buyer) {
                    activeBuyer = loggedIn;
                    openBuyerMenu();
                } else if (loggedIn.role == Role::Seller) {
                    activeSeller = loggedIn;
                    runSellerMenu(activeSeller, shops, products, orders, deliveries);
                } else {
                    activeDriver = loggedIn;
                    runDriverMenu(std::cin, std::cout, activeDriver, shops, orders, deliveries);
                }
                checkpoint = true;
            }
        } else if (cmd == "5") {
            User created;
            if (!registerFlow(users, created)) {
                status = "註冊未完成（帳號不可為空或重複、密碼不可為空）";
                statusKind = StatusKind::Error;
            } else {
                status = "已註冊並切換為 " + created.username + "（" + roleLabel(created.role) + "）";
                statusKind = StatusKind::Ok;
                if (created.role == Role::Buyer) activeBuyer = created;
                if (created.role == Role::Seller) activeSeller = created;
                if (created.role == Role::Driver) activeDriver = created;
                checkpoint = true;
            }
        } else {
            status = "未知選項：「" + cmd + "」，請輸入 1-5、h（教學）、*（雪景）或 q（離開）";
            statusKind = StatusKind::Error;
        }
        std::string error;
        if (checkpoint && !saveChanges(error)) {
            std::cerr << "儲存資料失敗：" << error << '\n';
            return false;
        }
    }
    return true;
}

} // namespace cpl::food
