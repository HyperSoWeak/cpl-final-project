// Adapted from HW5 FoodPanda tests
#include <gtest/gtest.h>
#include "Restaurant/RestaurantData.hpp"
#include "Panel/Component/CenteredText.hpp"
#include "Panel/Component/Border.hpp"
#include "Panel/Panel.hpp"
#include "DeliveryApp.hpp"
#include <sstream>

TEST(FoodPandaTest, RestaurantDataFilteringAndSorting) {
    std::vector<Restaurant> recs = {
        {101, "A", 20, 42},
        {102, "B", 50, 48},
        {103, "C", 30, 45},
        {104, "D", 10, 45}
    };
    RestaurantData data(recs);
    data.setMaxDeliveryFee(30);
    auto filtered = data.getFilteredAndSorted();
    ASSERT_EQ(filtered.size(), 3u);
    EXPECT_EQ(filtered[0].id, 101);
    EXPECT_EQ(filtered[1].id, 103);
    EXPECT_EQ(filtered[2].id, 104);
}

TEST(FoodPandaTest, PanelCompositeTest) {
    Panel panel;
    panel.addComponent(std::make_unique<Border>('-'));
    panel.addComponent(std::make_unique<CenteredText>("Hello World"));
    panel.addComponent(std::make_unique<Border>('-'));

    std::ostringstream oss;
    panel.render(oss);
    std::string output = oss.str();
    EXPECT_FALSE(output.empty());
}

TEST(FoodPandaTest, DeliveryAppSanity) {
    std::vector<Restaurant> recs = {
        {101, "Burger Lab", 20, 42}
    };
    DeliveryApp app(recs, 5);
    std::ostringstream oss;
    app.render(oss);
    EXPECT_FALSE(oss.str().empty());
}

TEST(DeliveryAccountTest, LoginSuccessAndFailure) {
    DeliveryAccountManager mgr;
    // Default test account: driver1 / 1234
    EXPECT_FALSE(mgr.isDeliveryPerson());
    EXPECT_EQ(mgr.currentRole(), UserRole::Customer);

    // Invalid login
    bool loginResult = mgr.login("driver1", "wrongpassword");
    EXPECT_FALSE(loginResult);
    EXPECT_FALSE(mgr.isDeliveryPerson());

    // Valid login
    loginResult = mgr.login("driver1", "1234");
    EXPECT_TRUE(loginResult);
    EXPECT_TRUE(mgr.isDeliveryPerson());
    EXPECT_EQ(mgr.currentRole(), UserRole::DeliveryPerson);
    EXPECT_EQ(mgr.currentDeliveryPerson().username, "driver1");

    // Logout
    mgr.logout();
    EXPECT_FALSE(mgr.isDeliveryPerson());
    EXPECT_EQ(mgr.currentRole(), UserRole::Customer);
}

TEST(DeliveryDashboardPanelTest, RenderDashboard) {
    DeliveryPerson dp{"driver1", "1234", "Speedy Delivery"};
    DeliveryDashboardPanel panel(dp);

    std::ostringstream oss;
    panel.render(oss);
    std::string output = oss.str();
    EXPECT_FALSE(output.empty());
    EXPECT_TRUE(output.find("FoodPanda Delivery Dashboard") != std::string::npos);
    EXPECT_TRUE(output.find("Speedy Delivery") != std::string::npos);
    EXPECT_TRUE(output.find("目前尚無待接訂單") != std::string::npos);
}

TEST(DeliveryAppModeSwitchTest, SwitchBetweenCustomerAndDelivery) {
    std::vector<Restaurant> recs = {
        {101, "Burger Lab", 20, 42}
    };
    DeliveryApp app(recs, 5);

    // Customer mode render
    std::ostringstream ossCust;
    app.render(ossCust);
    EXPECT_TRUE(ossCust.str().find("FoodPanda Restaurant Browser") != std::string::npos);

    // Switch to delivery mode
    DeliveryPerson dp{"driver1", "1234", "Speedy Delivery"};
    app.switchToDeliveryDashboardPanel(dp);
    std::ostringstream ossDeliv;
    app.render(ossDeliv);
    EXPECT_TRUE(ossDeliv.str().find("FoodPanda Delivery Dashboard") != std::string::npos);

    // Switch back to customer mode
    app.switchToCustomerPanel(5);
    std::ostringstream ossCust2;
    app.render(ossCust2);
    EXPECT_TRUE(ossCust2.str().find("FoodPanda Restaurant Browser") != std::string::npos);
}
