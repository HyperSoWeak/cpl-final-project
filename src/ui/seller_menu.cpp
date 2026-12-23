#include "ui/menu.hpp"

#include "domain/seller.hpp"
#include "domain/id.hpp"
#include "text.hpp"
#include "ui/detail.hpp"

#include <algorithm>
#include <limits>
#include <sstream>

namespace cpl::food {

namespace {

using namespace ui;
using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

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

std::size_t runSellerShopSelector(std::istream& input, std::ostream& output,
                                  const std::vector<Shop*>& ownedShops,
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

        output << frame.str() << std::flush;
        std::string line;
        if (!std::getline(input, line)) {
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

bool createShopForSeller(std::istream& input, std::ostream& output,
                         const User& currentUser, std::vector<Shop>& shops) {
    output << renderBanner("建立新店家", currentUser.username)
              << renderStatusBox("此賣家帳號尚未建立店家，請先填寫店家資訊（直接按 Enter 可取消）。", StatusKind::Info)
              << std::flush;
    const std::string name = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 店家名稱: " + ansi::kReset);
    if (name.empty()) {
        return false;
    }
    const std::string address = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 店家地址: " + ansi::kReset);
    const std::string category = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 餐點分類（例：便當、麵食）: " + ansi::kReset);

    std::vector<std::string> ids;
    ids.reserve(shops.size());
    for (const auto& s : shops) {
        ids.push_back(s.shopId);
    }
    const std::string shopId = nextId("S", ids);
    shops.push_back(Shop{shopId, currentUser.userId, name, address, true, category.empty() ? "精選" : category});
    return true;
}

} // namespace

bool runSellerMenu(std::istream& input, std::ostream& output,
                   User& currentUser,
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

    bool changed = false;
    std::vector<Shop*> ownedShops = collectOwned();
    if (ownedShops.empty()) {
        if (!createShopForSeller(input, output, currentUser, shops)) {
            return false;
        }
        changed = true;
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

        output << buildSellerScreen(currentUser, shop, currentShopIdx, ownedShops.size(),
                                       shopProducts, allShopOrders, visibleOrders, activeOrdersOnly,
                                       status, statusKind)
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
            runTutorialFlow(input, output, TutorialPage::Seller);
            status = "已返回賣家後台（依畫面編號輸入 y 接單、d 備餐完成）";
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
                currentShopIdx = runSellerShopSelector(input, output, ownedShops, products, orders, currentShopIdx, status, statusKind);
            }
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
            changed = true;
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
            changed = true;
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
            changed = true;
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
                    changed = true;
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
                    changed = true;
                    status = "已拒絕訂單 " + orderId + "（訂單與外送狀態皆已取消）";
                    statusKind = StatusKind::Info;
                }
            } else {
                if (!markReadyForDriver(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    changed = true;
                    status = "訂單 " + orderId + " 備餐完成！狀態更新為「等待外送員」";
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
