#include "ui/menu.hpp"

#include "domain/buyer.hpp"
#include "domain/driver.hpp"
#include "domain/seller.hpp"
#include "text.hpp"
#include "ui/detail.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace cpl::food {

namespace {

using namespace ui;
using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

int clampMoney(long long amount) {
    constexpr long long kMaxInt = static_cast<long long>(std::numeric_limits<int>::max());
    constexpr long long kMinInt = static_cast<long long>(std::numeric_limits<int>::min()) + 1LL;
    return static_cast<int>(std::clamp(amount, kMinInt, kMaxInt));
}

std::string formatSignedMoney(long long amount) {
    if (amount > 0) {
        return "+" + formatMoney(clampMoney(amount));
    }
    if (amount < 0) {
        return formatMoney(clampMoney(amount)); // formatMoney produces "-$..."
    }
    return "$0";
}

bool isDefaultDemoAccount(const User& u) {
    return (u.role == Role::Buyer && u.userId == "U0001" && u.username == "buyer") ||
           (u.role == Role::Seller && u.userId == "U0002" && u.username == "seller") ||
           (u.role == Role::Driver && u.userId == "U0003" && u.username == "driver");
}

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

enum class HistoryTab {
    All,
    Buyer,
    Seller,
    Driver,
};

const char* historyTabLabel(HistoryTab tab) {
    switch (tab) {
        case HistoryTab::All:    return "全部紀錄";
        case HistoryTab::Buyer:  return "購買紀錄";
        case HistoryTab::Seller: return "賣家接單紀錄";
        case HistoryTab::Driver: return "外送紀錄";
    }
    return "全部紀錄";
}

struct HistoryRecord {
    HistoryTab kind = HistoryTab::Buyer;
    std::string orderId;
    std::string shopName;
    std::string shopAddress;
    std::string statusText;
    const char* statusColor = ansi::kMuted;
    long long signedAmount = 0; // negative for buyer expense, positive for seller/driver income
    std::string createdAt;
    std::string itemsSummary;
    std::string extraInfo;
    std::size_t sourceOrderIndex = 0;
};

struct ThreeSideSummary {
    bool buyerCustom = false;
    bool sellerCustom = false;
    bool driverCustom = false;

    std::string buyerName;
    std::string sellerName;
    std::string driverName;

    // Buyer (expense)
    BuyerOrderStats buyerStats{};
    long long buyerCompletedSpend = 0;

    // Seller (income)
    std::size_t sellerShopCount = 0;
    int sellerTotalOrders = 0;
    int sellerActiveOrders = 0;
    int sellerCompletedOrders = 0;
    int sellerCancelledOrders = 0;
    long long sellerActiveRevenue = 0;
    long long sellerCompletedRevenue = 0;

    // Driver (income)
    DriverEarningsStats driverStats{};

    // Combined totals
    long long totalCompletedIncome = 0;
    long long totalActiveIncome = 0;
    long long totalActiveExpense = 0;
    long long totalCompletedExpense = 0;
    long long netActiveCashFlow = 0;
    long long netCompletedCashFlow = 0;

    std::vector<HistoryRecord> allRecords;
};

ThreeSideSummary buildThreeSideSummary(const User& activeBuyer,
                                       const User& activeSeller,
                                       const User& activeDriver,
                                       const std::vector<Shop>& shops,
                                       const std::vector<Order>& orders,
                                       const std::vector<Delivery>& deliveries,
                                       const std::vector<std::string>& defaultShopIds) {
    ThreeSideSummary s;
    s.buyerCustom = !isDefaultDemoAccount(activeBuyer);
    s.sellerCustom = !isDefaultDemoAccount(activeSeller);
    s.driverCustom = !isDefaultDemoAccount(activeDriver);
    s.buyerName = activeBuyer.username;
    s.sellerName = activeSeller.username;
    s.driverName = activeDriver.username;

    std::map<std::string, const Shop*> shopById;
    for (const auto& shop : shops) {
        shopById[shop.shopId] = &shop;
    }

    const std::set<std::string> defaultShopIdSet(defaultShopIds.begin(), defaultShopIds.end());
    std::set<std::string> sellerShopIds;
    if (s.sellerCustom) {
        for (const auto& shop : shops) {
            const bool isSeedDefault = (!defaultShopIdSet.empty() && shop.sellerId == "U0002" &&
                                        defaultShopIdSet.contains(shop.shopId));
            if (shop.sellerId == activeSeller.userId && !isSeedDefault) {
                sellerShopIds.insert(shop.shopId);
            }
        }
    }
    s.sellerShopCount = sellerShopIds.size();

    // 1. Buyer stats (expense)
    if (s.buyerCustom) {
        s.buyerStats = summarizeBuyerOrders(orders, activeBuyer.userId);
        for (std::size_t i = 0; i < orders.size(); ++i) {
            const Order& o = orders[i];
            if (o.buyerId != activeBuyer.userId) {
                continue;
            }
            if (o.status == OrderStatus::Completed) {
                s.buyerCompletedSpend += static_cast<long long>(o.totalPrice);
            }
            const auto sit = shopById.find(o.shopId);
            const std::string shopName = (sit != shopById.end()) ? sit->second->name : o.shopId;
            const std::string shopAddr = (sit != shopById.end()) ? sit->second->address : "";
            const long long amt = (o.status == OrderStatus::Cancelled)
                                      ? 0LL
                                      : -static_cast<long long>(o.totalPrice);
            s.allRecords.push_back(HistoryRecord{
                HistoryTab::Buyer,
                o.orderId,
                shopName,
                shopAddr,
                orderStatusLabel(o.status),
                orderStatusColor(o.status),
                amt,
                o.createdAt,
                summarizeOrderItems(o),
                "買家消費（" + orderStatusLabelLong(o.status) + "）",
                i
            });
        }
    }

    // 2. Seller stats (income)
    if (s.sellerCustom) {
        for (const auto& sid : sellerShopIds) {
            const SellerRevenueStats st = calculateShopRevenueStats(orders, sid);
            s.sellerTotalOrders += st.totalOrders;
            s.sellerCompletedOrders += st.completedOrders;
            s.sellerCancelledOrders += st.cancelledOrders;
            s.sellerActiveRevenue += st.activeRevenue;
            s.sellerCompletedRevenue += st.completedRevenue;
        }
        s.sellerActiveOrders = std::max(0, s.sellerTotalOrders - s.sellerCompletedOrders - s.sellerCancelledOrders);

        for (std::size_t i = 0; i < orders.size(); ++i) {
            const Order& o = orders[i];
            if (!sellerShopIds.contains(o.shopId)) {
                continue;
            }
            const auto sit = shopById.find(o.shopId);
            const std::string shopName = (sit != shopById.end()) ? sit->second->name : o.shopId;
            const std::string shopAddr = (sit != shopById.end()) ? sit->second->address : "";
            const long long amt = (o.status == OrderStatus::Cancelled)
                                      ? 0LL
                                      : static_cast<long long>(o.totalPrice);
            s.allRecords.push_back(HistoryRecord{
                HistoryTab::Seller,
                o.orderId,
                shopName,
                shopAddr,
                orderStatusLabel(o.status),
                orderStatusColor(o.status),
                amt,
                o.createdAt,
                summarizeOrderItems(o),
                "賣家接單｜買家 " + o.buyerId + "（" + orderStatusLabelLong(o.status) + "）",
                i
            });
        }
    }

    // 3. Driver stats (income)
    if (s.driverCustom) {
        s.driverStats = calculateDriverEarnings(orders, deliveries, activeDriver.userId);
        std::map<std::string, std::size_t> orderIndexById;
        for (std::size_t i = 0; i < orders.size(); ++i) {
            orderIndexById[orders[i].orderId] = i;
        }
        for (const auto& d : deliveries) {
            if (d.driverId != activeDriver.userId) {
                continue;
            }
            const auto oit = orderIndexById.find(d.orderId);
            if (oit == orderIndexById.end()) {
                continue;
            }
            const std::size_t orderIdx = oit->second;
            const Order& o = orders[orderIdx];
            const auto sit = shopById.find(o.shopId);
            const std::string shopName = (sit != shopById.end()) ? sit->second->name : o.shopId;
            const std::string shopAddr = (sit != shopById.end()) ? sit->second->address : "";
            const int fee = calculateDeliveryFee(o);
            const long long amt = (d.deliveryStatus == DeliveryStatus::Cancelled)
                                      ? 0LL
                                      : static_cast<long long>(fee);
            const char* col = (d.deliveryStatus == DeliveryStatus::Delivered)
                                  ? ansi::kGreen
                                  : (d.deliveryStatus == DeliveryStatus::Cancelled ? ansi::kRed : ansi::kAccent);
            s.allRecords.push_back(HistoryRecord{
                HistoryTab::Driver,
                o.orderId,
                shopName,
                shopAddr,
                deliveryStatusLabel(d.deliveryStatus),
                col,
                amt,
                o.createdAt,
                summarizeOrderItems(o),
                "外送任務 " + d.deliveryId + "｜配送狀態：" + deliveryStatusLabel(d.deliveryStatus),
                orderIdx
            });
        }
    }

    // Sort all history newest-first by source order index (tie-break: Driver -> Seller -> Buyer).
    std::stable_sort(s.allRecords.begin(), s.allRecords.end(),
                     [](const HistoryRecord& a, const HistoryRecord& b) {
                         if (a.sourceOrderIndex != b.sourceOrderIndex) {
                             return a.sourceOrderIndex > b.sourceOrderIndex;
                         }
                         return static_cast<int>(a.kind) > static_cast<int>(b.kind);
                     });

    s.totalCompletedIncome = s.sellerCompletedRevenue + s.driverStats.totalEarnings;
    s.totalActiveIncome = s.sellerActiveRevenue + s.driverStats.totalEarnings + s.driverStats.estimatedActive;
    s.totalActiveExpense = s.buyerStats.totalSpend;
    s.totalCompletedExpense = s.buyerCompletedSpend;
    s.netActiveCashFlow = s.totalActiveIncome - s.totalActiveExpense;
    s.netCompletedCashFlow = s.totalCompletedIncome - s.totalCompletedExpense;

    return s;
}

std::string buildHeaderMeta(const ThreeSideSummary& s) {
    std::vector<std::string> names;
    auto pushUnique = [&](bool custom, const std::string& name) {
        if (!custom) return;
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    };
    pushUnique(s.buyerCustom, s.buyerName);
    pushUnique(s.sellerCustom, s.sellerName);
    pushUnique(s.driverCustom, s.driverName);
    if (names.empty()) {
        return "帳號總覽";
    }
    std::string joined;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) joined += " / ";
        joined += names[i];
    }
    return "帳號: " + joined;
}

std::string buildOverviewScreen(const ThreeSideSummary& s,
                                const std::string& status,
                                StatusKind statusKind) {
    std::ostringstream frame;
    frame << renderBanner("個人帳號總覽  •  三端收支", buildHeaderMeta(s));

    const int innerW = kTotalW - 2;
    frame << boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " ACCOUNT " + ansi::kReset +
                    ansi::kGreen + " 買家／賣家／外送 三端收入與支出總覽" + ansi::kReset,
                    innerW, ansi::kBorderCart) << '\n';
    frame << boxRow(std::string(ansi::kMuted) +
                    padRight("端別", 14) + padRight("帳號", 14) + padRight("紀錄統計", 26) +
                    padLeft("已完成金額", 16) + padLeft("有效/含進行中", 18) + ansi::kReset,
                    innerW, ansi::kBorderCart) << '\n';
    frame << boxDivider(innerW, ansi::kBorderCart) << '\n';

    // Buyer row
    {
        const std::string statsStr = s.buyerCustom
                                         ? ("共 " + std::to_string(s.buyerStats.totalOrders) + " 單 (完" +
                                            std::to_string(s.buyerStats.completedOrders) + "/進" +
                                            std::to_string(s.buyerStats.activeOrders) + ")")
                                         : "未登入自訂帳號";
        const std::string doneVal = s.buyerCustom ? formatSignedMoney(-s.buyerCompletedSpend) : "-";
        const std::string actVal = s.buyerCustom ? formatSignedMoney(-s.buyerStats.totalSpend) : "-";
        std::ostringstream row;
        row << ansi::kAccent << ansi::kBold << padRight("買家端(支出)", 14) << ansi::kReset
            << (s.buyerCustom ? ansi::kText : ansi::kMuted) << padRight(s.buyerCustom ? s.buyerName : "-", 14) << ansi::kReset
            << ansi::kMuted << padRight(statsStr, 26) << ansi::kReset
            << (s.buyerCompletedSpend > 0 ? ansi::kRed : ansi::kMuted) << padLeft(doneVal, 16) << ansi::kReset
            << (s.buyerStats.totalSpend > 0 ? ansi::kRed : ansi::kMuted) << ansi::kBold << padLeft(actVal, 18) << ansi::kReset;
        frame << boxRow(row.str(), innerW, ansi::kBorderCart) << '\n';
    }

    // Seller row
    {
        const std::string statsStr = s.sellerCustom
                                         ? (std::to_string(s.sellerShopCount) + " 店｜" +
                                            std::to_string(s.sellerTotalOrders) + " 單 (完" +
                                            std::to_string(s.sellerCompletedOrders) + "/進" +
                                            std::to_string(s.sellerActiveOrders) + ")")
                                         : "未登入自訂帳號";
        const std::string doneVal = s.sellerCustom ? formatSignedMoney(s.sellerCompletedRevenue) : "-";
        const std::string actVal = s.sellerCustom ? formatSignedMoney(s.sellerActiveRevenue) : "-";
        std::ostringstream row;
        row << ansi::kPrice << ansi::kBold << padRight("賣家端(收入)", 14) << ansi::kReset
            << (s.sellerCustom ? ansi::kText : ansi::kMuted) << padRight(s.sellerCustom ? s.sellerName : "-", 14) << ansi::kReset
            << ansi::kMuted << padRight(statsStr, 26) << ansi::kReset
            << (s.sellerCompletedRevenue > 0 ? ansi::kGreen : ansi::kMuted) << padLeft(doneVal, 16) << ansi::kReset
            << (s.sellerActiveRevenue > 0 ? ansi::kGreen : ansi::kMuted) << ansi::kBold << padLeft(actVal, 18) << ansi::kReset;
        frame << boxRow(row.str(), innerW, ansi::kBorderCart) << '\n';
    }

    // Driver row
    {
        const long long driverActiveTotal = s.driverStats.totalEarnings + s.driverStats.estimatedActive;
        const std::string statsStr = s.driverCustom
                                         ? ("共 " + std::to_string(s.driverStats.totalAssigned) + " 單 (達" +
                                            std::to_string(s.driverStats.deliveredCount) + "/進" +
                                            std::to_string(s.driverStats.activeCount) + ")")
                                         : "未登入自訂帳號";
        const std::string doneVal = s.driverCustom ? formatSignedMoney(s.driverStats.totalEarnings) : "-";
        const std::string actVal = s.driverCustom ? formatSignedMoney(driverActiveTotal) : "-";
        std::ostringstream row;
        row << ansi::kSnowIce << ansi::kBold << padRight("外送端(收入)", 14) << ansi::kReset
            << (s.driverCustom ? ansi::kText : ansi::kMuted) << padRight(s.driverCustom ? s.driverName : "-", 14) << ansi::kReset
            << ansi::kMuted << padRight(statsStr, 26) << ansi::kReset
            << (s.driverStats.totalEarnings > 0 ? ansi::kGreen : ansi::kMuted) << padLeft(doneVal, 16) << ansi::kReset
            << (driverActiveTotal > 0 ? ansi::kGreen : ansi::kMuted) << ansi::kBold << padLeft(actVal, 18) << ansi::kReset;
        frame << boxRow(row.str(), innerW, ansi::kBorderCart) << '\n';
    }

    frame << boxDivider(innerW, ansi::kBorderCart) << '\n';

    // Totals & Net Cash Flow
    {
        std::ostringstream r1;
        r1 << ansi::kText << padRight("三端總收入（賣家營收 + 外送費）", 54) << ansi::kReset
           << ansi::kGreen << padLeft(formatSignedMoney(s.totalCompletedIncome), 16) << ansi::kReset
           << ansi::kGreen << ansi::kBold << padLeft(formatSignedMoney(s.totalActiveIncome), 18) << ansi::kReset;
        frame << boxRow(r1.str(), innerW, ansi::kBorderCart) << '\n';

        std::ostringstream r2;
        r2 << ansi::kText << padRight("買家端總支出（餐點消費）", 54) << ansi::kReset
           << ansi::kRed << padLeft(formatSignedMoney(-s.totalCompletedExpense), 16) << ansi::kReset
           << ansi::kRed << ansi::kBold << padLeft(formatSignedMoney(-s.totalActiveExpense), 18) << ansi::kReset;
        frame << boxRow(r2.str(), innerW, ansi::kBorderCart) << '\n';

        const char* netDoneColor = (s.netCompletedCashFlow >= 0) ? ansi::kGreen : ansi::kRed;
        const char* netActColor = (s.netActiveCashFlow >= 0) ? ansi::kGreen : ansi::kRed;
        std::ostringstream r3;
        r3 << ansi::kBold << ansi::kPrice << padRight("淨收支結餘（總收入 − 總支出）", 54) << ansi::kReset
           << netDoneColor << ansi::kBold << padLeft(formatSignedMoney(s.netCompletedCashFlow), 16) << ansi::kReset
           << netActColor << ansi::kBold << padLeft(formatSignedMoney(s.netActiveCashFlow), 18) << ansi::kReset;
        frame << boxRow(r3.str(), innerW, ansi::kBorderCart) << '\n';
    }

    frame << boxBottom(innerW, ansi::kBorderCart) << "\n\n";
    frame << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("h/1", "全部紀錄(" + std::to_string(s.allRecords.size()) + ")")
          << keycap("2", "購買紀錄")
          << keycap("3", "賣家接單紀錄")
          << keycap("4", "外送紀錄")
          << keycap("q/Enter", "返回主選單") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

std::vector<const HistoryRecord*> filterHistory(const ThreeSideSummary& s, HistoryTab tab) {
    std::vector<const HistoryRecord*> out;
    for (const auto& rec : s.allRecords) {
        if (tab == HistoryTab::All || rec.kind == tab) {
            out.push_back(&rec);
        }
    }
    return out;
}

std::string buildHistoryScreen(const ThreeSideSummary& s,
                               HistoryTab tab,
                               const std::vector<const HistoryRecord*>& shown,
                               const std::string& status,
                               StatusKind statusKind) {
    std::ostringstream frame;
    frame << renderBanner(std::string("歷史紀錄  •  ") + historyTabLabel(tab), buildHeaderMeta(s));

    const int innerW = kTotalW - 2;
    const std::string tabBadge = std::string(ansi::kBadgeBlue) + ansi::kBold + " HISTORY " + ansi::kReset +
                                 " " + ansi::kAccent + historyTabLabel(tab) +
                                 ansi::kMuted + " (" + std::to_string(shown.size()) + " 筆)" + ansi::kReset;
    frame << boxTop(tabBadge, innerW, ansi::kBorderAccent) << '\n';
    frame << boxRow(std::string(ansi::kMuted) +
                    padRight("編號", 5) + padRight("類別", 6) + padRight("單號", 7) +
                    padRight("狀態", 10) + padRight("店家名稱", 31) + padRight("時間", 18) +
                    padLeft("收支", 12) + ansi::kReset,
                    innerW, ansi::kBorderAccent) << '\n';
    frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';

    if (shown.empty()) {
        frame << boxRow("", innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow(std::string(ansi::kMuted) + "                        目前尚無「" +
                        historyTabLabel(tab) + "」" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow("", innerW, ansi::kBorderAccent) << '\n';
    } else {
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const HistoryRecord& r = *shown[i];
            const char* kindColor = ansi::kAccent;
            const char* kindTag = "購買";
            if (r.kind == HistoryTab::Seller) {
                kindColor = ansi::kPrice;
                kindTag = "接單";
            } else if (r.kind == HistoryTab::Driver) {
                kindColor = ansi::kSnowIce;
                kindTag = "外送";
            }
            const char* amtColor = (r.signedAmount > 0)
                                       ? ansi::kGreen
                                       : (r.signedAmount < 0 ? ansi::kRed : ansi::kMuted);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << padRight(formatIndexBracket(static_cast<int>(i + 1)), 5) << ansi::kReset
                << kindColor << padRight(kindTag, 6) << ansi::kReset
                << ansi::kText << padRight(r.orderId, 7) << ansi::kReset
                << r.statusColor << padRight("[" + r.statusText + "]", 10) << ansi::kReset
                << ansi::kText << padRight(r.shopName, 31) << ansi::kReset
                << ansi::kMuted << padRight(r.createdAt.empty() ? "-" : r.createdAt, 18) << ansi::kReset
                << amtColor << ansi::kBold << padLeft(formatSignedMoney(r.signedAmount), 12) << ansi::kReset;
            frame << boxRow(row.str(), innerW, ansi::kBorderAccent) << '\n';
        }
    }

    frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
    frame << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("1", "全部")
          << keycap("2", "購買")
          << keycap("3", "接單")
          << keycap("4", "外送")
          << keycap("i 1", "看明細")
          << keycap("b", "回總覽")
          << keycap("q", "回主選單") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

} // namespace

void runAccountOverviewMenu(std::istream& input, std::ostream& output,
                            const User& activeBuyer,
                            const User& activeSeller,
                            const User& activeDriver,
                            const std::vector<Shop>& shops,
                            const std::vector<Order>& orders,
                            const std::vector<Delivery>& deliveries,
                            const std::vector<std::string>& defaultShopIds) {
    const ThreeSideSummary summary = buildThreeSideSummary(
        activeBuyer, activeSeller, activeDriver, shops, orders, deliveries, defaultShopIds);

    bool inHistory = false;
    HistoryTab tab = HistoryTab::All;
    std::string status = "輸入 h 或 1-4 查看購買／賣家接單／外送歷史紀錄，按 Enter 或 q 返回主選單。";
    StatusKind statusKind = StatusKind::Info;

    while (true) {
        const auto shown = filterHistory(summary, tab);
        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << (inHistory ? buildHistoryScreen(summary, tab, shown, status, statusKind)
                                 : buildOverviewScreen(summary, status, statusKind))
                   << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(output, kTotalW, false);
            if (!std::getline(input, line)) {
                return;
            }
        }
        line = trim(stripCr(line));

        if (!inHistory) {
            const std::string cmd = toLowerAscii(line);
            if (cmd.empty() || cmd == "q" || cmd == "quit" || cmd == "b") {
                return;
            }
            if (cmd == "h" || cmd == "history" || cmd == "1") {
                inHistory = true;
                tab = HistoryTab::All;
                status = "已進入歷史紀錄（1 全部｜2 購買｜3 賣家接單｜4 外送｜i <編號> 看明細）";
                statusKind = StatusKind::Info;
            } else if (cmd == "2") {
                inHistory = true;
                tab = HistoryTab::Buyer;
                status = "目前篩選：買家購買紀錄（輸入 i <編號> 可查看餐點明細）";
                statusKind = StatusKind::Info;
            } else if (cmd == "3") {
                inHistory = true;
                tab = HistoryTab::Seller;
                status = "目前篩選：賣家接單紀錄（輸入 i <編號> 可查看訂單明細）";
                statusKind = StatusKind::Info;
            } else if (cmd == "4") {
                inHistory = true;
                tab = HistoryTab::Driver;
                status = "目前篩選：外送配送紀錄（輸入 i <編號> 可查看配送明細）";
                statusKind = StatusKind::Info;
            } else {
                status = "未知選項：「" + cmd + "」，請輸入 h / 1-4 查看歷史紀錄，或 Enter / q 返回主選單。";
                statusKind = StatusKind::Error;
            }
            continue;
        }

        if (line.empty()) {
            continue;
        }
        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;
        cmd = toLowerAscii(cmd);

        if (cmd == "q" || cmd == "quit") {
            return;
        } else if (cmd == "b" || cmd == "back") {
            inHistory = false;
            status = "已返回三端收支總覽（按 h / 1-4 可再次查看歷史紀錄）";
            statusKind = StatusKind::Info;
        } else if (cmd == "1") {
            tab = HistoryTab::All;
            status = "歷史紀錄已切換為「全部紀錄」";
            statusKind = StatusKind::Info;
        } else if (cmd == "2") {
            tab = HistoryTab::Buyer;
            status = "歷史紀錄已切換為「購買紀錄」";
            statusKind = StatusKind::Info;
        } else if (cmd == "3") {
            tab = HistoryTab::Seller;
            status = "歷史紀錄已切換為「賣家接單紀錄」";
            statusKind = StatusKind::Info;
        } else if (cmd == "4") {
            tab = HistoryTab::Driver;
            status = "歷史紀錄已切換為「外送紀錄」";
            statusKind = StatusKind::Info;
        } else if (cmd == "i" || cmd == "info") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shown.size())) {
                status = shown.empty()
                             ? "目前沒有紀錄可查看明細"
                             : ("格式錯誤，請輸入 i <1-" + std::to_string(shown.size()) + ">");
                statusKind = StatusKind::Error;
                continue;
            }
            const HistoryRecord& r = *shown[static_cast<std::size_t>(idx - 1)];
            status = r.orderId + "｜" + r.extraInfo +
                     "｜收支：" + formatSignedMoney(r.signedAmount) +
                     "\n店家：" + r.shopName +
                     (r.shopAddress.empty() ? "" : ("（" + r.shopAddress + "）")) +
                     "\n時間：" + (r.createdAt.empty() ? "-" : r.createdAt) +
                     "｜餐點：" + (r.itemsSummary.empty() ? "（無明細）" : r.itemsSummary);
            statusKind = StatusKind::Info;
        } else {
            status = "未知指令：「" + cmd + "」，請輸入 1-4 切換分類、i <編號> 看明細、b 回總覽或 q 回主選單。";
            statusKind = StatusKind::Error;
        }
    }
}

} // namespace cpl::food
