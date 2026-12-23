#include "ui/menu.hpp"

#include "domain/buyer.hpp"
#include "domain/driver.hpp"
#include "text.hpp"
#include "ui/detail.hpp"
#include "ui/map.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <random>
#include <sstream>

namespace cpl::food {

namespace {

using namespace ui;
using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

constexpr int kMaxQty                = 99;
constexpr int kMaxFilterWidth        = 16;
constexpr int kFreeDeliveryThreshold = 250; // 滿 $250 免運費

int previewCartDeliveryFee(const Cart& cart) {
    if (cart.empty()) {
        return 0;
    }
    const int subtotal = cart.totalPrice();
    if (subtotal >= kFreeDeliveryThreshold) {
        return 0;
    }
    Order snapshot;
    snapshot.totalPrice = subtotal;
    snapshot.items.reserve(cart.items.size());
    for (const auto& ci : cart.items) {
        snapshot.items.push_back(OrderItem{ci.productId, ci.productName, ci.quantity, ci.unitPrice, ci.note});
    }
    return calculateDeliveryFee(snapshot);
}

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
                             const std::vector<Shop>& allShops,
                             const std::vector<Product>& shopMenu,
                             const std::vector<IndexedDish>& shown,
                             const std::map<std::string, Cart>& cartsByShop,
                             const std::string& status,
                             StatusKind statusKind,
                             const std::string& filter) {
    std::ostringstream frame;

    const std::string rightMeta = "買家: " + currentUser.username +
                                  "  •  滿 " + formatMoney(kFreeDeliveryThreshold) + " 免運";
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

    // Right Panel (Multi-Shop Cart — reuses cpl::food::Cart::totalPrice() per shop)
    long long itemCount = 0;
    std::size_t nonEmptyShopCount = 0;
    for (const auto& [sid, shopCart] : cartsByShop) {
        if (!shopCart.empty()) {
            ++nonEmptyShopCount;
            for (const auto& ci : shopCart.items) {
                itemCount += ci.quantity;
            }
        }
    }
    const bool allCartsEmpty = (nonEmptyShopCount == 0);
    const bool hasOtherShopCart = std::any_of(cartsByShop.begin(), cartsByShop.end(), [&](const auto& kv) {
        return !kv.second.empty() && kv.first != currentShop.shopId;
    });

    std::map<std::string, std::string> shopNameById;
    for (const auto& s : allShops) {
        shopNameById[s.shopId] = s.name;
    }

    std::vector<std::string> right;
    const std::string shopCountTag = (nonEmptyShopCount > 1)
                                         ? ("・" + std::to_string(nonEmptyShopCount) + "店")
                                         : "";
    const std::string cartTitle = std::string(ansi::kBadgeGreen) + ansi::kBold + " CART " + ansi::kReset +
                                  ansi::kGreen + " 購物車 (" + std::to_string(itemCount) + shopCountTag + ")" + ansi::kReset;
    right.push_back(boxTop(cartTitle, kRightW, ansi::kBorderCart));

    if (allCartsEmpty) {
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

        // Order shop groups with current shop first (if present), then other shops by shopId.
        std::vector<std::string> orderedShopIds;
        if (const auto curIt = cartsByShop.find(currentShop.shopId);
            curIt != cartsByShop.end() && !curIt->second.empty()) {
            orderedShopIds.push_back(currentShop.shopId);
        }
        for (const auto& [sid, shopCart] : cartsByShop) {
            if (!shopCart.empty() && sid != currentShop.shopId) {
                orderedShopIds.push_back(sid);
            }
        }

        for (const auto& sid : orderedShopIds) {
            const Cart& shopCart = cartsByShop.at(sid);
            const bool isCurrent = (sid == currentShop.shopId);
            if (hasOtherShopCart) {
                const auto nit = shopNameById.find(sid);
                const std::string sName = (nit != shopNameById.end()) ? nit->second : sid;
                const std::string header = isCurrent
                                               ? (std::string(ansi::kAccent) + ansi::kBold + "● " + sName + " (本店)" + ansi::kReset)
                                               : (std::string(ansi::kPrice) + "○ " + sName + " (已保留)" + ansi::kReset);
                right.push_back(boxRow(header, kRightW, ansi::kBorderCart));
            }
            for (const auto& ci : shopCart.items) {
                const long long subLL = static_cast<long long>(ci.unitPrice) * static_cast<long long>(ci.quantity);
                const int sub = static_cast<int>(std::min<long long>(subLL, std::numeric_limits<int>::max()));
                std::string idxTag = "[他]";
                if (isCurrent) {
                    const auto it = idToIndex.find(ci.productId);
                    idxTag = (it != idToIndex.end()) ? formatIndexBracket(it->second) : "[--]";
                }
                std::ostringstream row;
                row << (isCurrent ? ansi::kGreen : ansi::kMuted) << "▸ " << ansi::kReset
                    << (isCurrent ? ansi::kAccent : ansi::kMuted) << idxTag << ansi::kReset << " "
                    << (isCurrent ? ansi::kText : ansi::kMuted) << padRight(ci.productName, 14) << ansi::kReset << " "
                    << ansi::kMuted << "x" << padLeft(std::to_string(ci.quantity), 3) << ansi::kReset << " "
                    << ansi::kPrice << padLeft(formatMoney(sub), 8) << ansi::kReset;
                right.push_back(boxRow(row.str(), kRightW, ansi::kBorderCart));

                if (!ci.note.empty()) {
                    right.push_back(boxRow(std::string(ansi::kMuted) + "   ↳ " + ci.note + ansi::kReset,
                                           kRightW, ansi::kBorderCart));
                }
            }
        }
    }

    // Align bottom borders of both panels regardless of which side is taller.
    const std::size_t summaryRows = 5; // divider + free-delivery banner + subtotal + fee + grand total
    const std::size_t targetBodyRows = std::max(left.size(), right.size() + summaryRows);
    while (left.size() < targetBodyRows) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    while (right.size() + summaryRows < targetBodyRows) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        long long subtotalLL = 0;
        long long deliveryFeeLL = 0;
        for (const auto& [sid, shopCart] : cartsByShop) {
            if (shopCart.empty()) continue;
            subtotalLL += static_cast<long long>(shopCart.totalPrice());
            deliveryFeeLL += static_cast<long long>(previewCartDeliveryFee(shopCart));
        }
        const int subtotal = static_cast<int>(std::min<long long>(subtotalLL, std::numeric_limits<int>::max()));
        const int deliveryFee = static_cast<int>(std::min<long long>(deliveryFeeLL, std::numeric_limits<int>::max()));
        const bool freeUnlocked = (!allCartsEmpty && deliveryFee == 0);
        const int needed = std::max(0, kFreeDeliveryThreshold - subtotal);
        const long long grandLL = subtotalLL + deliveryFeeLL;
        const int grandTotal = static_cast<int>(std::min<long long>(grandLL, std::numeric_limits<int>::max()));
        const int innerUsable = kRightW - 2;

        if (allCartsEmpty) {
            right.push_back(boxRow(std::string(ansi::kSnowIce) + "滿 " + formatMoney(kFreeDeliveryThreshold) +
                                   " 免運費（點餐即時計算）" + ansi::kReset,
                                   kRightW, ansi::kBorderCart));
        } else if (freeUnlocked) {
            right.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "✔ 已達免運門檻 (" +
                                   formatMoney(kFreeDeliveryThreshold) + ")！" + ansi::kReset,
                                   kRightW, ansi::kBorderCart));
        } else if (nonEmptyShopCount > 1) {
            right.push_back(boxRow(std::string(ansi::kPrice) + "已保留 " + std::to_string(nonEmptyShopCount) +
                                   " 家店家（各店滿 " + formatMoney(kFreeDeliveryThreshold) + " 免運）" + ansi::kReset,
                                   kRightW, ansi::kBorderCart));
        } else {
            right.push_back(boxRow(std::string(ansi::kPrice) + "再差 " + ansi::kBold + formatMoney(needed) +
                                   ansi::kReset + ansi::kPrice + " 即可享免運費！" + ansi::kReset,
                                   kRightW, ansi::kBorderCart));
        }

        auto makeSummaryRow = [&](const std::string& label, const std::string& val,
                                  const char* labelColor, const char* valColor, bool bold) {
            const int spaceBetween = std::max(1, innerUsable - visibleWidth(label) - visibleWidth(val));
            std::ostringstream oss;
            if (bold) oss << ansi::kBold;
            oss << labelColor << label << ansi::kReset
                << std::string(static_cast<std::size_t>(spaceBetween), ' ');
            if (bold) oss << ansi::kBold;
            oss << valColor << val << ansi::kReset;
            return boxRow(oss.str(), kRightW, ansi::kBorderCart);
        };

        const std::string feeText = freeUnlocked ? "免運 ($0)" : formatMoney(deliveryFee);
        right.push_back(makeSummaryRow("餐點小計", formatMoney(subtotal), ansi::kMuted, ansi::kText, false));
        right.push_back(makeSummaryRow("預估外送費", feeText, ansi::kMuted, ansi::kGreen, freeUnlocked));
        right.push_back(makeSummaryRow("應付總計", formatMoney(grandTotal), ansi::kText, ansi::kPrice, true));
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
          << keycap("p", "湊單") << "\n"
          << " "
          << keycap("f 素", "篩選")
          << keycap("z", "排序")
          << keycap("s", "切店")
          << keycap("v", "收藏")
          << keycap("g", "隨機")
          << keycap("c", "結帳")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

// Sub-view: Shop Selector (Buyer)
// When initialPick is true, returns false if user exits without choosing a shop.
bool runShopSelector(std::istream& input, std::ostream& output,
                     const std::vector<Shop>& openShops,
                     const std::vector<Product>& allProducts,
                     const BuyerPreferences& prefs,
                     std::size_t& currentIdx,
                     const std::map<std::string, Cart>& cartsByShop,
                     std::string& outStatus,
                     StatusKind& outKind,
                     bool initialPick = false) {
    std::string msg = initialPick
                          ? ("請先選擇店家編號（1-" + std::to_string(openShops.size()) + "）進入菜單，或按 Enter 返回主選單。")
                          : ("請輸入店家編號（1-" + std::to_string(openShops.size()) + "），或按 Enter 返回。");
    StatusKind msgKind = StatusKind::Info;
    const bool hasMap = std::ranges::any_of(openShops, [](const Shop& s) { return isOnMap(s.lat, s.lng); });
    bool showMap = hasMap;

    while (true) {
        std::ostringstream frame;
        frame << renderBanner(initialPick ? "選擇餐廳" : "切換餐廳", "營業中: " + std::to_string(openShops.size()) + " 家");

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
                                       : (!initialPick && i == currentIdx ? "▸" : " ");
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
              << (hasMap ? keycap("l", "看地圖") : "")
              << keycap("Enter", initialPick ? "返回主選單" : "返回菜單") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::string line;
        if (showMap) {
            line = browseShopMap(input, output, initialPick ? "想吃哪一家？輸入店家編號" : "換哪一家？輸入店家編號",
                                 openShops, prefs.favoriteShopIds, msgKind == StatusKind::Error ? msg : "");
            if (!input) {
                return false;
            }
        } else {
            {
                std::lock_guard<std::mutex> ioLock(consoleMutex());
                output << frame.str() << std::flush;
            }
            ScopedSnowAnimator animator(output, kTotalW, false);
            if (!std::getline(input, line)) {
                return false;
            }
        }
        line = trim(stripCr(line));
        const std::string lower = toLowerAscii(line);
        if (hasMap && lower == "l") {
            showMap = !showMap;
            continue;
        }
        if (lower.empty() || lower == "b" || lower == "q") {
            if (!initialPick) {
                outStatus = "已返回「" + openShops[currentIdx].name + "」";
                outKind = StatusKind::Info;
            }
            return false;
        }

        int choice = 0;
        if (!parseInt(line, choice) || choice < 1 || choice > static_cast<int>(openShops.size())) {
            msg = "請輸入有效的店家編號（1-" + std::to_string(openShops.size()) + "）";
            msgKind = StatusKind::Error;
            continue;
        }

        const std::size_t targetIdx = static_cast<std::size_t>(choice - 1);
        if (!initialPick && targetIdx == currentIdx) {
            outStatus = "目前已在「" + openShops[currentIdx].name + "」";
            outKind = StatusKind::Info;
            return true;
        }
        const bool hasAnyCart = std::any_of(cartsByShop.begin(), cartsByShop.end(), [](const auto& kv) {
            return !kv.second.empty();
        });
        currentIdx = targetIdx;
        outStatus = initialPick
                        ? ("已進入「" + openShops[targetIdx].name + "」｜滿 " +
                           formatMoney(kFreeDeliveryThreshold) + " 免運費（輸入 a 1 1 加入餐點）")
                        : ("已切換至「" + openShops[targetIdx].name + "」" +
                           (hasAnyCart ? "（已保留原購物車餐點）" : ""));
        outKind = StatusKind::Ok;
        return true;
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
    std::map<std::string, Cart> cartsByShop;
    std::string filter;
    int sortMode = 0; // 0: default, 1: PriceAsc, 2: PriceDesc, 3: NameAsc
    std::string status;
    StatusKind statusKind = StatusKind::Ok;

    if (!runShopSelector(input, output, openShops, products, prefs, currentShopIdx, cartsByShop, status, statusKind, true)) {
        return false;
    }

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

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << buildOrderScreen(currentUser, prefs, currentShop, currentShopIdx, openShops.size(),
                                       shops, shopMenu, shown, cartsByShop, status, statusKind, filter)
                   << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(output, kTotalW, false);
            if (!std::getline(input, line)) {
                break;
            }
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
                    const bool hasAnyCart = std::any_of(cartsByShop.begin(), cartsByShop.end(), [](const auto& kv) {
                        return !kv.second.empty();
                    });
                    currentShopIdx = nextIdx;
                    filter.clear();
                    status = "已切換至「" + openShops[currentShopIdx].name + "」" +
                             (hasAnyCart ? "（已保留原購物車餐點）" : "");
                } else {
                    status = "目前已在「" + openShops[currentShopIdx].name + "」";
                    statusKind = StatusKind::Info;
                }
            } else {
                const std::size_t prevIdx = currentShopIdx;
                runShopSelector(input, output, openShops, products, prefs, currentShopIdx, cartsByShop, status, statusKind, false);
                if (!input) {
                    break;
                }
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
            Shop pickedShop;
            Product pickedProduct;
            std::string errMsg;
            if (!pickRandomOpenShopProduct(shops, products, pickedShop, pickedProduct, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                auto pit = std::find_if(openShops.begin(), openShops.end(),
                                        [&](const Shop& s) { return s.shopId == pickedShop.shopId; });
                if (pit != openShops.end()) {
                    const std::size_t nextIdx = static_cast<std::size_t>(std::distance(openShops.begin(), pit));
                    const bool hadOtherShopCart = std::any_of(cartsByShop.begin(), cartsByShop.end(), [&](const auto& kv) {
                        return !kv.second.empty() && kv.first != pickedShop.shopId;
                    });
                    currentShopIdx = nextIdx;
                    filter.clear();

                    Cart& pickedCart = cartsByShop[pickedShop.shopId];
                    int existingQty = 0;
                    for (const auto& ci : pickedCart.items) {
                        if (ci.productId == pickedProduct.productId && ci.note.empty()) {
                            existingQty = ci.quantity;
                            break;
                        }
                    }
                    if (1 > kMaxQty - existingQty) {
                        status = "隨機抽選到「" + pickedShop.name + "」的「" + pickedProduct.name +
                                 "」，但單品數量已達上限 " + std::to_string(kMaxQty) + " 份";
                        statusKind = StatusKind::Error;
                    } else if (!addToCart(pickedCart, pickedProduct, 1, "", errMsg)) {
                        status = errMsg;
                        statusKind = StatusKind::Error;
                    } else {
                        status = "隨機抽選到「" + pickedShop.name + "」的「" + pickedProduct.name +
                                 "」x1，已加入購物車！" +
                                 (hadOtherShopCart ? "（原購物車已保留）" : "");
                    }
                }
            }
        } else if (cmd == "z" || cmd == "sort") {
            sortMode = (sortMode + 1) % 4;
            const char* modeNames[] = {"預設順序", "價格由低到高", "價格由高到低", "名稱排序"};
            status = std::string("菜單排序已切換為「") + modeNames[sortMode] + "」";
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
            Cart& shopCart = cartsByShop[currentShop.shopId];
            int existingQty = 0;
            for (const auto& ci : shopCart.items) {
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
            if (!addToCart(shopCart, p, qty, note, errMsg)) {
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
            if (shopMenu.empty()) {
                status = "目前此店家沒有上架餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            Cart& shopCart = cartsByShop[currentShop.shopId];
            std::string errMsg;
            const bool ok = note.empty()
                                ? updateCartQuantity(shopCart, p.productId, qty, errMsg)
                                : updateCartQuantity(shopCart, p.productId, note, qty, errMsg);
            if (!ok) {
                int matchCount = 0;
                for (const auto& ci : shopCart.items) {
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
            if (shopCart.empty()) {
                cartsByShop.erase(currentShop.shopId);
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
            if (shopMenu.empty()) {
                status = "目前此店家沒有上架餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            Cart& shopCart = cartsByShop[currentShop.shopId];
            std::string errMsg;
            const bool ok = note.empty()
                                ? removeFromCart(shopCart, p.productId, errMsg)
                                : removeFromCart(shopCart, p.productId, note, errMsg);
            if (!ok) {
                int matchCount = 0;
                for (const auto& ci : shopCart.items) {
                    if (ci.productId == p.productId) ++matchCount;
                }
                status = errMsg;
                if (note.empty() && matchCount > 1) {
                    status += "\n提示：此品項有多筆不同備註，請輸入 r " + std::to_string(idx) + " <備註>";
                }
                statusKind = StatusKind::Error;
                continue;
            }
            if (shopCart.empty()) {
                cartsByShop.erase(currentShop.shopId);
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
            int targetThreshold = kFreeDeliveryThreshold;
            if (!targetToken.empty() && (!parseInt(targetToken, targetThreshold) || !extra.empty() || targetThreshold <= 0)) {
                status = "格式錯誤，請輸入: p（使用免運門檻 " + formatMoney(kFreeDeliveryThreshold) + "）或 p <目標金額>";
                statusKind = StatusKind::Error;
                continue;
            }
            Cart queryCart;
            if (const auto cit = cartsByShop.find(currentShop.shopId); cit != cartsByShop.end()) {
                queryCart = cit->second;
            }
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
            std::size_t clearedShops = 0;
            for (auto& [sid, shopCart] : cartsByShop) {
                if (!shopCart.empty()) {
                    clearCart(shopCart);
                    ++clearedShops;
                }
            }
            cartsByShop.clear();
            if (clearedShops == 0) {
                status = "購物車已經是空的";
                statusKind = StatusKind::Info;
            } else if (clearedShops == 1) {
                status = "已清空購物車";
            } else {
                status = "已清空全部 " + std::to_string(clearedShops) + " 家店家購物車";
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
            std::vector<std::string> checkoutShopIds;
            for (const auto& [sid, shopCart] : cartsByShop) {
                if (!shopCart.empty()) {
                    checkoutShopIds.push_back(sid);
                }
            }
            if (checkoutShopIds.empty()) {
                status = "購物車是空的，無法結帳。";
                statusKind = StatusKind::Error;
                continue;
            }
            const bool askDestination = mapReady();
            MapSpot destination;
            if (askDestination) {
                std::vector<Shop> checkoutShops;
                checkoutShops.reserve(checkoutShopIds.size());
                for (const auto& sid : checkoutShopIds) {
                    const auto it = std::find_if(shops.begin(), shops.end(), [&](const Shop& s) {
                        return s.shopId == sid;
                    });
                    if (it != shops.end()) {
                        checkoutShops.push_back(*it);
                    }
                }
                const auto last = std::find_if(orders.rbegin(), orders.rend(), [&](const Order& o) {
                    return o.buyerId == currentUser.userId && isOnMap(o.destinationLat, o.destinationLng);
                });
                const MapSpot previous = last == orders.rend()
                                             ? MapSpot{}
                                             : MapSpot{last->destination, last->destinationLat, last->destinationLng};
                const bool destOk =
                    (checkoutShops.size() == 1)
                        ? chooseDestination(input, output, checkoutShops.front(), previous, destination)
                        : (checkoutShops.size() > 1
                               ? chooseDestination(input, output, checkoutShops, previous, destination)
                               : chooseDestination(input, output, currentShop, previous, destination));
                if (!destOk) {
                    status = "已取消結帳，購物車還在";
                    statusKind = StatusKind::Info;
                    continue;
                }
            }
            std::vector<Order> createdOrders;
            std::string errMsg;
            bool checkoutFailed = false;
            for (const auto& sid : checkoutShopIds) {
                Order createdOrder;
                if (!checkoutCart(currentUser.userId, cartsByShop[sid], orders, deliveries, createdOrder, errMsg)) {
                    checkoutFailed = true;
                    break;
                }
                changed = true;
                if (askDestination) {
                    orders.back().destination = destination.name;
                    orders.back().destinationLat = destination.lat;
                    orders.back().destinationLng = destination.lng;
                }
                createdOrders.push_back(std::move(createdOrder));
            }
            for (auto it = cartsByShop.begin(); it != cartsByShop.end();) {
                if (it->second.empty()) {
                    it = cartsByShop.erase(it);
                } else {
                    ++it;
                }
            }
            if (checkoutFailed && createdOrders.empty()) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            long long totalMealLL = 0;
            long long totalFeeLL = 0;
            std::string orderIdList;
            for (std::size_t oi = 0; oi < createdOrders.size(); ++oi) {
                const auto& co = createdOrders[oi];
                if (oi > 0) orderIdList += "、";
                orderIdList += co.orderId;
                totalMealLL += static_cast<long long>(co.totalPrice);
                const int fee = (co.totalPrice >= kFreeDeliveryThreshold)
                                    ? 0
                                    : calculateDeliveryFee(co);
                totalFeeLL += static_cast<long long>(fee);
            }
            const int totalMeal = static_cast<int>(std::min<long long>(totalMealLL, std::numeric_limits<int>::max()));
            const int totalFee = static_cast<int>(std::min<long long>(totalFeeLL, std::numeric_limits<int>::max()));
            const int grandTotal = static_cast<int>(std::min<long long>(totalMealLL + totalFeeLL, std::numeric_limits<int>::max()));
            const std::string feeLabel = (totalFee == 0) ? "免運 ($0)" : formatMoney(totalFee);
            if (createdOrders.size() == 1) {
                status = "訂單 " + orderIdList + " 已送出！餐點 " + formatMoney(totalMeal) +
                         " ＋ 外送費 " + feeLabel + " ＝ 總計 " + formatMoney(grandTotal) +
                         (askDestination ? ("\n送到：" + destination.name) : "") +
                         "（按 q 回主選單 → 按 2 進賣家端接單）";
            } else {
                status = "已送出 " + std::to_string(createdOrders.size()) + " 筆訂單（" + orderIdList +
                         "）！\n餐點 " + formatMoney(totalMeal) + " ＋ 外送費 " + feeLabel +
                         " ＝ 總計 " + formatMoney(grandTotal) +
                         (askDestination ? ("\n送到：" + destination.name) : "") +
                         "（按 q 回主選單 → 按 2 進賣家端接單）";
            }
            if (checkoutFailed) {
                status += "\n部分店家結帳失敗：" + errMsg;
                statusKind = StatusKind::Error;
            }
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
    return changed;
}

} // namespace cpl::food
