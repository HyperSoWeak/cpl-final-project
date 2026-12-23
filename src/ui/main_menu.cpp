#include "ui/menu.hpp"

#include "app/application.hpp"
#include "domain/id.hpp"
#include "text.hpp"
#include "ui/detail.hpp"

#include <algorithm>
#include <istream>
#include <ostream>
#include <map>
#include <set>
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

std::string readLineTrimmed(std::istream& input, std::ostream& output,
                            const std::string& prompt) {
    output << prompt << std::flush;
    std::string line;
    if (!std::getline(input, line)) {
        return "";
    }
    return text::trim(text::stripCr(line));
}

} // namespace ui

namespace {

using namespace ui;

using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

std::string roleLabel(Role role) {
    switch (role) {
        case Role::Buyer:  return "買家";
        case Role::Seller: return "賣家";
        case Role::Driver: return "外送員";
    }
    return "未知";
}

// ============================================================================
// Main Hub View (Buyer <-> Seller live switch + Login/Register)
// ============================================================================

bool isDefaultDemoUser(const User& u) {
    return (u.role == Role::Buyer && u.userId == "U0001" && u.username == "buyer") ||
           (u.role == Role::Seller && u.userId == "U0002" && u.username == "seller") ||
           (u.role == Role::Driver && u.userId == "U0003" && u.username == "driver");
}

const User* findDefaultUserByRole(const std::vector<User>& users, Role role) {
    for (const auto& u : users) {
        if (u.role == role && isDefaultDemoUser(u)) {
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
                                const std::vector<std::string>& defaultShopIds,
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
    const bool hasCustomLogin = !isDefaultDemoUser(activeBuyer) ||
                                !isDefaultDemoUser(activeSeller) ||
                                !isDefaultDemoUser(activeDriver);

    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ 4] " + ansi::kReset +
                          ansi::kText + "帳號登入  " + ansi::kReset +
                          ansi::kMuted + "選擇已儲存帳號或切換角色登入" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ 5] " + ansi::kReset +
                          ansi::kText + "註冊新帳號" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kRed) + ansi::kBold + "[ 6] " + ansi::kReset +
                          ansi::kText + "登出帳號  " + ansi::kReset +
                          ansi::kMuted + "登出目前帳號，還原預設初始狀態" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    if (hasCustomLogin) {
        left.push_back(boxRow(std::string(ansi::kPrice) + ansi::kBold + "[ 7] " + ansi::kReset +
                              ansi::kBold + ansi::kText + "帳號總覽  " + ansi::kReset +
                              ansi::kPrice + "三端收支（買／賣／送）與歷史紀錄" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxRow(std::string(ansi::kSnowIce) + ansi::kBold + "[ *] " + ansi::kReset +
                          ansi::kText + "聖誕雪景  " + ansi::kReset +
                          ansi::kMuted + "切換飄雪／暴風雪／關閉" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ h] " + ansi::kReset +
                          ansi::kText + "使用教學  " + ansi::kReset +
                          ansi::kMuted + "30秒快速上手・完整三角色流程" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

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
    const std::set<std::string> defaultShopIdSet(defaultShopIds.begin(), defaultShopIds.end());
    std::vector<const Shop*> ownShops;
    std::size_t ownOpenCount = 0;
    std::vector<const Shop*> defaultShops;
    for (const auto& s : shops) {
        const bool isDef = !defaultShopIdSet.empty() && s.sellerId == "U0002" &&
                           defaultShopIdSet.contains(s.shopId);
        if (isDef) {
            defaultShops.push_back(&s);
        } else if (s.sellerId == activeSeller.userId) {
            ownShops.push_back(&s);
            if (s.isOpen) ++ownOpenCount;
        }
    }
    auto formatShopPreview = [](const std::vector<const Shop*>& list) -> std::string {
        if (list.empty()) return "尚未建立";
        if (list.size() == 1) return list[0]->name;
        return list[0]->name + " 等" + std::to_string(list.size()) + "家";
    };

    if (activeSeller.userId == "U0002" && !defaultShops.empty()) {
        right.push_back(boxRow(std::string(ansi::kMuted) + "管理店家      " + ansi::kReset +
                               ansi::kPrice + ansi::kBold + "自己 " + std::to_string(ownShops.size()) +
                               ansi::kMuted + " / 預設 " + std::to_string(defaultShops.size()) + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        const std::string preview = ownShops.empty()
                                        ? ("預設：" + formatShopPreview(defaultShops))
                                        : ("自己：" + formatShopPreview(ownShops));
        right.push_back(boxRow(std::string(ansi::kMuted) + "  ↳ " + preview + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    } else {
        right.push_back(boxRow(std::string(ansi::kMuted) + "我的分店      " + ansi::kReset +
                               ansi::kPrice + ansi::kBold + std::to_string(ownShops.size()) +
                               ansi::kMuted + " 間（營業 " + std::to_string(ownOpenCount) + "）" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "  ↳ " + formatShopPreview(ownShops) + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    }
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
                               ansi::kMuted + "聖誕限定自動下雪版" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string("  ") + ansi::kXmasGreen + "/" + o1 + "o" + ansi::kXmasGreen + "\\" + ansi::kReset + "    " +
                               ansi::kMuted + "自動飄雪・無需按鍵" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(" ") + ansi::kXmasGreen + "/" + o2 + "*" + ansi::kXmasGreen + "+" + o1 + "o" + ansi::kXmasGreen + "\\" + ansi::kReset + "   " +
                               ansi::kMuted + "輸入 * 切換飄雪／暴風雪" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string("  ") + ansi::kPrice + "|#|" + ansi::kReset + "    " +
                               ansi::kMuted + "三個角色共用即時訂單資料" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    // Align bottom border of left ROLES box with right LIVE box (preserving right's exact row positions).
    while (left.size() + 1 < right.size()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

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
          << keycap("6", "登出") << "\n"
          << " ";
    if (hasCustomLogin) {
        frame << keycap("7", "帳號總覽");
    }
    frame << keycap("h", "教學")
          << keycap("*", "雪景")
          << keycap("q", "離開") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

enum class IntReadOutcome {
    Success,
    Cancelled,
    Exhausted,
};

IntReadOutcome readIntInRange(std::istream& input, std::ostream& output,
                              const std::string& prompt, int minVal, int maxVal, int& outVal) {
    if (minVal > maxVal) {
        return IntReadOutcome::Exhausted;
    }
    constexpr int kMaxAttempts = 5;
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        output << prompt << std::flush;
        std::string line;
        if (!std::getline(input, line)) {
            return IntReadOutcome::Cancelled;
        }
        const std::string raw = trim(stripCr(line));
        const std::string lower = toLowerAscii(raw);
        if (raw.empty() || lower == "q" || lower == "cancel") {
            return IntReadOutcome::Cancelled;
        }
        int parsed = 0;
        if (parseInt(raw, parsed) && parsed >= minVal && parsed <= maxVal) {
            outVal = parsed;
            return IntReadOutcome::Success;
        }
        output << ansi::kRed << "✖ 請輸入 " << minVal << " 到 " << maxVal
                  << " 之間的整數（或輸入 q / Enter 取消）\n" << ansi::kReset;
    }
    return IntReadOutcome::Exhausted;
}

enum class LoginOutcome {
    Success,
    Cancelled,
    Failed,
};

LoginOutcome loginFlow(std::istream& input, std::ostream& output,
                       const std::vector<User>& users, User& outLoggedInUser) {
    std::ostringstream frame;
    frame << renderBanner("帳號登入", "Login");
    const int innerW = kTotalW - 2;
    frame << boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " ACCOUNTS " + ansi::kReset +
                    ansi::kGreen + " 已儲存帳號（可輸入編號或帳號名稱登入）" + ansi::kReset,
                    innerW, ansi::kBorderCart) << '\n';
    if (users.empty()) {
        frame << boxRow(std::string(ansi::kMuted) + "目前沒有已儲存的帳號，請先註冊新帳號。" + ansi::kReset,
                        innerW, ansi::kBorderCart) << '\n';
    } else {
        for (std::size_t i = 0; i < users.size(); ++i) {
            const User& u = users[i];
            const std::string tag = isDefaultDemoUser(u)
                                        ? (std::string(ansi::kMuted) + "[預設展示帳號]" + ansi::kReset)
                                        : (std::string(ansi::kPrice) + "[已儲存帳號]" + ansi::kReset);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << ansi::kText << padRight(u.username, 20) << ansi::kReset << " "
                << ansi::kMuted << padRight("（" + roleLabel(u.role) + "）", 12) << ansi::kReset << " "
                << tag;
            frame << boxRow(row.str(), innerW, ansi::kBorderCart) << '\n';
        }
    }
    frame << boxBottom(innerW, ansi::kBorderCart) << "\n\n";
    output << frame.str() << std::flush;

    const std::string accountInput = readLineTrimmed(
        input, output, std::string(ansi::kAccent) + "❯ 帳號名稱或編號（直接按 Enter 取消）: " + ansi::kReset);
    if (accountInput.empty() || toLowerAscii(accountInput) == "q") {
        return LoginOutcome::Cancelled;
    }

    std::string username = accountInput;
    int pickedIdx = 0;
    if (parseInt(accountInput, pickedIdx) && pickedIdx >= 1 &&
        pickedIdx <= static_cast<int>(users.size())) {
        // Prefer exact username match if someone registered a numeric username; otherwise use index.
        const bool exactMatch = std::ranges::any_of(users, [&](const User& u) {
            return u.username == accountInput;
        });
        if (!exactMatch) {
            username = users[static_cast<std::size_t>(pickedIdx - 1)].username;
        }
    }

    const std::string password = readLineTrimmed(
        input, output, std::string(ansi::kAccent) + "❯ 密碼（" + username + "）: " + ansi::kReset);
    for (const auto& u : users) {
        if (u.username == username && u.password == password) {
            outLoggedInUser = u;
            return LoginOutcome::Success;
        }
    }
    return LoginOutcome::Failed;
}

enum class RegisterOutcome {
    Success,
    Cancelled,
    Invalid,
};

RegisterOutcome registerFlow(std::istream& input, std::ostream& output,
                             std::vector<User>& users, User& outNewUser,
                             std::string& outError) {
    output << renderBanner("註冊帳號", "Register");
    const std::string username = readLineTrimmed(
        input, output, std::string(ansi::kAccent) + "❯ 新帳號（直接按 Enter 取消）: " + ansi::kReset);
    if (username.empty()) {
        return RegisterOutcome::Cancelled;
    }
    if (toLowerAscii(username) == "q") {
        outError = "註冊失敗：帳號名稱不可使用保留字「q」";
        return RegisterOutcome::Invalid;
    }
    for (const auto& u : users) {
        if (u.username == username) {
            outError = "註冊失敗：帳號「" + username + "」已被使用";
            return RegisterOutcome::Invalid;
        }
    }
    const std::string password = readLineTrimmed(
        input, output, std::string(ansi::kAccent) + "❯ 密碼（直接按 Enter 取消）: " + ansi::kReset);
    if (password.empty()) {
        return RegisterOutcome::Cancelled;
    }
    int roleChoice = 1;
    const IntReadOutcome roleRes = readIntInRange(
        input, output, "選擇角色 [1] 買家  [2] 賣家  [3] 外送員（q 或 Enter 取消）: ", 1, 3, roleChoice);
    if (roleRes == IntReadOutcome::Cancelled) {
        return RegisterOutcome::Cancelled;
    }
    if (roleRes == IntReadOutcome::Exhausted) {
        outError = "註冊未完成：角色選擇次數過多";
        return RegisterOutcome::Invalid;
    }
    Role role = Role::Buyer;
    if (roleChoice == 2) role = Role::Seller;
    if (roleChoice == 3) role = Role::Driver;

    std::vector<std::string> ids;
    ids.reserve(users.size());
    for (const auto& u : users) {
        ids.push_back(u.userId);
    }
    outNewUser = User{nextId("U", ids), username, password, role};
    users.push_back(outNewUser);
    return RegisterOutcome::Success;
}

} // namespace

bool runMainMenu(std::istream& input, std::ostream& output, std::ostream& errors,
                 ApplicationState& state, const std::function<bool(std::string&)>& saveChanges) {
    auto& [users, shops, products, orders, deliveries, buyerPreferences, defaultShopIds] = state;
    User defaultBuyer{"U0001", "buyer", "1234", Role::Buyer};
    User defaultSeller{"U0002", "seller", "1234", Role::Seller};
    User defaultDriver{"U0003", "driver", "1234", Role::Driver};

    if (const User* u = findDefaultUserByRole(users, Role::Buyer)) defaultBuyer = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Seller)) defaultSeller = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Driver)) defaultDriver = *u;

    User activeBuyer = defaultBuyer;
    User activeSeller = defaultSeller;
    User activeDriver = defaultDriver;

    const auto openBuyerMenu = [&] {
        auto& prefs = buyerPreferences[activeBuyer.userId];
        prefs.buyerId = activeBuyer.userId;
        return runBuyerMenu(input, output, activeBuyer, prefs, shops, products, orders, deliveries);
    };
    const auto hasAnyCustomLogin = [&] {
        return !isDefaultDemoUser(activeBuyer) ||
               !isDefaultDemoUser(activeSeller) ||
               !isDefaultDemoUser(activeDriver);
    };
    const auto applyLoggedInUser = [&](const User& u) {
        if (isDefaultDemoUser(u)) {
            if (u.role == Role::Buyer) activeBuyer = u;
            else if (u.role == Role::Seller) activeSeller = u;
            else activeDriver = u;
            return;
        }
        activeBuyer = u;
        activeSeller = u;
        activeDriver = u;
    };

    std::size_t savedCustomAccounts = 0;
    for (const auto& u : users) {
        if (!isDefaultDemoUser(u)) {
            ++savedCustomAccounts;
        }
    }
    std::string status = savedCustomAccounts > 0
                             ? ("❄ 預設初始畫面｜按 4 可選擇已儲存帳號登入（共 " +
                                std::to_string(savedCustomAccounts) + " 個自訂帳號）、6 登出、h 看教學")
                             : "❄ 第一次使用？輸入 h 看完整教學！快速體驗：1 買家下單 → 2 賣家接單 → 3 外送員送達";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << buildMainMenuScreen(activeBuyer, activeSeller, activeDriver, shops, products, orders,
                                          defaultShopIds, status, statusKind)
                   << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(output, kTotalW, true);
            if (!std::getline(input, line)) {
                break;
            }
        }
        const std::string cmd = toLowerAscii(trim(stripCr(line)));
        if (cmd.empty()) {
            continue;
        }

        bool checkpoint = false;
        statusKind = StatusKind::Info;
        if (cmd == "q" || cmd == "quit") {
            output << ansi::kSnowIce << "❄ 感謝使用 NTU Food Delivery，祝你聖誕快樂 Merry Christmas! ❄\n" << ansi::kReset;
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(input, output, TutorialPage::Overview);
            status = "已完成使用教學！按 1 買家點餐、2 賣家後台、3 外送員開始體驗";
            statusKind = StatusKind::Ok;
        } else if (cmd == "*" || cmd == "snow") {
            const SnowMode mode = currentSnowMode();
            SnowMode next = SnowMode::Gentle;
            if (mode == SnowMode::Gentle) {
                next = SnowMode::Blizzard;
            } else if (mode == SnowMode::Blizzard) {
                next = SnowMode::Off;
            } else {
                next = SnowMode::Gentle;
            }
            setSnowMode(next);
            status = std::string("聖誕雪景已切換為「") + snowModeLabel(next) + "」";
            statusKind = StatusKind::Ok;
        } else if (cmd == "1") {
            checkpoint = openBuyerMenu();
            status = "已從買家端返回主選單";
        } else if (cmd == "2") {
            checkpoint = runSellerMenu(input, output, activeSeller, shops, products, orders, deliveries, defaultShopIds);
            status = "已從賣家端返回主選單";
        } else if (cmd == "3") {
            checkpoint = runDriverMenu(input, output, activeDriver, shops, orders, deliveries);
            status = "已返回主選單";
        } else if (cmd == "4") {
            User loggedIn;
            const LoginOutcome outcome = loginFlow(input, output, users, loggedIn);
            if (outcome == LoginOutcome::Cancelled) {
                status = "已取消登入，維持目前帳號狀態";
                statusKind = StatusKind::Info;
            } else if (outcome == LoginOutcome::Failed) {
                status = "帳號或密碼錯誤，請再試一次（預設帳號：buyer / seller / driver，密碼：1234）";
                statusKind = StatusKind::Error;
            } else {
                applyLoggedInUser(loggedIn);
                if (loggedIn.role == Role::Buyer) {
                    checkpoint = openBuyerMenu();
                } else if (loggedIn.role == Role::Seller) {
                    checkpoint = runSellerMenu(input, output, activeSeller, shops, products, orders, deliveries, defaultShopIds);
                } else {
                    checkpoint = runDriverMenu(input, output, activeDriver, shops, orders, deliveries);
                }
                status = "已登入 " + loggedIn.username + "（" + roleLabel(loggedIn.role) + "）" +
                         (!isDefaultDemoUser(loggedIn) ? "｜按 7 可查看帳號三端收支與歷史紀錄" : "");
                statusKind = StatusKind::Ok;
            }
        } else if (cmd == "5") {
            User created;
            std::string regError;
            const RegisterOutcome regOutcome = registerFlow(input, output, users, created, regError);
            if (regOutcome == RegisterOutcome::Cancelled) {
                status = "已取消註冊，維持目前帳號狀態";
                statusKind = StatusKind::Info;
            } else if (regOutcome == RegisterOutcome::Invalid) {
                status = regError;
                statusKind = StatusKind::Error;
            } else {
                applyLoggedInUser(created);
                status = "已註冊並登入 " + created.username + "（" + roleLabel(created.role) + "）" +
                         (!isDefaultDemoUser(created) ? "｜按 7 可查看帳號三端收支與歷史紀錄" : "");
                statusKind = StatusKind::Ok;
                checkpoint = true;
            }
        } else if (cmd == "6" || cmd == "logout") {
            std::vector<std::string> loggedOutNames;
            auto recordLogout = [&](const User& cur, const User& def) {
                if (cur.userId != def.userId &&
                    std::find(loggedOutNames.begin(), loggedOutNames.end(), cur.username) == loggedOutNames.end()) {
                    loggedOutNames.push_back(cur.username);
                }
            };
            recordLogout(activeBuyer, defaultBuyer);
            recordLogout(activeSeller, defaultSeller);
            recordLogout(activeDriver, defaultDriver);
            activeBuyer = defaultBuyer;
            activeSeller = defaultSeller;
            activeDriver = defaultDriver;
            if (loggedOutNames.empty()) {
                status = "目前已是預設初始狀態（" + defaultBuyer.username + " / " +
                         defaultSeller.username + " / " + defaultDriver.username + "），尚無其他已登入帳號";
                statusKind = StatusKind::Info;
            } else {
                std::string joined;
                for (std::size_t i = 0; i < loggedOutNames.size(); ++i) {
                    if (i > 0) joined += "、";
                    joined += loggedOutNames[i];
                }
                status = "已登出 " + joined + "，已還原為預設初始帳號";
                statusKind = StatusKind::Ok;
            }
        } else if (cmd == "7" || cmd == "account" || cmd == "profile") {
            if (!hasAnyCustomLogin()) {
                status = "請先使用非預設帳號登入（按 4 登入或 5 註冊）後，即可查看個人帳號三端收支與歷史紀錄";
                statusKind = StatusKind::Info;
            } else {
                runAccountOverviewMenu(input, output, activeBuyer, activeSeller, activeDriver,
                                       shops, orders, deliveries, defaultShopIds);
                status = "已從帳號總覽返回主選單";
            }
        } else {
            status = std::string("未知選項：「") + cmd + "」，請輸入 " +
                     (hasAnyCustomLogin() ? "1-7" : "1-6") + "、h（教學）、*（雪景）或 q（離開）";
            statusKind = StatusKind::Error;
        }
        std::string error;
        if (checkpoint && !saveChanges(error)) {
            errors << "儲存資料失敗：" << error << '\n';
            return false;
        }
        if (checkpoint) {
            status += "（資料已自動儲存）";
        }
    }
    return true;
}

} // namespace cpl::food
