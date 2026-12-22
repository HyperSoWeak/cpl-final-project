#include "ui.hpp"
#include "ui_detail.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

namespace cpl::food {
namespace {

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
