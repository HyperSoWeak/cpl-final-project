#include "app/application.hpp"
#include "ui/menu.hpp"
#include "ui/detail.hpp"

#include <gtest/gtest.h>

#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace cpl::food {
namespace {

TEST(MainMenuTest, OnlyCheckpointsSuccessfulPersistentChanges) {
    ApplicationState state;
    state.users.push_back({"U0001", "buyer", "1234", Role::Buyer});
    state.shops.push_back({"S0001", "U0002", "Demo Shop", "", true});
    std::istringstream input("4\nbuyer\nwrong\n1\nq\n3\nq\n5\nbuyer\n5\nnewbuyer\n1234\n1\nq\n");
    std::ostringstream output;
    std::ostringstream errors;
    int saves = 0;
    const auto save = [&](std::string&) {
        ++saves;
        return true;
    };

    EXPECT_TRUE(runMainMenu(input, output, errors, state, save));
    EXPECT_TRUE(errors.str().empty());
    EXPECT_EQ(saves, 1);
    ASSERT_EQ(state.users.size(), 2u);
    EXPECT_EQ(state.users.back().username, "newbuyer");
}

TEST(MainMenuTest, PropagatesSaveFailureAfterCheckout) {
    ApplicationState state;
    state.shops.push_back({"S0001", "U0002", "Demo Shop", "", true});
    state.products.push_back({"P0001", "S0001", "Dish", 100, true});
    std::istringstream input("1\n1\na 1\nc\nq\nq\n");
    std::ostringstream output;
    std::ostringstream errors;
    const auto save = [](std::string& error) {
        error = "orders.txt";
        return false;
    };

    EXPECT_FALSE(runMainMenu(input, output, errors, state, save));
    ASSERT_EQ(state.orders.size(), 1u);
    EXPECT_NE(errors.str().find("儲存資料失敗：orders.txt"), std::string::npos);
    EXPECT_EQ(output.str().find("資料已自動儲存"), std::string::npos);
}

TEST(MainMenuTest, StartsWithDefaultAccountsThenLogsInSavedAccountAndLogsOut) {
    ApplicationState state;
    state.users = {
        {"U0004", "saved_user", "pass", Role::Buyer},
        {"U0001", "buyer", "1234", Role::Buyer},
        {"U0002", "seller", "1234", Role::Seller},
        {"U0003", "driver", "1234", Role::Driver},
    };
    state.shops.push_back({"S0001", "U0002", "Demo Shop", "", true});

    // Startup shows default accounts -> 4 -> pick #1 (saved_user) -> pass -> q (exit buyer) -> 6 (logout) -> 6 (already default) -> q
    std::istringstream input("4\n1\npass\nq\n6\n6\nq\n");
    std::ostringstream output;
    std::ostringstream errors;
    const auto save = [](std::string&) { return true; };

    EXPECT_TRUE(runMainMenu(input, output, errors, state, save));
    EXPECT_TRUE(errors.str().empty());
    const auto screen = output.str();
    EXPECT_NE(screen.find("預設初始畫面"), std::string::npos);
    EXPECT_NE(screen.find("saved_user"), std::string::npos);
    EXPECT_NE(screen.find("帳號總覽"), std::string::npos);
    EXPECT_NE(screen.find("已登出 saved_user，已還原為預設初始帳號"), std::string::npos);
    EXPECT_NE(screen.find("目前已是預設初始狀態"), std::string::npos);
}

TEST(MainMenuTest, SwitchingBetweenCustomUsersReplacesAllThreeSlotsWithoutMixing) {
    ApplicationState state;
    state.users = {
        {"U0001", "buyer", "1234", Role::Buyer},
        {"U0002", "seller", "1234", Role::Seller},
        {"U0003", "driver", "1234", Role::Driver},
        {"U0004", "alice", "1111", Role::Buyer},
        {"U0005", "bob", "2222", Role::Buyer},
    };
    state.shops = {
        {"S0001", "U0002", "Seed Shop", "", true},
        {"S0011", "U0004", "Alice Cafe", "", true},
        {"S0012", "U0005", "Bob Ramen", "", true},
    };
    state.orders = {
        {"O0001", "U0004", "S0001", 100, OrderStatus::Completed, "2026-12-23 12:00", {}},
        {"O0002", "U0001", "S0011", 500, OrderStatus::Completed, "2026-12-23 12:10", {}},
        {"O0003", "U0005", "S0001", 220, OrderStatus::Completed, "2026-12-23 12:20", {}},
        {"O0004", "U0001", "S0012", 400, OrderStatus::Completed, "2026-12-23 12:30", {}},
    };
    state.deliveries = {
        {"D0001", "O0001", "U0003", DeliveryStatus::Delivered},
        {"D0002", "O0002", "U0004", DeliveryStatus::Delivered},
        {"D0003", "O0003", "U0003", DeliveryStatus::Delivered},
        {"D0004", "O0004", "U0005", DeliveryStatus::Delivered},
    };
    state.defaultShopIds = {"S0001"};

    // Login as alice -> exit buyer -> login as bob -> exit buyer -> open [7] -> exit [7] -> quit
    std::istringstream input("4\nalice\n1111\nq\n4\nbob\n2222\nq\n7\nq\nq\n");
    std::ostringstream output;
    std::ostringstream errors;
    const auto save = [](std::string&) { return true; };

    EXPECT_TRUE(runMainMenu(input, output, errors, state, save));
    EXPECT_TRUE(errors.str().empty());
    const auto screen = std::regex_replace(output.str(), std::regex("\x1b\\[[0-?]*[ -/]*[@-~]"), "");
    const auto overviewPos = screen.find("個人帳號總覽");
    ASSERT_NE(overviewPos, std::string::npos);
    const std::string overviewChunk = screen.substr(overviewPos);
    EXPECT_NE(overviewChunk.find("帳號: bob"), std::string::npos);
    EXPECT_EQ(overviewChunk.find("alice"), std::string::npos);
    EXPECT_NE(overviewChunk.find("-$220"), std::string::npos);
    EXPECT_NE(overviewChunk.find("+$400"), std::string::npos);
    EXPECT_EQ(overviewChunk.find("+$500"), std::string::npos);
}

TEST(MainMenuTest, RejectsReservedQUsernameAndDistinguishesRegisterCancel) {
    ApplicationState state;
    state.users = {
        {"U0001", "buyer", "1234", Role::Buyer},
        {"U0002", "seller", "1234", Role::Seller},
        {"U0003", "driver", "1234", Role::Driver},
    };
    state.shops.push_back({"S0001", "U0002", "Demo Shop", "", true});

    // Try registering "Q" (error) -> cancel register with empty username (info) -> login default buyer (no [7] hint) -> q
    std::istringstream input("5\nQ\n5\n\n4\nbuyer\n1234\nq\nq\n");
    std::ostringstream output;
    std::ostringstream errors;
    const auto save = [](std::string&) { return true; };

    EXPECT_TRUE(runMainMenu(input, output, errors, state, save));
    const auto screen = std::regex_replace(output.str(), std::regex("\x1b\\[[0-?]*[ -/]*[@-~]"), "");
    EXPECT_NE(screen.find("不可使用保留字「q」"), std::string::npos);
    EXPECT_NE(screen.find("已取消註冊，維持目前帳號狀態"), std::string::npos);
    EXPECT_NE(screen.find("已登入 buyer（買家）"), std::string::npos);
    EXPECT_EQ(screen.find("已登入 buyer（買家）｜按 7"), std::string::npos);
}

TEST(AccountOverviewTest, DisplaysThreeSideCashFlowAndHistoryTabs) {
    const User custom{"U0004", "leonardo", "secret", Role::Buyer};
    const std::vector<Shop> shops{
        {"S0001", "U0002", "Seed Shop", "Seed Addr", true},
        {"S0011", custom.userId, "My Ramen", "My Addr", true},
    };
    const std::vector<Order> orders{
        {"O0001", custom.userId, "S0001", 150, OrderStatus::Completed, "2026-12-23 12:00",
         {{"P0001", "Bento", 1, 150, ""}}},
        {"O0002", "U0001", "S0011", 300, OrderStatus::Completed, "2026-12-23 13:00",
         {{"P0002", "Ramen", 1, 300, "加麵"}}},
    };
    const std::vector<Delivery> deliveries{
        {"D0001", "O0001", "U0003", DeliveryStatus::Delivered},
        {"D0002", "O0002", custom.userId, DeliveryStatus::Delivered},
    };
    const std::vector<std::string> defaultShopIds{"S0001"};

    // View overview -> h (all history) -> i 1 -> 2 (buyer) -> 3 (seller) -> 4 (driver) -> b (overview) -> q
    std::istringstream input("h\ni 1\n2\n3\n4\nb\nq\n");
    std::ostringstream output;

    runAccountOverviewMenu(input, output, custom, custom, custom, shops, orders, deliveries, defaultShopIds);

    const auto screen = output.str();
    EXPECT_NE(screen.find("三端收入與支出總覽"), std::string::npos);
    EXPECT_NE(screen.find("-$150"), std::string::npos);
    EXPECT_NE(screen.find("+$300"), std::string::npos);
    EXPECT_NE(screen.find("+$50"), std::string::npos);  // base 35 + highValue 15 for $300 order
    EXPECT_NE(screen.find("+$200"), std::string::npos); // net: (300 + 50) - 150 = +200
    EXPECT_NE(screen.find("購買紀錄"), std::string::npos);
    EXPECT_NE(screen.find("賣家接單紀錄"), std::string::npos);
    EXPECT_NE(screen.find("外送紀錄"), std::string::npos);
    EXPECT_NE(screen.find("My Ramen"), std::string::npos);
    EXPECT_NE(screen.find("Seed Shop"), std::string::npos);
}

TEST(BuyerMenuTest, CancelsOrderAndDeliveryFromHistory) {
    const User buyer{"U0001", "buyer", "1234", Role::Buyer};
    BuyerPreferences preferences{};
    std::vector<Shop> shops{{"S0001", "U0002", "Demo Shop", "", true}};
    std::vector<Product> products;
    std::vector<Order> orders{{"O0001", buyer.userId, "S0001", 100, OrderStatus::PendingSeller, "", {}}};
    std::vector<Delivery> deliveries{{"D0001", "O0001", "", DeliveryStatus::Assigned}};
    // Note: l/o were intentionally removed from Buyer TUI; verify core cancel API stays intact.
    std::string err;
    EXPECT_TRUE(cancelBuyerOrder(buyer.userId, orders.front(), deliveries.front(), err));
    EXPECT_EQ(orders.front().status, OrderStatus::Cancelled);
    EXPECT_EQ(deliveries.front().deliveryStatus, DeliveryStatus::Cancelled);
}

TEST(BuyerMenuTest, AddsTheDisplayedItemAfterSortingAndFiltering) {
    const User buyer{"U0001", "buyer", "1234", Role::Buyer};
    BuyerPreferences preferences{};
    std::vector<Shop> shops{{"S0001", "U0002", "Demo Shop", "Test Address", true}};
    std::vector<Product> products{
        {"P0001", "S0001", "Soup", 150, true},
        {"P0002", "S0001", "Tea", 50, true},
        {"P0003", "S0001", "Soy Bowl", 100, true, {}, false, 0, "soy"},
    };
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::istringstream input("1\nz\r\nf soy\r\na 2 2 no sauce\r\nc\r\nq\r\nq\r\n");
    std::ostringstream output;

    runBuyerMenu(input, output, buyer, preferences, shops, products, orders, deliveries);

    const auto screen = std::regex_replace(output.str(), std::regex("\x1b\\[[0-?]*[ -/]*[@-~]"), "");
    EXPECT_TRUE(std::regex_search(screen, std::regex("\\[ 2\\][^\n]*Soy Bowl")));
    EXPECT_NE(screen.find("已篩選「soy」"), std::string::npos);
    EXPECT_NE(screen.find("訂單 O0001 已送出"), std::string::npos);
    ASSERT_EQ(orders.size(), 1u);
    ASSERT_EQ(orders.front().items.size(), 1u);
    const auto& item = orders.front().items.front();
    EXPECT_EQ(item.productId, "P0003");
    EXPECT_EQ(item.quantity, 2);
    EXPECT_EQ(item.note, "no sauce");
    EXPECT_EQ(orders.front().totalPrice, 200);
}

TEST(BuyerMenuTest, RandomCommandPicksExistingShopProductWithQuantityOne) {
    const User buyer{"U0001", "buyer", "1234", Role::Buyer};
    BuyerPreferences preferences{};
    std::vector<Shop> shops{
        {"S0001", "U0002", "Empty Shop", "Addr 1", true},
        {"S0002", "U0002", "Lucky Shop", "Addr 2", true},
    };
    std::vector<Product> products{
        {"P0001", "S0002", "Lucky Ramen", 180, true},
    };
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    // Enter shop 1 (Empty Shop) -> g (random picks Lucky Shop + Lucky Ramen x1) -> c (checkout) -> q
    std::istringstream input("1\ng\nc\nq\n");
    std::ostringstream output;

    runBuyerMenu(input, output, buyer, preferences, shops, products, orders, deliveries);

    const auto screen = output.str();
    EXPECT_NE(screen.find("隨機抽選到「Lucky Shop」的「Lucky Ramen」x1，已加入購物車"), std::string::npos);
    ASSERT_EQ(orders.size(), 1u);
    EXPECT_EQ(orders.front().shopId, "S0002");
    ASSERT_EQ(orders.front().items.size(), 1u);
    EXPECT_EQ(orders.front().items.front().productId, "P0001");
    EXPECT_EQ(orders.front().items.front().quantity, 1);
    EXPECT_EQ(orders.front().totalPrice, 180);
}

TEST(BuyerMenuTest, PreservesCartAcrossShopSwitchAndChecksOutAllShops) {
    const User buyer{"U0001", "buyer", "1234", Role::Buyer};
    BuyerPreferences preferences{};
    std::vector<Shop> shops{
        {"S0001", "U0002", "Bento Shop", "Addr 1", true},
        {"S0002", "U0002", "Tea Shop", "Addr 2", true},
    };
    std::vector<Product> products{
        {"P0001", "S0001", "Pork Bento", 130, true},
        {"P0002", "S0002", "Black Tea", 45, true},
    };
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    // Shop 1 -> add Pork Bento -> switch to Shop 2 (s 2) -> add Black Tea -> open shop selector (s -> 1) -> checkout (c) -> q
    std::istringstream input("1\na 1 1\ns 2\na 1 2\ns\n1\nc\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runBuyerMenu(input, output, buyer, preferences, shops, products, orders, deliveries));

    const auto screen = output.str();
    EXPECT_NE(screen.find("已保留原購物車餐點"), std::string::npos);
    EXPECT_NE(screen.find("已送出 2 筆訂單"), std::string::npos);
    ASSERT_EQ(orders.size(), 2u);
    EXPECT_EQ(orders[0].shopId, "S0001");
    EXPECT_EQ(orders[0].totalPrice, 130);
    EXPECT_EQ(orders[1].shopId, "S0002");
    EXPECT_EQ(orders[1].totalPrice, 90);
}

TEST(BuyerMenuTest, PreservesExistingCartWhenUsingRandomCommand) {
    const User buyer{"U0001", "buyer", "1234", Role::Buyer};
    BuyerPreferences preferences{};
    std::vector<Shop> shops{
        {"S0001", "U0002", "Bento Shop", "Addr 1", true},
        {"S0002", "U0002", "Ramen Shop", "Addr 2", true},
    };
    std::vector<Product> products{
        {"P0001", "S0001", "Pork Bento", 130, true},
        {"P0002", "S0002", "Tonkotsu Ramen", 200, true},
    };
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    // Add Pork Bento at Shop 1 -> use g (may pick Shop 1 or Shop 2, either way Pork Bento must NOT disappear!) -> checkout -> q
    std::istringstream input("1\na 1 1\ng\nc\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runBuyerMenu(input, output, buyer, preferences, shops, products, orders, deliveries));
    ASSERT_GE(orders.size(), 1u);
    int totalItems = 0;
    bool hasPorkBento = false;
    for (const auto& o : orders) {
        for (const auto& it : o.items) {
            totalItems += it.quantity;
            if (it.productId == "P0001") {
                hasPorkBento = true;
            }
        }
    }
    EXPECT_TRUE(hasPorkBento);
    EXPECT_EQ(totalItems, 2);
}

TEST(SellerMenuTest, UsesTheSelectedShopAndVisibleOrderNumber) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops{
        {"S0001", seller.userId, "First Shop", "", true},
        {"S0002", seller.userId, "Second Shop", "", true},
        {"S0003", "U0004", "Another Seller", "", true},
    };
    std::vector<Product> products;
    std::vector<Order> orders{
        {"O0001", "U0001", "S0001", 100, OrderStatus::PendingSeller, "", {}},
        {"O0002", "U0001", "S0002", 150, OrderStatus::PendingSeller, "", {}},
        {"O0003", "U0001", "S0002", 100, OrderStatus::Completed, "", {}},
    };
    std::vector<Delivery> deliveries{
        {"D0001", "O0001", "", DeliveryStatus::Assigned},
        {"D0002", "O0002", "", DeliveryStatus::Assigned},
        {"D0003", "O0003", "U0003", DeliveryStatus::Delivered},
    };
    std::istringstream input("1\ns 3\ns\n2\nf\ny 1\nq\n");
    std::ostringstream output;

    runSellerMenu(input, output, seller, shops, products, orders, deliveries);

    const auto screen = output.str();
    EXPECT_NE(screen.find("格式錯誤，請輸入 s"), std::string::npos);
    EXPECT_NE(screen.find("已切換管理分店至「Second Shop」"), std::string::npos);
    EXPECT_NE(screen.find("已接單 O0002"), std::string::npos);
    EXPECT_NE(screen.find("訂單 O0002 備餐完成"), std::string::npos);
    EXPECT_EQ(orders[0].status, OrderStatus::PendingSeller);
    EXPECT_EQ(orders[1].status, OrderStatus::WaitingDriver);
    EXPECT_EQ(orders[2].status, OrderStatus::Completed);
}

TEST(SellerMenuTest, ReadsShopAndProductPromptsFromTheSuppliedStream) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::istringstream input("1\n New Shop \r\n Test Address \r\n Meal \r\na\r\n New Dish \r\n120\r\nq\r\n");
    std::ostringstream output;

    runSellerMenu(input, output, seller, shops, products, orders, deliveries);

    EXPECT_NE(output.str().find("商品單價"), std::string::npos);
    ASSERT_EQ(shops.size(), 1u);
    EXPECT_EQ(shops[0].name, "New Shop");
    EXPECT_EQ(shops[0].category, "Meal");
    EXPECT_EQ(shops[0].sellerId, seller.userId);
    ASSERT_EQ(products.size(), 1u);
    EXPECT_EQ(products[0].shopId, shops[0].shopId);
    EXPECT_EQ(products[0].name, "New Dish");
    EXPECT_EQ(products[0].price, 120);
}

TEST(SellerMenuTest, SeparatesOwnShopsAndDefaultShopsOrders) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops{
        {"S0001", seller.userId, "Default Shop", "", true},
        {"S0002", seller.userId, "My Custom Shop", "", true},
    };
    std::vector<Product> products;
    std::vector<Order> orders{
        {"O0001", "U0001", "S0001", 100, OrderStatus::PendingSeller, "", {}},
        {"O0002", "U0001", "S0002", 200, OrderStatus::PendingSeller, "", {}},
    };
    std::vector<Delivery> deliveries{
        {"D0001", "O0001", "", DeliveryStatus::Assigned},
        {"D0002", "O0002", "", DeliveryStatus::Assigned},
    };
    const std::vector<std::string> defaultShopIds{"S0001"};

    // Choose 1 (own shops) -> accept O0002 -> press o -> choose 2 (default shops) -> accept O0001 -> quit
    std::istringstream input("1\ny 1\no\n2\ny 1\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runSellerMenu(input, output, seller, shops, products, orders, deliveries, defaultShopIds));

    const auto screen = output.str();
    EXPECT_NE(screen.find("查看自己店家的訂單"), std::string::npos);
    EXPECT_NE(screen.find("查看預設店家的訂單"), std::string::npos);
    EXPECT_NE(screen.find("已接單 O0002"), std::string::npos);
    EXPECT_NE(screen.find("訂單 O0002 備餐完成"), std::string::npos);
    EXPECT_NE(screen.find("已切換為「預設店家」模式"), std::string::npos);
    EXPECT_NE(screen.find("已接單 O0001"), std::string::npos);
    EXPECT_NE(screen.find("訂單 O0001 備餐完成"), std::string::npos);
    EXPECT_EQ(orders[0].status, OrderStatus::WaitingDriver);
    EXPECT_EQ(orders[1].status, OrderStatus::WaitingDriver);
}

TEST(SellerMenuTest, ExitsCleanlyWhenCancellingScopeSelector) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops{{"S0001", seller.userId, "Default Shop", "", true}};
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    const std::vector<std::string> defaultShopIds{"S0001"};

    std::istringstream input("q\n");
    std::ostringstream output;

    EXPECT_FALSE(runSellerMenu(input, output, seller, shops, products, orders, deliveries, defaultShopIds));
}

TEST(SellerMenuTest, NewOwnShopAvoidsReservedDefaultShopIds) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    const std::vector<std::string> defaultShopIds{"S0001", "S0002"};

    std::istringstream input("1\nBrand New Shop\nAddr\nCafe\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runSellerMenu(input, output, seller, shops, products, orders, deliveries, defaultShopIds));
    ASSERT_EQ(shops.size(), 1u);
    EXPECT_EQ(shops[0].shopId, "S0003");
    EXPECT_EQ(shops[0].name, "Brand New Shop");
}

TEST(SellerMenuTest, CustomSellerAlwaysSeesAllSystemDefaultShopOrders) {
    User customSeller{"U0004", "leonardo", "pass", Role::Buyer};
    std::vector<Shop> shops{
        {"S0001", "U0002", "Seed One", "", true},
        {"S0005", "U0002", "Legacy Seed Five", "", true},
    };
    std::vector<Product> products;
    std::vector<Order> orders{
        {"O0007", customSeller.userId, "S0005", 460, OrderStatus::PendingSeller, "2026-12-23 21:42", {}},
    };
    std::vector<Delivery> deliveries{
        {"D0007", "O0007", "", DeliveryStatus::Assigned},
    };
    // Even if defaultShopIds only contains S0001 (e.g. reordered seed catalog),
    // U0004 must still see S0005 (owned by U0002) under DefaultShops and accept O0007.
    const std::vector<std::string> defaultShopIds{"S0001"};

    std::istringstream input("2\ny 1\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runSellerMenu(input, output, customSeller, shops, products, orders, deliveries, defaultShopIds));
    EXPECT_EQ(orders[0].status, OrderStatus::WaitingDriver);
    EXPECT_NE(output.str().find("O0007"), std::string::npos);
}

TEST(DriverMenuTest, ShowsHelpAndCompletesDeliveryThroughCommands) {
    const User driver{"U0003", "driver", "1234", Role::Driver};
    const std::vector<Shop> shops{{"S0001", "U0002", "Demo Shop", "Test Address", true}};
    std::vector<Order> orders{{"O0001", "U0001", "S0001", 150, OrderStatus::WaitingDriver,
                               "2026-12-22 12:00", {{"P0001", "Test Dish", 1, 150, "no sauce"}}}};
    std::vector<Delivery> deliveries{{"D0001", "O0001", "", DeliveryStatus::Assigned}};
    std::istringstream input("h\r\nq\r\na 1\r\ni 1\r\nn 1\r\nn 1\r\nn 1\r\nf\r\nk\r\nq\r\n");
    std::ostringstream output;

    runDriverMenu(input, output, driver, shops, orders, deliveries);

    const auto screen = output.str();
    const auto help = screen.find("GUIDE 4");
    const auto accepted = screen.find("已接單 O0001");
    const auto pickedUp = screen.find("O0001 已取餐");
    const auto delivering = screen.find("O0001 配送中");
    const auto delivered = screen.find("O0001 已送達完成");
    ASSERT_NE(delivered, std::string::npos);
    EXPECT_LT(help, accepted);
    EXPECT_LT(accepted, pickedUp);
    EXPECT_LT(pickedUp, delivering);
    EXPECT_LT(delivering, delivered);
    EXPECT_NE(screen.find("Test Address"), std::string::npos);
    EXPECT_NE(screen.find("no sauce"), std::string::npos);
    EXPECT_NE(screen.find("顯示全部歷史紀錄"), std::string::npos);
    EXPECT_NE(screen.find("累計接單 1 筆"), std::string::npos);
    EXPECT_EQ(orders[0].status, OrderStatus::Completed);
    EXPECT_EQ(deliveries[0].driverId, driver.userId);
    EXPECT_EQ(deliveries[0].deliveryStatus, DeliveryStatus::Delivered);
}

TEST(DriverMenuTest, RejectsInvalidSelectionAndEarlyDeliveryThenReleasesOrder) {
    const User driver{"U0003", "driver", "1234", Role::Driver};
    std::vector<Order> orders{{"O0001", "U0001", "S0001", 100, OrderStatus::WaitingDriver, "", {}}};
    std::vector<Delivery> deliveries{{"D0001", "O0001", "", DeliveryStatus::Assigned}};
    std::istringstream input("a 0\na 1 extra\na 1\nd 1\nx 1\n");
    std::ostringstream output;

    runDriverMenu(input, output, driver, {}, orders, deliveries);

    const auto screen = output.str();
    EXPECT_NE(screen.find("格式錯誤，請輸入: a"), std::string::npos);
    EXPECT_NE(screen.find("只有配送中的任務可以標記為已送達"), std::string::npos);
    EXPECT_NE(screen.find("已釋出訂單 O0001"), std::string::npos);
    EXPECT_EQ(orders[0].status, OrderStatus::WaitingDriver);
    EXPECT_TRUE(deliveries[0].driverId.empty());
    EXPECT_EQ(deliveries[0].deliveryStatus, DeliveryStatus::Assigned);
}

TEST(TutorialTest, NavigatesAndReturnsControlToCaller) {
    std::istringstream input("b\nn\n3\n4\n\nnext command\n");
    std::ostringstream output;

    ui::runTutorialFlow(input, output, ui::TutorialPage::Buyer);

    const auto screen = output.str();
    const auto buyer = screen.find("GUIDE 2");
    const auto overview = screen.find("GUIDE 1", buyer);
    const auto seller = screen.find("GUIDE 3", overview);
    const auto driver = screen.find("GUIDE 4", seller);
    ASSERT_NE(driver, std::string::npos);
    EXPECT_LT(buyer, overview);
    EXPECT_LT(overview, seller);
    EXPECT_LT(seller, driver);
    std::string remaining;
    ASSERT_TRUE(std::getline(input, remaining));
    EXPECT_EQ(remaining, "next command");
}

TEST(TerminalRenderTest, CountsCjkWidthsAndPreservesAnsiDuringTruncation) {
    const auto colored = std::string(ui::ansi::kGreen) + "台灣abc" + ui::ansi::kReset;
    EXPECT_EQ(ui::visibleWidth(colored), 7);
    const auto truncated = ui::truncateToWidth(colored, 5);
    EXPECT_EQ(truncated, std::string(ui::ansi::kGreen) + "台灣…" + ui::ansi::kReset);
    EXPECT_EQ(ui::visibleWidth(ui::boxRow(colored, 12, ui::ansi::kBorder)), 14);
}

} // namespace
} // namespace cpl::food
