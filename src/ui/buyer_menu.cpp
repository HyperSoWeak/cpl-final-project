#include "ui/menu.hpp"

#include "domain/buyer.hpp"
#include "text.hpp"
#include "ui/detail.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <sstream>

namespace cpl::food {

namespace {

using namespace ui;
using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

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
                             const std::vector<IndexedDish>& shown,
                             const Cart& cart,
                             const std::string& status,
                             StatusKind statusKind,
                             int orderCount,
                             const std::string& filter) {
    std::ostringstream frame;

    const std::string rightMeta = "買家: " + currentUser.username + "  •  訂單: " + std::to_string(orderCount);
    frame << renderBanner("買家點餐", rightMeta);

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
std::size_t runShopSelector(std::istream& input, std::ostream& output,
                            const std::vector<Shop>& openShops,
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

        output << frame.str() << std::flush;

        std::string line;
        if (!std::getline(input, line)) {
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
bool showOrderHistory(std::istream& input, std::ostream& output,
                      const User& currentUser,
                      const std::vector<Shop>& shops,
                      std::vector<Order>& orders,
                      std::vector<Delivery>& deliveries) {
    std::map<std::string, std::string> shopNames;
    for (const auto& s : shops) {
        shopNames[s.shopId] = s.name;
    }

    std::string msg = "輸入 c <序號> 可取消「待店家確認」的訂單，或按 Enter 返回點餐畫面。";
    StatusKind msgKind = StatusKind::Info;

    bool changed = false;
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

        output << frame.str() << std::flush;
        std::string line;
        if (!std::getline(input, line)) {
            return changed;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "q" || line == "b") {
            return changed;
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
            changed = true;
            msg = "已取消訂單 " + targetOrderId + "。";
            msgKind = StatusKind::Ok;
        }
    }
}

// ============================================================================
// Dual-Panel Seller Management View
// ============================================================================

} // namespace

bool runBuyerMenu(std::istream& input, std::ostream& output,
                  const User& currentUser,
                  BuyerPreferences& prefs,
                  std::vector<Shop>& shops,
                  std::vector<Product>& products,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries) {
    std::vector<Shop> openShops = getOpenShops(shops);
    if (openShops.empty()) {
        output << renderBanner("買家點餐", currentUser.username)
                  << renderStatusBox("目前沒有營業中的店家，請等待賣家開店。", StatusKind::Info)
                  << " " << keycap("Enter", "返回主選單") << "\n\n"
                  << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset << std::flush;
        std::string dummy;
        std::getline(input, dummy);
        return false;
    }

    std::size_t currentShopIdx = 0;
    bool changed = false;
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
        std::vector<IndexedDish> shown;
        shown.reserve(shopMenu.size());
        for (std::size_t i = 0; i < shopMenu.size(); ++i) {
            if (matchesFilter(shopMenu[i], currentShop, filter)) {
                shown.push_back(IndexedDish{static_cast<int>(i + 1), &shopMenu[i]});
            }
        }

        const int myOrderCount = static_cast<int>(getOrdersByBuyer(orders, currentUser.userId).size());

        output << buildOrderScreen(currentUser, prefs, currentShop, currentShopIdx, openShops.size(),
                                      shopMenu, shown, cart, status, statusKind, myOrderCount, filter)
                  << std::flush;

        std::string line;
        if (!std::getline(input, line)) {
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
            runTutorialFlow(input, output, TutorialPage::Buyer);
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
                currentShopIdx = runShopSelector(input, output, openShops, products, prefs, currentShopIdx, cart, status, statusKind);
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
            if (showOrderHistory(input, output, currentUser, shops, orders, deliveries)) {
                changed = true;
            }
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
            changed = true;
            status = "訂單 " + createdOrder.orderId + " 已送出！共 " +
                     formatMoney(createdOrder.totalPrice) + "（按 q 回主選單 → 按 2 進賣家端接單）";
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
    return changed;
}

} // namespace cpl::food
