#include "ui/menu.hpp"

#include "domain/driver.hpp"
#include "text.hpp"
#include "ui/detail.hpp"
#include "ui/map.hpp"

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

std::string deliveryStatusLabel(DeliveryStatus st) {
    switch (st) {
        case DeliveryStatus::Assigned:   return "已接單";
        case DeliveryStatus::PickedUp:   return "已取餐";
        case DeliveryStatus::Delivering: return "配送中";
        case DeliveryStatus::Delivered:  return "已送達";
        case DeliveryStatus::Cancelled:  return "已取消";
    }
    return "未知";
}

const char* deliveryStatusColor(DeliveryStatus st) {
    switch (st) {
        case DeliveryStatus::Assigned:   return ansi::kPrice;
        case DeliveryStatus::PickedUp:   return ansi::kAccent;
        case DeliveryStatus::Delivering: return ansi::kAccent;
        case DeliveryStatus::Delivered:  return ansi::kGreen;
        case DeliveryStatus::Cancelled:  return ansi::kRed;
    }
    return ansi::kMuted;
}

std::string buildDriverScreen(const User& currentUser,
                              const std::vector<Shop>& shops,
                              const std::vector<Order>& allOrders,
                              const std::vector<Order>& poolOrders,
                              const std::vector<Delivery>& visibleDeliveries,
                              const DriverEarningsStats& stats,
                              DriverOrderSort sortOrder,
                              bool activeOnly,
                              const std::string& status,
                              StatusKind statusKind) {
    std::map<std::string, const Shop*> shopById;
    for (const auto& s : shops) {
        shopById[s.shopId] = &s;
    }
    std::map<std::string, const Order*> orderById;
    for (const auto& o : allOrders) {
        orderById[o.orderId] = &o;
    }

    const char* sortLabel = "最早優先";
    if (sortOrder == DriverOrderSort::HighestFee) sortLabel = "外送費最高";
    if (sortOrder == DriverOrderSort::HighestOrderTotal) sortLabel = "金額最高";

    std::ostringstream frame;
    const std::string rightMeta = "外送員: " + currentUser.username +
                                  "  •  可接: " + std::to_string(poolOrders.size()) +
                                  "  •  進行中: " + std::to_string(stats.activeCount);
    frame << renderBanner("外送員派單中心", rightMeta);

    // Left Panel: Available Orders Pool
    std::vector<std::string> left;
    const std::string poolTitle = std::string(ansi::kBadgeBlue) + ansi::kBold + " POOL " + ansi::kReset +
                                  ansi::kAccent + " 可接外送訂單 (" + std::to_string(poolOrders.size()) + ")" +
                                  ansi::kMuted + " · " + sortLabel + ansi::kReset;
    left.push_back(boxTop(poolTitle, kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) +
                          padRight("編號", 5) + padRight("單號", 6) +
                          padRight("店家名稱", 19) + padLeft("總額", 7) + " " +
                          padLeft("外送費", 8) + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));

    if (poolOrders.empty()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "      目前沒有待外送員接單的訂單" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "   待賣家「備餐完成」後會顯示於此" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
    } else {
        for (std::size_t i = 0; i < poolOrders.size(); ++i) {
            const Order& o = poolOrders[i];
            const auto sit = shopById.find(o.shopId);
            const std::string sName = (sit != shopById.end()) ? sit->second->name : o.shopId;
            const int fee = calculateDeliveryFee(o);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << ansi::kText << padRight(o.orderId, 5) << ansi::kReset << " "
                << ansi::kText << padRight(sName, 18) << ansi::kReset << " "
                << ansi::kPrice << padLeft(formatMoney(o.totalPrice), 7) << ansi::kReset << " "
                << ansi::kGreen << ansi::kBold << padLeft("+" + formatMoney(fee), 8) << ansi::kReset;
            left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
        }
    }

    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + "操作：" + ansi::kText + "a 1" +
                          ansi::kMuted + " 接單 → " + ansi::kText + "n 1" + ansi::kMuted + " 下一步（取餐→配送→送達）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + "其他：" + ansi::kText + "x 1" +
                          ansi::kMuted + " 棄單｜" + ansi::kText + "i 1" + ansi::kMuted + " 詳情｜" +
                          ansi::kText + "k" + ansi::kMuted + " 收益" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel: Driver's Own Deliveries
    std::vector<std::string> right;
    const std::string taskFilterTag = activeOnly
                                          ? ("進行中 (" + std::to_string(visibleDeliveries.size()) + "/" +
                                             std::to_string(stats.totalAssigned) + ")")
                                          : ("全部 (" + std::to_string(visibleDeliveries.size()) + ")");
    const std::string taskTitle = std::string(ansi::kBadgeGreen) + ansi::kBold + " TASKS " + ansi::kReset +
                                  ansi::kGreen + " 我的任務 · " + taskFilterTag + ansi::kReset;
    right.push_back(boxTop(taskTitle, kRightW, ansi::kBorderCart));

    if (visibleDeliveries.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) +
                               (activeOnly ? "       目前沒有進行中的配送任務" : "         尚未接過任何配送任務") +
                               ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "      輸入 a 1 從左側接取訂單" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    } else {
        for (std::size_t i = 0; i < visibleDeliveries.size(); ++i) {
            const Delivery& d = visibleDeliveries[i];
            const auto oit = orderById.find(d.orderId);
            const Order* ord = (oit != orderById.end()) ? oit->second : nullptr;
            const int fee = (ord != nullptr) ? calculateDeliveryFee(*ord) : 0;

            std::ostringstream leftPart;
            leftPart << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                     << ansi::kText << d.orderId << ansi::kReset << " "
                     << deliveryStatusColor(d.deliveryStatus) << "[" << deliveryStatusLabel(d.deliveryStatus) << "]" << ansi::kReset;
            const std::string leftStr = leftPart.str();
            const std::string feeStr = "+" + formatMoney(fee);
            const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(leftStr) - visibleWidth(feeStr));
            std::ostringstream head;
            head << leftStr << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                 << ansi::kBold << ansi::kGreen << feeStr << ansi::kReset;
            right.push_back(boxRow(head.str(), kRightW, ansi::kBorderCart));

            if (ord != nullptr) {
                const auto sit = shopById.find(ord->shopId);
                const std::string sName = (sit != shopById.end()) ? sit->second->name : ord->shopId;
                right.push_back(boxRow(std::string(ansi::kMuted) + "   " + sName + " · " +
                                       summarizeOrderItems(*ord) + ansi::kReset,
                                       kRightW, ansi::kBorderCart));
            }
        }
    }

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
        const int earnClamped = static_cast<int>(
            std::min<long long>(stats.totalEarnings, std::numeric_limits<int>::max()));
        const std::string label = "已入帳外送費";
        const std::string earnStr = formatMoney(earnClamped);
        const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(label) - visibleWidth(earnStr));
        std::ostringstream earnRow;
        earnRow << ansi::kBold << ansi::kText << label << ansi::kReset
                << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                << ansi::kBold << ansi::kPrice << earnStr << ansi::kReset;
        right.push_back(boxRow(earnRow.str(), kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("a 1", "接單")
          << keycap("n 1", "下一步")
          << keycap("x 1", "棄單")
          << keycap("i 1", "詳情")
          << keycap("z", "排序") << "\n"
          << " "
          << keycap("f", activeOnly ? "全部" : "進行中")
          << keycap("k", "收益")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

} // namespace

bool runDriverMenu(std::istream& input, std::ostream& output,
                   const User& currentUser,
                   const std::vector<Shop>& shops,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries) {
    DriverOrderSort sortOrder = DriverOrderSort::OldestFirst;
    bool activeOnly = true;
    bool changed = false;
    std::string status = "接單後連輸三次 n 1 即可完成（取餐 → 配送 → 送達）｜輸入 h 看完整教學";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        const std::vector<Order> poolOrders = sortAvailableOrdersForDriver(
            getAvailableOrdersForDriver(orders, deliveries), sortOrder);

        std::vector<Delivery> myDeliveries = activeOnly
                                                 ? getActiveDeliveriesByDriver(deliveries, currentUser.userId)
                                                 : getDeliveriesByDriver(deliveries, currentUser.userId);
        std::reverse(myDeliveries.begin(), myDeliveries.end()); // newest first

        const DriverEarningsStats stats = calculateDriverEarnings(orders, deliveries, currentUser.userId);

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << buildDriverScreen(currentUser, shops, orders, poolOrders, myDeliveries,
                                        stats, sortOrder, activeOnly, status, statusKind)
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
            runTutorialFlow(input, output, TutorialPage::Driver);
            status = "已返回派單中心（接單：a 1 → 推進進度：n 1）";
            statusKind = StatusKind::Info;
        } else if (cmd == "z" || cmd == "sort") {
            if (sortOrder == DriverOrderSort::OldestFirst) {
                sortOrder = DriverOrderSort::HighestFee;
                status = "待接訂單排序已切換為「外送費最高」";
            } else if (sortOrder == DriverOrderSort::HighestFee) {
                sortOrder = DriverOrderSort::HighestOrderTotal;
                status = "待接訂單排序已切換為「訂單金額最高」";
            } else {
                sortOrder = DriverOrderSort::OldestFirst;
                status = "待接訂單排序已切換為「最早優先」";
            }
            statusKind = StatusKind::Info;
        } else if (cmd == "f" || cmd == "filter") {
            activeOnly = !activeOnly;
            status = activeOnly
                         ? "右側任務列表已切換為「僅顯示進行中任務」"
                         : "右側任務列表已切換為「顯示全部歷史紀錄」";
            statusKind = StatusKind::Info;
        } else if (cmd == "k" || cmd == "stats") {
            const int earned = static_cast<int>(
                std::min<long long>(stats.totalEarnings, std::numeric_limits<int>::max()));
            const int pendingEarn = static_cast<int>(
                std::min<long long>(stats.estimatedActive, std::numeric_limits<int>::max()));
            std::ostringstream report;
            report << "累計接單 " << stats.totalAssigned << " 筆（進行中 " << stats.activeCount
                   << "｜已送達 " << stats.deliveredCount << "｜已取消 " << stats.cancelledCount << "）\n"
                   << "已入帳外送費 " << formatMoney(earned)
                   << "｜進行中預估 " << formatMoney(pendingEarn)
                   << "｜平均每單 " << formatMoney(stats.averageFee);
            status = report.str();
            statusKind = StatusKind::Info;
        } else if (cmd == "a") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(poolOrders.size())) {
                status = poolOrders.empty()
                             ? "目前沒有可接的外送訂單"
                             : ("格式錯誤，請輸入: a <1-" + std::to_string(poolOrders.size()) + ">");
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string orderId = poolOrders[static_cast<std::size_t>(idx - 1)].orderId;
            Order* mutOrder = findMutableOrder(orders, orderId);
            Delivery* mutDelivery = findMutableDelivery(deliveries, orderId);
            if (mutOrder == nullptr || mutDelivery == nullptr) {
                status = "找不到訂單 " + orderId + " 或其外送紀錄";
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (!acceptDelivery(currentUser.userId, *mutOrder, *mutDelivery, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            changed = true;
            status = "已接單 " + orderId + "！預估外送費 " +
                     formatMoney(calculateDeliveryFee(*mutOrder)) + "（請前往店家取餐）";
        } else if (cmd == "p" || cmd == "g" || cmd == "s" || cmd == "d" || cmd == "n" || cmd == "x" || cmd == "i") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(myDeliveries.size())) {
                status = myDeliveries.empty()
                             ? "目前沒有可操作的配送任務"
                             : ("格式錯誤，請輸入: " + cmd + " <1-" + std::to_string(myDeliveries.size()) + ">");
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string orderId = myDeliveries[static_cast<std::size_t>(idx - 1)].orderId;
            Order* mutOrder = findMutableOrder(orders, orderId);
            Delivery* mutDelivery = findMutableDelivery(deliveries, orderId);
            if (mutOrder == nullptr || mutDelivery == nullptr) {
                status = "找不到訂單 " + orderId + " 或其外送紀錄";
                statusKind = StatusKind::Error;
                continue;
            }

            if (cmd == "i") {
                std::string shopName = mutOrder->shopId;
                std::string shopAddr;
                for (const auto& s : shops) {
                    if (s.shopId == mutOrder->shopId) {
                        shopName = s.name;
                        shopAddr = s.address;
                        break;
                    }
                }
                status = "任務 " + mutDelivery->deliveryId + "（訂單 " + orderId + "）｜狀態：" +
                         deliveryStatusLabel(mutDelivery->deliveryStatus) +
                         "｜外送費：" + formatMoney(calculateDeliveryFee(*mutOrder)) +
                         "\n店家：" + shopName + (shopAddr.empty() ? "" : ("（" + shopAddr + "）")) +
                         (mutOrder->destination.empty() ? "" : "\n送到：" + mutOrder->destination) +
                         "\n餐點：" + summarizeOrderItems(*mutOrder);
                statusKind = StatusKind::Info;
                continue;
            }

            std::string errMsg;
            if (cmd == "x") {
                if (!releaseDelivery(currentUser.userId, *mutOrder, *mutDelivery, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    changed = true;
                    status = "已釋出訂單 " + orderId + "，已退回待接外送池";
                    statusKind = StatusKind::Info;
                }
                continue;
            }

            DeliveryStatus targetStatus = DeliveryStatus::PickedUp;
            if (cmd == "p") {
                targetStatus = DeliveryStatus::PickedUp;
            } else if (cmd == "g" || cmd == "s") {
                targetStatus = DeliveryStatus::Delivering;
            } else if (cmd == "d") {
                targetStatus = DeliveryStatus::Delivered;
            } else { // "n": smart next-step advancement
                if (mutDelivery->deliveryStatus == DeliveryStatus::Assigned) {
                    targetStatus = DeliveryStatus::PickedUp;
                } else if (mutDelivery->deliveryStatus == DeliveryStatus::PickedUp) {
                    targetStatus = DeliveryStatus::Delivering;
                } else if (mutDelivery->deliveryStatus == DeliveryStatus::Delivering) {
                    targetStatus = DeliveryStatus::Delivered;
                } else {
                    status = "訂單 " + orderId + " 已結束，無法再推進狀態";
                    statusKind = StatusKind::Error;
                    continue;
                }
            }

            if (!updateDeliveryProgress(currentUser.userId, targetStatus, *mutOrder, *mutDelivery, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            changed = true;
            if (targetStatus == DeliveryStatus::PickedUp) {
                status = "訂單 " + orderId + " 已取餐！輸入 g 或 n 開始配送";
            } else if (targetStatus == DeliveryStatus::Delivering) {
                const auto shop = std::ranges::find(shops, mutOrder->shopId, &Shop::shopId);
                if (shop != shops.end() && isOnMap(shop->lat, shop->lng) &&
                    isOnMap(mutOrder->destinationLat, mutOrder->destinationLng)) {
                    playDelivery(input, output, *shop, *mutOrder);
                    status = "訂單 " + orderId + " 配送中，已經到「" + mutOrder->destination + "」！輸入 d 或 n 完成任務";
                } else {
                    status = "訂單 " + orderId + " 配送中！送達後輸入 d 或 n 完成任務";
                }
            } else {
                status = "訂單 " + orderId + " 已送達完成！外送費 " +
                         formatMoney(calculateDeliveryFee(*mutOrder)) + " 已入帳";
            }
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
    return changed;
}

} // namespace cpl::food
