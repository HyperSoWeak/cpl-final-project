#include "ui/menu.hpp"

#include "app/application.hpp"
#include "domain/id.hpp"
#include "text.hpp"
#include "ui/detail.hpp"

#include <algorithm>
#include <istream>
#include <ostream>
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
    std::vector<const Shop*> sellerOwned;
    std::size_t sellerOpenCount = 0;
    for (const auto& s : shops) {
        if (s.sellerId == activeSeller.userId) {
            sellerOwned.push_back(&s);
            if (s.isOpen) ++sellerOpenCount;
        }
    }
    std::string sellerPreview;
    if (sellerOwned.empty()) {
        sellerPreview = "尚未建立";
    } else if (sellerOwned.size() == 1) {
        sellerPreview = sellerOwned[0]->name;
    } else {
        sellerPreview = sellerOwned[0]->name + " 等" + std::to_string(sellerOwned.size()) + "家";
    }

    right.push_back(boxRow(std::string(ansi::kMuted) + "我的分店      " + ansi::kReset +
                           ansi::kPrice + ansi::kBold + std::to_string(sellerOwned.size()) +
                           ansi::kMuted + " 間（營業 " + std::to_string(sellerOpenCount) + "）" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "  ↳ " + sellerPreview + ansi::kReset,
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

bool readIntInRange(std::istream& input, std::ostream& output,
                    const std::string& prompt, int minVal, int maxVal, int& outVal) {
    if (minVal > maxVal) {
        return false;
    }
    constexpr int kMaxAttempts = 5;
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        output << prompt << std::flush;
        std::string line;
        if (!std::getline(input, line)) {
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
        output << ansi::kRed << "✖ 請輸入 " << minVal << " 到 " << maxVal
                  << " 之間的整數（或輸入 q 取消）\n" << ansi::kReset;
    }
    return false;
}

bool loginFlow(std::istream& input, std::ostream& output,
               const std::vector<User>& users, User& outLoggedInUser) {
    output << renderBanner("帳號登入", "Login");
    const std::string username = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 帳號: " + ansi::kReset);
    const std::string password = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 密碼: " + ansi::kReset);
    for (const auto& u : users) {
        if (u.username == username && u.password == password) {
            outLoggedInUser = u;
            return true;
        }
    }
    return false;
}

bool registerFlow(std::istream& input, std::ostream& output,
                  std::vector<User>& users, User& outNewUser) {
    output << renderBanner("註冊帳號", "Register");
    const std::string username = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 新帳號: " + ansi::kReset);
    if (username.empty()) {
        return false;
    }
    for (const auto& u : users) {
        if (u.username == username) {
            return false;
        }
    }
    const std::string password = readLineTrimmed(input, output, std::string(ansi::kAccent) + "❯ 密碼: " + ansi::kReset);
    if (password.empty()) {
        return false;
    }
    int roleChoice = 1;
    if (!readIntInRange(input, output, "選擇角色 [1] 買家  [2] 賣家  [3] 外送員: ", 1, 3, roleChoice)) {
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
    outNewUser = User{nextId("U", ids), username, password, role};
    users.push_back(outNewUser);
    return true;
}

} // namespace

bool runMainMenu(std::istream& input, std::ostream& output, std::ostream& errors,
                 ApplicationState& state, const std::function<bool(std::string&)>& saveChanges) {
    auto& [users, shops, products, orders, deliveries, buyerPreferences, defaultShopIds] = state;
    User activeBuyer{"U0001", "buyer", "1234", Role::Buyer};
    User activeSeller{"U0002", "seller", "1234", Role::Seller};
    User activeDriver{"U0003", "driver", "1234", Role::Driver};

    if (const User* u = findDefaultUserByRole(users, Role::Buyer)) activeBuyer = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Seller)) activeSeller = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Driver)) activeDriver = *u;

    const auto openBuyerMenu = [&] {
        auto& prefs = buyerPreferences[activeBuyer.userId];
        prefs.buyerId = activeBuyer.userId;
        return runBuyerMenu(input, output, activeBuyer, prefs, shops, products, orders, deliveries);
    };

    std::string status = "❄ 第一次使用？輸入 h 看完整教學！快速體驗：1 買家下單 → 2 賣家接單 → 3 外送員送達";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << buildMainMenuScreen(activeBuyer, activeSeller, activeDriver, shops, products, orders, status, statusKind)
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
            if (!loginFlow(input, output, users, loggedIn)) {
                status = "帳號或密碼錯誤，請再試一次（預設帳號：buyer / seller，密碼：1234）";
                statusKind = StatusKind::Error;
            } else {
                status = "已登入 " + loggedIn.username + "（" + roleLabel(loggedIn.role) + "）";
                statusKind = StatusKind::Ok;
                if (loggedIn.role == Role::Buyer) {
                    activeBuyer = loggedIn;
                    checkpoint = openBuyerMenu();
                } else if (loggedIn.role == Role::Seller) {
                    activeSeller = loggedIn;
                    checkpoint = runSellerMenu(input, output, activeSeller, shops, products, orders, deliveries, defaultShopIds);
                } else {
                    activeDriver = loggedIn;
                    checkpoint = runDriverMenu(input, output, activeDriver, shops, orders, deliveries);
                }
            }
        } else if (cmd == "5") {
            User created;
            if (!registerFlow(input, output, users, created)) {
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
