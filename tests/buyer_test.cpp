#include <gtest/gtest.h>
#include "buyer.hpp"

#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace cpl::food;

std::vector<Shop> makeSampleShops() {
    return {
        {"S0001", "U0010", "台大雞排", "台北市大安區羅斯福路四段1號", true},
        {"S0002", "U0011", "公館手搖", "台北市中正區汀州路三段", false},
        {"S0003", "U0012", "水源便當", "台北市中正區羅斯福路四段92號", true}
    };
}

std::vector<Product> makeSampleProducts() {
    return {
        {"P0001", "S0001", "脆皮雞排", 85, true},
        {"P0002", "S0001", "甜不辣", 40, true},
        {"P0003", "S0001", "隱藏版起司雞排", 95, false},
        {"P0004", "S0002", "珍珠奶茶", 60, true},
        {"P0005", "S0003", "招牌雞腿便當", 110, true},
        {"P0006", "S0003", "炸排骨便當", 95, true},
        {"P0007", "S0003", "古早味紅茶", 25, true},
        {"P0008", "S0003", "無糖四季春", 35, true}
    };
}

} // namespace

TEST(BuyerTest, P0BrowseCartAndCheckout) {
    const auto shops = makeSampleShops();
    const auto products = makeSampleProducts();
    EXPECT_EQ(getOpenShops(shops).size(), 2u);
    EXPECT_EQ(getAvailableProductsByShop(products, "S0001").size(), 2u);

    Cart cart;
    std::vector<Order> orders, emptyOrders;
    std::vector<Delivery> deliveries, emptyDeliveries;
    Order order;
    std::string errMsg;
    EXPECT_FALSE(checkoutCart("B0001", cart, emptyOrders, emptyDeliveries, order, errMsg));

    EXPECT_TRUE(addToCart(cart, products[0], 2, "加辣", errMsg));
    EXPECT_TRUE(addToCart(cart, products[0], 1, "加辣", errMsg));
    EXPECT_TRUE(addToCart(cart, products[1], 1, "", errMsg));
    EXPECT_FALSE(addToCart(cart, products[2], 1, "", errMsg));
    EXPECT_FALSE(addToCart(cart, products[3], 1, "", errMsg));
    EXPECT_EQ(cart.totalPrice(), 295);

    EXPECT_TRUE(updateCartQuantity(cart, "P0002", 2, errMsg));
    EXPECT_TRUE(removeFromCart(cart, "P0002", errMsg));
    EXPECT_TRUE(checkoutCart("B0001", cart, orders, deliveries, order, errMsg));
    EXPECT_TRUE(cart.empty());
    EXPECT_EQ(order.orderId, "O0001");
    ASSERT_EQ(orders.size(), 1u);
    ASSERT_EQ(deliveries.size(), 1u);
    EXPECT_EQ(orders[0].status, OrderStatus::PendingSeller);
    EXPECT_EQ(deliveries[0].orderId, order.orderId);
    EXPECT_TRUE(deliveries[0].driverId.empty());
    EXPECT_EQ(deliveries[0].deliveryStatus, DeliveryStatus::Assigned);
    EXPECT_EQ(getOrdersByBuyer(orders, "B0001").size(), 1u);
}

TEST(BuyerTest, GroupOrderSplitBudgetAndCrossDebt) {
    const auto shops = makeSampleShops();
    const auto products = makeSampleProducts();
    GroupOrder g1, g2;
    std::string errMsg;
    EXPECT_FALSE(createGroupOrder("B0001", shops[1], g1, errMsg));
    EXPECT_TRUE(createGroupOrder("B0001", shops[0], g1, errMsg));
    EXPECT_TRUE(addItemToGroupOrder(g1, "B0001", products[0], 1, "不辣", errMsg));
    EXPECT_TRUE(addItemToGroupOrder(g1, "B0002", products[1], 2, "", errMsg));
    EXPECT_EQ(g1.totalAmount(), 165);
    EXPECT_TRUE(recordGroupMemberPayment(g1, "B0001", 50, errMsg));

    EXPECT_TRUE(createGroupOrder("B0001", shops[2], g2, errMsg));
    EXPECT_TRUE(addItemToGroupOrder(g2, "B0001", products[6], 1, "", errMsg));
    const auto debts = calculateCrossOrderDebts({g1, g2});
    EXPECT_EQ(debts[0].totalUnpaid, 60);
}

TEST(BuyerTest, DietFilterCombosAddOnAndLoyalty) {
    const auto shops = makeSampleShops();
    const auto products = makeSampleProducts();
    std::vector<ProductDietInfo> dietInfos = {
        {"P0001", false, 2, 620, {"雞肉"}, {"麩質"}},
        {"P0002", true, 0, 280, {"魚漿"}, {"花生"}},
        {"P0005", false, 0, 750, {"雞腿"}, {"花生"}},
        {"P0006", false, 0, 720, {"排骨"}, {"麩質"}},
        {"P0007", true, 0, 110, {"紅茶"}, {}},
        {"P0008", true, 0, 0, {"茶葉"}, {}}
    };
    BuyerPreferences prefs{"B0001", {}, {"花生"}, false, {"B0002"}, {}};
    std::vector<ProductDietInfo> emptyDiet;
    EXPECT_TRUE(filterProductsByDietPreferences(
        getAvailableProductsByShop(products, "S0001"), emptyDiet, prefs, 2).empty());

    std::vector<ProductRoleTag> tags = {
        {"P0005", MealRole::Main}, {"P0006", MealRole::Main},
        {"P0007", MealRole::Drink}, {"P0008", MealRole::Drink}
    };
    const auto combos = recommendBudgetMealCombos("S0003", products, tags, dietInfos, prefs, 130, 1, 5);
    ASSERT_EQ(combos.size(), 2u);
    EXPECT_EQ(combos[0].comboPrice, 130);

    Cart addCart;
    std::string errMsg;
    ASSERT_TRUE(addToCart(addCart, products[5], 1, "", errMsg));
    const auto addOn = suggestItemsForThreshold(addCart, products, 120, 2);
    EXPECT_EQ(addOn.amountNeeded, 25);

    BuyerLoyaltyAccount loyalty{"B0001", 0, 0, LoyaltyTier::Bronze};
    earnPointsFromOrder(loyalty, 1200);
    int discount = 0;
    ASSERT_TRUE(redeemPointsForOrder(loyalty, 50, 200, discount, errMsg));
    refundPointsOnCancelledOrder(loyalty, 1200, 120, 50);
    EXPECT_EQ(loyalty.pointsBalance, 0);
    EXPECT_EQ(loyalty.cumulativeSpend, 0);
    EXPECT_EQ(loyalty.tier, LoyaltyTier::Bronze);
    (void)shops;
}

TEST(BuyerTest, RedeemPointsRejectsInvalidCases) {
    BuyerLoyaltyAccount account{"B0001", 0, 100, LoyaltyTier::Bronze};
    std::string errMsg;
    int discount = -1;

    EXPECT_FALSE(redeemPointsForOrder(account, 10, 0, discount, errMsg));
    EXPECT_EQ(discount, 0);
    EXPECT_EQ(account.pointsBalance, 100);
    EXPECT_FALSE(errMsg.empty());

    errMsg.clear();
    EXPECT_FALSE(redeemPointsForOrder(account, 0, 200, discount, errMsg));
    EXPECT_EQ(account.pointsBalance, 100);

    errMsg.clear();
    EXPECT_FALSE(redeemPointsForOrder(account, 200, 500, discount, errMsg));
    EXPECT_EQ(account.pointsBalance, 100);

    errMsg.clear();
    discount = 0;
    EXPECT_TRUE(redeemPointsForOrder(account, 50, 500, discount, errMsg));
    EXPECT_EQ(discount, 50);
    EXPECT_EQ(account.pointsBalance, 50);
}

TEST(BuyerTest, ReviewRequiresCompletedOrderFeeSortAndWheel) {
    const auto shops = makeSampleShops();
    std::vector<ShopReview> reviews;
    ShopReview outReview;
    std::string errMsg;

    Order pendingOrder{"O0001", "B0001", "S0001", 85, OrderStatus::PendingSeller, "2026-12-19 18:00", {}};
    EXPECT_FALSE(addShopReview(reviews, {pendingOrder}, "S0001", "B0001", 5, "不錯", outReview, errMsg));

    Order doneOrder{"O0002", "B0001", "S0001", 85, OrderStatus::Completed, "2026-12-19 18:05", {}};
    EXPECT_TRUE(addShopReview(reviews, {doneOrder}, "S0001", "B0001", 5, "不錯", outReview, errMsg));
    EXPECT_EQ(calculateShopAverageRating(reviews, "S0001"), 5.0);

    const auto feeOpts = sortOpenShopsByDeliveryFee(shops, 30, 10, 3);
    ASSERT_EQ(feeOpts.size(), 2u);
    EXPECT_EQ(feeOpts[0].estimatedFee, 60);

    Shop picked;
    EXPECT_TRUE(pickRandomOpenShop(shops, picked, errMsg));
    EXPECT_TRUE(picked.isOpen);

    std::vector<Shop> closedOnly = {
        {"S0099", "U0011", "休息中", "台北市", false}
    };
    Shop none;
    std::string wheelErr;
    EXPECT_FALSE(pickRandomOpenShop(closedOnly, none, wheelErr));
    EXPECT_FALSE(wheelErr.empty());
}
TEST(BuyerTest, CartLinesWithDifferentNotesAreUpdatedSeparately) {
    const auto products = makeSampleProducts();
    Cart cart;
    std::string errMsg;
    ASSERT_TRUE(addToCart(cart, products[0], 1, "加辣", errMsg));
    ASSERT_TRUE(addToCart(cart, products[0], 1, "不辣", errMsg));

    EXPECT_FALSE(updateCartQuantity(cart, "P0001", 3, errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_FALSE(removeFromCart(cart, "P0001", errMsg));
    ASSERT_EQ(cart.items.size(), 2u);

    EXPECT_TRUE(updateCartQuantity(cart, "P0001", "不辣", 3, errMsg));
    EXPECT_EQ(cart.items[0].quantity, 1);
    EXPECT_EQ(cart.items[1].quantity, 3);
    EXPECT_FALSE(updateCartQuantity(cart, "P0001", "少冰", 2, errMsg));

    EXPECT_TRUE(removeFromCart(cart, "P0001", "加辣", errMsg));
    ASSERT_EQ(cart.items.size(), 1u);
    EXPECT_EQ(cart.items[0].note, "不辣");
    EXPECT_TRUE(updateCartQuantity(cart, "P0001", 0, errMsg));
    EXPECT_TRUE(cart.empty());
    EXPECT_TRUE(cart.shopId.empty());
}

TEST(BuyerTest, QuantityAndTotalsDoNotOverflow) {
    const auto shops = makeSampleShops();
    const auto products = makeSampleProducts();
    const int maxInt = std::numeric_limits<int>::max();
    std::string errMsg;

    Cart cart;
    ASSERT_TRUE(addToCart(cart, products[0], maxInt, "", errMsg));
    EXPECT_FALSE(addToCart(cart, products[0], 1, "", errMsg));
    EXPECT_EQ(cart.items[0].quantity, maxInt);
    EXPECT_EQ(cart.totalPrice(), maxInt);

    GroupOrder group;
    ASSERT_TRUE(createGroupOrder("B0001", shops[0], group, errMsg));
    ASSERT_TRUE(addItemToGroupOrder(group, "B0001", products[0], maxInt, "", errMsg));
    EXPECT_FALSE(addItemToGroupOrder(group, "B0001", products[0], 1, "", errMsg));
    ASSERT_TRUE(addItemToGroupOrder(group, "B0002", products[0], maxInt, "x", errMsg));
    EXPECT_EQ(group.members[0].subtotal(), maxInt);
    EXPECT_EQ(group.totalAmount(), maxInt);
}

TEST(BuyerTest, OneReviewPerCompletedOrder) {
    std::vector<ShopReview> reviews;
    ShopReview outReview;
    std::string errMsg;
    std::vector<Order> orders = {
        {"O0001", "B0001", "S0001", 85, OrderStatus::Completed, "2026-12-19 18:05", {}}
    };

    EXPECT_TRUE(addShopReview(reviews, orders, "S0001", "B0001", 5, "好吃", outReview, errMsg));
    EXPECT_FALSE(addShopReview(reviews, orders, "S0001", "B0001", 5, "再刷一次", outReview, errMsg));
    EXPECT_EQ(reviews.size(), 1u);

    orders.push_back({"O0002", "B0001", "S0001", 85, OrderStatus::Completed, "2026-12-20 12:00", {}});
    EXPECT_TRUE(addShopReview(reviews, orders, "S0001", "B0001", 3, "普通", outReview, errMsg));
    EXPECT_EQ(calculateShopAverageRating(reviews, "S0001"), 4.0);
}
