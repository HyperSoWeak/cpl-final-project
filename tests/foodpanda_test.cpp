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
