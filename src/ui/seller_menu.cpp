#include "ui/menu.hpp"

#include "domain/seller.hpp"
#include "domain/id.hpp"
#include "text.hpp"
#include "ui/detail.hpp"
#include "ui/map.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <thread>

namespace cpl::food {

namespace {

using namespace ui;
using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

enum class SellerOrderScope {
    OwnShops,
    DefaultShops,
};

const char* sellerScopeLabel(SellerOrderScope scope) {
    return scope == SellerOrderScope::OwnShops ? "自己店家" : "預設店家";
}

const char* pickRandomCookingPhrase(std::mt19937& rng) {
    static constexpr std::array<const char*, 5> kCookingPhrases = {
        "賣家在加緊做餐了，鍋鏟都快甩出火星了...",
        "主廚進入爆氣模式，大火快炒靈魂注入中...",
        "廚房傳來神秘鍋氣，老闆邊哼歌邊瘋狂顛鍋中...",
        "餐點緊急組裝中，廚師表示這份絕對給他加滿愛心...",
        "後場火力全開！這速度連米其林評審都看傻了..."
    };
    std::uniform_int_distribution<std::size_t> dist(0, kCookingPhrases.size() - 1);
    return kCookingPhrases[dist(rng)];
}

bool isDefaultShop(const Shop& shop,
                   const User& currentUser,
                   const std::set<std::string>& defaultShopIdSet) {
    if (shop.sellerId != "U0002") {
        return false;
    }
    if (currentUser.userId != "U0002") {
        return true;
    }
    return defaultShopIdSet.contains(shop.shopId);
}

std::vector<Shop*> collectShopsByScope(std::vector<Shop>& shops,
                                       const User& currentUser,
                                       const std::set<std::string>& defaultShopIdSet,
                                       SellerOrderScope scope) {
    std::vector<Shop*> result;
    for (auto& s : shops) {
        const bool isDef = isDefaultShop(s, currentUser, defaultShopIdSet);
        if (scope == SellerOrderScope::DefaultShops) {
            if (isDef) {
                result.push_back(&s);
            }
        } else {
            if (s.sellerId == currentUser.userId && !isDef) {
                result.push_back(&s);
            }
        }
    }
    return result;
}

std::size_t pickInitialShopIdx(const std::vector<Shop*>& scopedShops,
                               const std::vector<Order>& orders) {
    const auto pendingShop = std::ranges::find_if(scopedShops, [&](const Shop* shop) {
        return std::ranges::any_of(orders, [&](const Order& order) {
            return order.shopId == shop->shopId && order.status == OrderStatus::PendingSeller;
        });
    });
    return pendingShop == scopedShops.end()
               ? 0
               : static_cast<std::size_t>(pendingShop - scopedShops.begin());
}

struct ScopeSummary {
    std::size_t shopCount = 0;
    int pendingOrders = 0;
    int activeOrders = 0;
    std::string preview;
};

ScopeSummary summarizeScope(const std::vector<Shop*>& scopedShops,
                            const std::vector<Order>& orders) {
    ScopeSummary sum;
    sum.shopCount = scopedShops.size();
    std::set<std::string> ids;
    for (const Shop* s : scopedShops) {
        ids.insert(s->shopId);
    }
    for (const auto& o : orders) {
        if (!ids.contains(o.shopId)) {
            continue;
        }
        if (o.status == OrderStatus::PendingSeller) {
            ++sum.pendingOrders;
        }
        if (o.status != OrderStatus::Completed && o.status != OrderStatus::Cancelled) {
            ++sum.activeOrders;
        }
    }
    if (scopedShops.size() == 1) {
        sum.preview = scopedShops[0]->name;
    } else if (scopedShops.size() > 1) {
        sum.preview = scopedShops[0]->name + " 等" + std::to_string(scopedShops.size()) + "家";
    }
    return sum;
}

bool runSellerScopeSelector(std::istream& input,
                            std::ostream& output,
                            const User& currentUser,
                            std::vector<Shop>& shops,
                            const std::vector<Order>& orders,
                            const std::set<std::string>& defaultShopIdSet,
                            SellerOrderScope& outScope,
                            bool initialPick = true) {
    std::string msg = initialPick
                          ? "請選擇要查看的訂單範圍：1 查看自己店家的訂單｜2 查看預設店家的訂單｜Enter 返回主選單。"
                          : "切換檢視範圍：1 自己店家的訂單｜2 預設店家的訂單｜Enter 返回目前後台。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        const auto ownShops = collectShopsByScope(shops, currentUser, defaultShopIdSet, SellerOrderScope::OwnShops);
        const auto defaultShops = collectShopsByScope(shops, currentUser, defaultShopIdSet, SellerOrderScope::DefaultShops);
        const ScopeSummary ownSum = summarizeScope(ownShops, orders);
        const ScopeSummary defSum = summarizeScope(defaultShops, orders);

        std::ostringstream frame;
        frame << renderBanner(initialPick ? "賣家端  •  選擇訂單範圍" : "賣家端  •  切換訂單範圍",
                              "賣家: " + currentUser.username);

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeAmber) + ansi::kBold + " MODE " + ansi::kReset +
                        ansi::kPrice + " 選擇要管理的店家與訂單（避免介面混亂）" + ansi::kReset,
                        innerW, ansi::kBorderAmber) << '\n';
        frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';

        frame << boxRow(std::string(ansi::kAccent) + ansi::kBold + "[ 1] " + ansi::kReset +
                        ansi::kBold + ansi::kText + "查看自己店家的訂單" + ansi::kReset +
                        (ownSum.pendingOrders > 0
                             ? (std::string("  ") + ansi::kBadgeRed + ansi::kBold + " 待確認 " +
                                std::to_string(ownSum.pendingOrders) + " " + ansi::kReset)
                             : ""),
                        innerW, ansi::kBorderAmber) << '\n';
        if (ownSum.shopCount == 0) {
            frame << boxRow(std::string(ansi::kMuted) +
                            "     尚未建立自己的店家（選擇此項後將引導建立新店家）" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
        } else {
            frame << boxRow(std::string(ansi::kMuted) + "     共 " + std::to_string(ownSum.shopCount) +
                            " 間店家｜待確認 " + std::to_string(ownSum.pendingOrders) +
                            " 筆｜進行中 " + std::to_string(ownSum.activeOrders) +
                            " 筆（" + ownSum.preview + "）" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
        }

        frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';
        frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
        frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';

        frame << boxRow(std::string(ansi::kPrice) + ansi::kBold + "[ 2] " + ansi::kReset +
                        ansi::kBold + ansi::kText + "查看預設店家的訂單" + ansi::kReset +
                        (defSum.pendingOrders > 0
                             ? (std::string("  ") + ansi::kBadgeAmber + ansi::kBold + " 待確認 " +
                                std::to_string(defSum.pendingOrders) + " " + ansi::kReset)
                             : ""),
                        innerW, ansi::kBorderAmber) << '\n';
        if (defSum.shopCount == 0) {
            frame << boxRow(std::string(ansi::kMuted) +
                            "     目前沒有系統預設店家" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
        } else {
            frame << boxRow(std::string(ansi::kMuted) + "     共 " + std::to_string(defSum.shopCount) +
                            " 間預設店家｜待確認 " + std::to_string(defSum.pendingOrders) +
                            " 筆｜進行中 " + std::to_string(defSum.activeOrders) +
                            " 筆（" + defSum.preview + "）" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
        }

        frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';
        frame << boxBottom(innerW, ansi::kBorderAmber) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("1", "自己店家訂單")
              << keycap("2", "預設店家訂單")
              << keycap("Enter / q", initialPick ? "返回主選單" : "返回後台") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << frame.str() << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(output, kTotalW, false);
            if (!std::getline(input, line)) {
                return false;
            }
        }
        const std::string cmd = toLowerAscii(trim(stripCr(line)));
        if (cmd.empty() || cmd == "q" || cmd == "quit" || cmd == "b") {
            return false;
        }
        if (cmd == "1") {
            outScope = SellerOrderScope::OwnShops;
            return true;
        }
        if (cmd == "2") {
            if (defaultShops.empty()) {
                msg = "目前沒有預設店家可查看，請輸入 1 查看或建立自己的店家。";
                msgKind = StatusKind::Error;
                continue;
            }
            outScope = SellerOrderScope::DefaultShops;
            return true;
        }
        msg = "無效選項：「" + cmd + "」，請輸入 1（自己店家）、2（預設店家），或按 Enter 返回。";
        msgKind = StatusKind::Error;
    }
}

std::string buildSellerScreen(const User& currentUser,
                              SellerOrderScope scope,
                              const Shop& shop,
                              std::size_t shopPos,
                              std::size_t totalOwnedShops,
                              const std::vector<Product*>& shopProducts,
                              const std::vector<Order>& scopeOrders,
                              const std::vector<Order>& visibleOrders,
                              const std::map<std::string, std::string>& shopNames,
                              int otherBranchPending,
                              int totalOwnedPending,
                              bool allBranchesOrders,
                              bool activeOrdersOnly,
                              const std::string& status,
                              StatusKind statusKind,
                              bool isCooking = false) {
    std::ostringstream frame;
    const std::string scopeName = sellerScopeLabel(scope);

    std::string rightMeta = "賣家:" + currentUser.username +
                            " • " + scopeName + ":" + std::to_string(totalOwnedShops) +
                            " • 待:" + std::to_string(totalOwnedPending);
    if (otherBranchPending > 0 && !allBranchesOrders) {
        rightMeta += " (他店" + std::to_string(otherBranchPending) + ")";
    }
    frame << renderBanner("賣家(" + scopeName + ")", rightMeta);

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
                          ansi::kMuted + " 接單（1-5 秒自動備餐完成）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kPrice) + "管理商品：" + ansi::kText + "a" +
                          ansi::kMuted + " 新增｜" + ansi::kText + "e 1" + ansi::kMuted + " 改價｜" +
                          ansi::kText + "m 1" + ansi::kMuted + " 屬性｜" + ansi::kText + "h" + ansi::kMuted + " 教學" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel (Orders — newest first, index matches y/n/d/i commands)
    std::vector<std::string> right;
    const std::string scopeTag = allBranchesOrders
                                     ? (std::string(ansi::kBadgeGreen) + ansi::kBold + " 全店 " + ansi::kReset)
                                     : (std::string(ansi::kMuted) + "本店" + ansi::kReset);
    const std::string filterTag = activeOrdersOnly
                                      ? (std::string(ansi::kBadgeBlue) + ansi::kBold + " 進行 " + ansi::kReset)
                                      : (std::string(ansi::kMuted) + "全部" + ansi::kReset);
    const std::string countLabel = activeOrdersOnly
                                       ? ("(" + std::to_string(visibleOrders.size()) + "/" +
                                          std::to_string(scopeOrders.size()) + ")")
                                       : ("(" + std::to_string(scopeOrders.size()) + ")");
    const std::string ordBadge = std::string(ansi::kBadgeAmber) + ansi::kBold + " ORDERS " + ansi::kReset +
                                 " " + ansi::kPrice + countLabel + ansi::kReset + " " + scopeTag + " " + filterTag;
    right.push_back(boxTop(ordBadge, kRightW, ansi::kBorderAmber));

    if (otherBranchPending > 0 && !allBranchesOrders) {
        right.push_back(boxRow(std::string(ansi::kPrice) + ansi::kBold + "⚠ 他店有 " +
                               std::to_string(otherBranchPending) + " 筆待接單（按 g 跨店接單）" + ansi::kReset,
                               kRightW, ansi::kBorderAmber));
    }

    if (visibleOrders.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderAmber));
        if (activeOrdersOnly && !scopeOrders.empty()) {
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
            const auto snit = shopNames.find(o.shopId);
            const std::string shopPrefix = allBranchesOrders
                                               ? ("[" + (snit != shopNames.end() ? snit->second : o.shopId) + "] ")
                                               : "";
            right.push_back(boxRow(std::string(ansi::kMuted) + "   " + shopPrefix + summarizeOrderItems(o) + ansi::kReset,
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
        long long activeRevenue = 0;
        if (allBranchesOrders) {
            for (const auto& o : scopeOrders) {
                if (o.status != OrderStatus::Cancelled) {
                    activeRevenue += o.totalPrice;
                }
            }
        } else {
            activeRevenue = calculateShopRevenueStats(scopeOrders, shop.shopId).activeRevenue;
        }
        const int revClamped = static_cast<int>(std::min<long long>(activeRevenue, std::numeric_limits<int>::max()));
        const std::string label = allBranchesOrders ? ("全" + scopeName + "有效金額") : "有效訂單金額";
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
          << keycap("p 10", "調價%") << "\n"
          << " "
          << keycap("y 1", "接單備餐")
          << keycap("n 1", "拒單")
          << keycap("g", allBranchesOrders ? "看本店" : "全範圍單")
          << keycap("f", activeOrdersOnly ? "全部訂單" : "只看進行中")
          << keycap("i 1", "詳情")
          << keycap("k", "營收") << "\n"
          << " "
          << keycap("w", "店資訊")
          << keycap("s", "分店管理")
          << keycap("o", "切自己/預設")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n";
    if (isCooking) {
        frame << ansi::kPrice << ansi::kBold << "⏳ 備餐中，請稍候..." << ansi::kReset << "\n";
    } else {
        frame << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;
    }

    return frame.str();
}

bool createShopForSeller(std::istream& input, std::ostream& output,
                         const User& currentUser, std::vector<Shop>& shops,
                         const std::set<std::string>& reservedIds,
                         bool isFirstShop = true) {
    const std::string promptText = isFirstShop
                                       ? "此賣家帳號尚未建立店家，請先填寫店家資訊（按 Enter 或 q 取消）。"
                                       : "新增分店：請填寫新分店資訊（按 Enter 或 q 取消）。";
    output << renderBanner(isFirstShop ? "建立新店家" : "開設新分店", currentUser.username)
              << renderStatusBox(promptText, StatusKind::Info)
              << std::flush;
    const std::string name = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 店家名稱: " + ansi::kReset);
    if (name.empty() || toLowerAscii(name) == "q") {
        return false;
    }
    std::string address = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 店家地址: " + ansi::kReset);
    const std::string category = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 餐點分類（例：便當、麵食）: " + ansi::kReset);

    MapSpot spot;
    if (mapReady() && pickMapSpot(input, output, name, spot) && address.empty()) {
        address = spot.name;
    }

    std::vector<std::string> ids;
    ids.reserve(shops.size() + reservedIds.size());
    for (const auto& s : shops) {
        ids.push_back(s.shopId);
    }
    for (const auto& reservedId : reservedIds) {
        ids.push_back(reservedId);
    }
    const std::string shopId = nextId("S", ids);
    shops.push_back(Shop{shopId, currentUser.userId, name, address, true, category.empty() ? "精選" : category,
                         spot.lat, spot.lng});
    return true;
}

std::size_t runSellerShopSelector(std::istream& input, std::ostream& output,
                                  const User& currentUser,
                                  SellerOrderScope scope,
                                  const std::set<std::string>& defaultShopIdSet,
                                  std::vector<Shop>& shops,
                                  const std::vector<Product>& allProducts,
                                  const std::vector<Order>& orders,
                                  std::size_t currentIdx,
                                  bool& changed,
                                  std::string& outStatus,
                                  StatusKind& outKind) {
    const bool allowCreate = (scope == SellerOrderScope::OwnShops);
    const std::string scopeName = sellerScopeLabel(scope);
    std::string msg = allowCreate
                          ? "輸入 1-N 切換分店｜n 開設新分店｜t <編號> 快速開關店｜Enter 返回。"
                          : "輸入 1-N 切換預設店家｜t <編號> 快速開關店｜Enter 返回。";
    StatusKind msgKind = StatusKind::Info;
    bool hasActionStatus = false;

    while (true) {
        std::vector<Shop*> ownedShops = collectShopsByScope(shops, currentUser, defaultShopIdSet, scope);
        if (ownedShops.empty()) {
            return 0;
        }
        if (currentIdx >= ownedShops.size()) {
            currentIdx = 0;
        }

        std::ostringstream frame;
        frame << renderBanner("分店管理中心  •  " + scopeName, currentUser.username + "  •  共 " +
                              std::to_string(ownedShops.size()) + " 間店家");

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " BRANCHES " + ansi::kReset +
                        ansi::kAccent + " " + scopeName + "列表" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow(std::string(ansi::kMuted) +
                        padRight("編號", 5) + padRight("狀態", 7) +
                        padRight("店家名稱", 23) + padRight("分類", 7) +
                        padLeft("商品", 5) + "  " + padLeft("待接", 5) + "  " +
                        padLeft("有效營收", 9) + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';

        for (std::size_t i = 0; i < ownedShops.size(); ++i) {
            const Shop& s = *ownedShops[i];
            int prodCount = 0;
            for (const auto& p : allProducts) {
                if (p.shopId == s.shopId) ++prodCount;
            }
            const auto stats = calculateShopRevenueStats(orders, s.shopId);
            const int revClamped = static_cast<int>(
                std::min<long long>(stats.activeRevenue, std::numeric_limits<int>::max()));
            const std::string cat = s.category.empty() ? "精選" : s.category;
            const std::string stLabel = s.isOpen
                                            ? (std::string(ansi::kGreen) + "營業中" + ansi::kReset)
                                            : (std::string(ansi::kRed) + "休息中" + ansi::kReset);
            const std::string curMark = (i == currentIdx) ? "▸" : " ";
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset
                << ansi::kAccent << curMark << ansi::kReset
                << stLabel << " "
                << ansi::kText << padRight(s.name, 22) << ansi::kReset << " "
                << ansi::kMuted << padRight(cat, 6) << ansi::kReset << " "
                << ansi::kMuted << padLeft(std::to_string(prodCount) + "項", 5) << ansi::kReset << "  "
                << (stats.pendingOrders > 0 ? (std::string(ansi::kPrice) + ansi::kBold) : std::string(ansi::kMuted))
                << padLeft(std::to_string(stats.pendingOrders) + "筆", 5) << ansi::kReset << "  "
                << ansi::kGreen << padLeft(formatMoney(revClamped), 9) << ansi::kReset;
            frame << boxRow(row.str(), innerW, ansi::kBorderAccent) << '\n';
        }
        frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("1-" + std::to_string(ownedShops.size()), "切換分店");
        if (allowCreate) {
            frame << keycap("n", "開設新分店");
        }
        frame << keycap("t 1", "開關分店")
              << keycap("Enter", "返回後台") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << frame.str() << std::flush;
        }
        std::string line;
        {
            ScopedSnowAnimator animator(output, kTotalW, false);
            if (!std::getline(input, line)) {
                return currentIdx;
            }
        }
        line = trim(stripCr(line));
        const std::string lowerLine = toLowerAscii(line);
        if (lowerLine.empty() || lowerLine == "b" || lowerLine == "q") {
            if (hasActionStatus) {
                outStatus = msg;
                outKind = msgKind;
            }
            return currentIdx;
        }

        std::istringstream iss(line);
        std::string cmd;
        std::string arg;
        std::string extra;
        iss >> cmd >> arg >> extra;
        cmd = toLowerAscii(cmd);

        if (cmd == "n" || cmd == "new" || cmd == "add") {
            if (!allowCreate) {
                msg = "預設店家模式不可新增分店，請返回後台按 o 切至「自己店家」模式建立新店家。";
                msgKind = StatusKind::Error;
                continue;
            }
            if (createShopForSeller(input, output, currentUser, shops, defaultShopIdSet, false)) {
                changed = true;
                const auto updatedOwned = collectShopsByScope(shops, currentUser, defaultShopIdSet, scope);
                currentIdx = updatedOwned.empty() ? 0 : (updatedOwned.size() - 1);
                msg = "已成功開設新分店！「" + shops.back().name + "」（" + shops.back().shopId + "），可輸入編號或 Enter 進入管理。";
                msgKind = StatusKind::Ok;
                hasActionStatus = true;
            } else {
                msg = "已取消開設新分店";
                msgKind = StatusKind::Info;
            }
            continue;
        }
        if (cmd == "t" || cmd == "toggle") {
            int target = 0;
            if (!parseInt(arg, target) || !extra.empty() ||
                target < 1 || target > static_cast<int>(ownedShops.size())) {
                msg = "格式錯誤，請輸入 t <分店編號>（例：t 1）";
                msgKind = StatusKind::Error;
                continue;
            }
            Shop& s = *ownedShops[static_cast<std::size_t>(target - 1)];
            toggleShopOpen(s, !s.isOpen);
            changed = true;
            msg = "已將分店「" + s.name + "」設為" + (s.isOpen ? "營業中" : "休息中");
            msgKind = StatusKind::Ok;
            hasActionStatus = true;
            continue;
        }

        int choice = 0;
        if (!parseInt(line, choice) || choice < 1 || choice > static_cast<int>(ownedShops.size())) {
            msg = allowCreate
                      ? ("請輸入 1-" + std::to_string(ownedShops.size()) + "、n 新增分店、t <編號> 開關店，或 Enter 返回。")
                      : ("請輸入 1-" + std::to_string(ownedShops.size()) + "、t <編號> 開關店，或 Enter 返回。");
            msgKind = StatusKind::Error;
            continue;
        }
        const std::size_t nextIdx = static_cast<std::size_t>(choice - 1);
        outStatus = "已切換管理分店至「" + ownedShops[nextIdx]->name + "」";
        outKind = StatusKind::Ok;
        return nextIdx;
    }
}

} // namespace

bool runSellerMenu(std::istream& input, std::ostream& output,
                   User& currentUser,
                   std::vector<Shop>& shops,
                   std::vector<Product>& products,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries,
                   const std::vector<std::string>& defaultShopIds) {
    const std::set<std::string> defaultShopIdSet(defaultShopIds.begin(), defaultShopIds.end());

    bool changed = false;
    SellerOrderScope scope = SellerOrderScope::OwnShops;
    while (true) {
        if (!runSellerScopeSelector(input, output, currentUser, shops, orders, defaultShopIdSet, scope, true)) {
            return changed;
        }
        auto initialScoped = collectShopsByScope(shops, currentUser, defaultShopIdSet, scope);
        if (initialScoped.empty() && scope == SellerOrderScope::OwnShops) {
            if (!createShopForSeller(input, output, currentUser, shops, defaultShopIdSet, true)) {
                if (!input) {
                    return changed;
                }
                continue;
            }
            changed = true;
            initialScoped = collectShopsByScope(shops, currentUser, defaultShopIdSet, scope);
        }
        if (!initialScoped.empty()) {
            break;
        }
    }

    auto collectOwned = [&]() {
        return collectShopsByScope(shops, currentUser, defaultShopIdSet, scope);
    };

    std::vector<Shop*> ownedShops = collectOwned();
    std::size_t currentShopIdx = pickInitialShopIdx(ownedShops, orders);
    bool activeOrdersOnly = false;
    bool allBranchesOrders = false;
    std::string status = std::string("目前模式：「") + sellerScopeLabel(scope) +
                         "」｜y 1 接單自動備餐｜s 管理分店｜o 切自己/預設";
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

        std::map<std::string, std::string> ownedShopNames;
        for (const Shop* os : ownedShops) {
            ownedShopNames[os->shopId] = os->name;
        }

        std::vector<Product*> shopProducts;
        for (auto& p : products) {
            if (p.shopId == shop.shopId) {
                shopProducts.push_back(&p);
            }
        }

        int otherBranchPending = 0;
        int totalOwnedPending = 0;
        std::vector<Order> scopeOrders;
        for (auto it = orders.rbegin(); it != orders.rend(); ++it) {
            if (!ownedShopNames.contains(it->shopId)) {
                continue;
            }
            if (it->status == OrderStatus::PendingSeller) {
                ++totalOwnedPending;
                if (it->shopId != shop.shopId) {
                    ++otherBranchPending;
                }
            }
            if (allBranchesOrders || it->shopId == shop.shopId) {
                scopeOrders.push_back(*it);
            }
        }

        std::vector<Order> visibleOrders;
        if (activeOrdersOnly) {
            for (const auto& o : scopeOrders) {
                if (o.status != OrderStatus::Completed && o.status != OrderStatus::Cancelled) {
                    visibleOrders.push_back(o);
                }
            }
        } else {
            visibleOrders = scopeOrders;
        }

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << buildSellerScreen(currentUser, scope, shop, currentShopIdx, ownedShops.size(),
                                        shopProducts, scopeOrders, visibleOrders, ownedShopNames,
                                        otherBranchPending, totalOwnedPending,
                                        allBranchesOrders, activeOrdersOnly,
                                        status, statusKind)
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
            runTutorialFlow(input, output, TutorialPage::Seller);
            status = "已返回賣家後台（輸入 y 1 接單，1-5 秒自動備餐完成）";
            statusKind = StatusKind::Info;
        } else if (cmd == "t") {
            toggleShopOpen(shop, !shop.isOpen);
            changed = true;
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
                currentShopIdx = runSellerShopSelector(input, output, currentUser, scope, defaultShopIdSet, shops, products, orders, currentShopIdx, changed, status, statusKind);
            }
        } else if (cmd == "o" || cmd == "mode" || cmd == "scope") {
            SellerOrderScope nextScope = scope;
            if (!runSellerScopeSelector(input, output, currentUser, shops, orders, defaultShopIdSet, nextScope, false)) {
                status = std::string("維持目前模式：「") + sellerScopeLabel(scope) + "」";
                statusKind = StatusKind::Info;
                continue;
            }
            if (nextScope == SellerOrderScope::OwnShops &&
                collectShopsByScope(shops, currentUser, defaultShopIdSet, nextScope).empty()) {
                if (!createShopForSeller(input, output, currentUser, shops, defaultShopIdSet, true)) {
                    status = "已取消建立新店家，維持目前模式";
                    statusKind = StatusKind::Info;
                    continue;
                }
                changed = true;
            }
            scope = nextScope;
            ownedShops = collectOwned();
            currentShopIdx = pickInitialShopIdx(ownedShops, orders);
            allBranchesOrders = false;
            status = std::string("已切換為「") + sellerScopeLabel(scope) + "」模式（共 " +
                     std::to_string(ownedShops.size()) + " 間店家）";
            statusKind = StatusKind::Ok;
        } else if (cmd == "a") {
            const std::string name = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 新商品名稱（Enter 取消）: " + ansi::kReset);
            if (name.empty()) {
                status = "已取消新增商品";
                statusKind = StatusKind::Info;
                continue;
            }
            const std::string priceRaw = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 商品單價: " + ansi::kReset);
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
            changed = true;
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

            const std::string newNameInput = readLineTrimmed(input, output,
                std::string(ansi::kAccent) + "❯ 新名稱（目前：" + oldName + "，Enter 保持不變）: " + ansi::kReset);
            const std::string newPriceInput = readLineTrimmed(input, output,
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
            if (finalName != oldName || finalPrice != oldPrice) {
                changed = true;
                status = "已更新商品「" + finalName + "」" + formatMoney(finalPrice);
            } else {
                status = "商品「" + finalName + "」未變更";
                statusKind = StatusKind::Info;
            }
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

            const std::string catInput = readLineTrimmed(input, output,
                std::string(ansi::kAccent) + "❯ 分類（目前：" + (oldCat.empty() ? "未設定" : oldCat) +
                "，Enter 保持不變）: " + ansi::kReset);
            const std::string vegInput = toLowerAscii(readLineTrimmed(input, output,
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
            const std::string spicyInput = readLineTrimmed(input, output,
                std::string(ansi::kAccent) + "❯ 辣度（目前：" + std::to_string(oldSpicy) +
                "，0 以上整數，Enter 保持不變）: " + ansi::kReset);
            int finalSpicy = oldSpicy;
            if (!spicyInput.empty() && (!parseInt(spicyInput, finalSpicy) || finalSpicy < 0)) {
                status = "辣度必須為 0 以上的整數";
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string allergenInput = readLineTrimmed(input, output,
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
            if (finalCat != oldCat || finalVeg != oldVeg ||
                finalSpicy != oldSpicy || finalAllergens != oldAllergens) {
                changed = true;
                status = "已更新「" + targetName + "」屬性（分類：" + (finalCat.empty() ? "未設定" : finalCat) +
                         "｜" + (finalVeg ? "素" : "葷/未標") + "｜辣度 " + std::to_string(finalSpicy) +
                         "｜過敏原：" + (finalAllergens.empty() ? "無" : finalAllergens) + "）";
            } else {
                status = "「" + targetName + "」屬性未變更";
                statusKind = StatusKind::Info;
            }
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
            changed = true;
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
            changed = true;
            status = "已永久刪除商品「" + targetName + "」（" + targetId + "）";
        } else if (cmd == "w") {
            const std::string oldName = shop.name;
            const std::string oldAddr = shop.address;
            const double oldLat = shop.lat;
            const double oldLng = shop.lng;
            const std::string newNameInput = readLineTrimmed(input, output,
                std::string(ansi::kAccent) + "❯ 新店名（目前：" + shop.name + "，Enter 保持不變）: " + ansi::kReset);
            const std::string newAddrInput = readLineTrimmed(input, output,
                std::string(ansi::kAccent) + "❯ 新地址（目前：" + shop.address + "，Enter 保持不變）: " + ansi::kReset);
            const std::string finalName = newNameInput.empty() ? shop.name : newNameInput;
            const std::string finalAddr = newAddrInput.empty() ? shop.address : newAddrInput;
            std::string errMsg;
            if (!editShopInfo(shop, finalName, finalAddr, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            if (mapReady()) {
                const std::string answer = readLineTrimmed(input, output,
                    std::string(ansi::kAccent) + "❯ 要在地圖上重選位置嗎？（y 重選，Enter 保持不變）: " + ansi::kReset);
                MapSpot spot;
                if (toLowerAscii(answer) == "y" && pickMapSpot(input, output, shop.name, spot)) {
                    shop.lat = spot.lat;
                    shop.lng = spot.lng;
                }
            }
            if (shop.name != oldName || shop.address != oldAddr ||
                shop.lat != oldLat || shop.lng != oldLng) {
                changed = true;
                status = "已更新店家資訊：「" + shop.name + "」" +
                         (shop.address.empty() ? "" : ("｜" + shop.address));
            } else {
                status = "店家資訊未變更";
                statusKind = StatusKind::Info;
            }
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
            changed = true;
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
        } else if (cmd == "g" || cmd == "all") {
            allBranchesOrders = !allBranchesOrders;
            status = allBranchesOrders
                         ? (std::string("訂單面板已切換為「全") + sellerScopeLabel(scope) + "訂單總覽」（可直接接取此範圍內任一店家訂單）")
                         : "訂單面板已切換為「僅顯示本店訂單」";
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
                     (o.destination.empty() ? "" : "\n送到：" + o.destination) +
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
            const auto snit = ownedShopNames.find(mutOrder->shopId);
            const std::string orderBranchTag = "（" + (snit != ownedShopNames.end() ? snit->second : mutOrder->shopId) + "）";
            if (cmd == "y") {
                if (!acceptOrder(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    changed = true;
                    static std::mt19937 cookingRng{std::random_device{}()};
                    const std::string cookingPhrase = pickRandomCookingPhrase(cookingRng);
                    std::uniform_int_distribution<int> waitDist(1, 5);
                    const int waitSeconds = waitDist(cookingRng);

                    // Update displayed order lists so the screen immediately shows [備餐中] + cooking message.
                    for (auto& o : scopeOrders) {
                        if (o.orderId == orderId) {
                            o.status = mutOrder->status;
                        }
                    }
                    for (auto& o : visibleOrders) {
                        if (o.orderId == orderId) {
                            o.status = mutOrder->status;
                        }
                    }
                    const int nextTotalPending = std::max(0, totalOwnedPending - 1);
                    const int nextOtherPending = (mutOrder->shopId != shop.shopId)
                                                     ? std::max(0, otherBranchPending - 1)
                                                     : otherBranchPending;
                    const std::string cookingStatus =
                        "已接單 " + orderId + orderBranchTag + "｜" + cookingPhrase;
                    {
                        std::lock_guard<std::mutex> ioLock(consoleMutex());
                        output << buildSellerScreen(currentUser, scope, shop, currentShopIdx, ownedShops.size(),
                                                    shopProducts, scopeOrders, visibleOrders, ownedShopNames,
                                                    nextOtherPending, nextTotalPending,
                                                    allBranchesOrders, activeOrdersOnly,
                                                    cookingStatus, StatusKind::Info, true)
                               << std::flush;
                    }
                    if (&output == &std::cout) {
                        std::this_thread::sleep_for(std::chrono::seconds(waitSeconds));
                    }

                    if (!markReadyForDriver(*mutOrder, errMsg)) {
                        status = errMsg;
                        statusKind = StatusKind::Error;
                    } else {
                        status = "訂單 " + orderId + " 備餐完成！狀態更新為「等待外送員」" + orderBranchTag;
                        statusKind = StatusKind::Ok;
                    }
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
                    changed = true;
                    status = "已拒絕訂單 " + orderId + "（訂單與外送狀態皆已取消）" + orderBranchTag;
                    statusKind = StatusKind::Info;
                }
            } else {
                if (!markReadyForDriver(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    changed = true;
                    status = "訂單 " + orderId + " 備餐完成！狀態更新為「等待外送員」" + orderBranchTag;
                }
            }
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
    return changed;
}

} // namespace cpl::food
