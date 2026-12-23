#include <gtest/gtest.h>
#include "domain/buyer.hpp"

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

TEST(BuyerTest, CancelBuyerOrderValidAndInvalidCases) {
    std::string errMsg;

    Order order{"O0001", "B0001", "S0001", 120, OrderStatus::PendingSeller, "2026-12-22 10:00", {}};
    Delivery delivery{"D0001", "O0001", "", DeliveryStatus::Assigned};

    // Empty buyerId
    EXPECT_FALSE(cancelBuyerOrder("", order, delivery, errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(order.status, OrderStatus::PendingSeller);
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Assigned);

    // Wrong buyerId
    EXPECT_FALSE(cancelBuyerOrder("B0002", order, delivery, errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(order.status, OrderStatus::PendingSeller);

    // Mismatched delivery.orderId
    Delivery wrongDelivery{"D0002", "O0099", "", DeliveryStatus::Assigned};
    EXPECT_FALSE(cancelBuyerOrder("B0001", order, wrongDelivery, errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(order.status, OrderStatus::PendingSeller);
    EXPECT_EQ(wrongDelivery.deliveryStatus, DeliveryStatus::Assigned);

    // Non-PendingSeller statuses cannot be cancelled by buyer
    const std::vector<OrderStatus> nonCancellable = {
        OrderStatus::Preparing,
        OrderStatus::WaitingDriver,
        OrderStatus::AcceptedByDriver,
        OrderStatus::Delivering,
        OrderStatus::Completed,
        OrderStatus::Cancelled
    };
    for (const auto st : nonCancellable) {
        Order o = order;
        o.status = st;
        Delivery d = delivery;
        EXPECT_FALSE(cancelBuyerOrder("B0001", o, d, errMsg));
        EXPECT_FALSE(errMsg.empty());
        EXPECT_EQ(o.status, st);
        EXPECT_EQ(d.deliveryStatus, DeliveryStatus::Assigned);
    }

    // Valid cancellation
    errMsg = "stale";
    EXPECT_TRUE(cancelBuyerOrder("B0001", order, delivery, errMsg));
    EXPECT_TRUE(errMsg.empty());
    EXPECT_EQ(order.status, OrderStatus::Cancelled);
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Cancelled);
}

TEST(BuyerTest, SummarizeBuyerOrdersStatsAndTieBreaking) {
    const std::vector<Order> orders = {
        {"O0001", "B0001", "S0002", 100, OrderStatus::Completed, "2026-12-20 12:00", {}},
        {"O0002", "B0001", "S0001", 250, OrderStatus::PendingSeller, "2026-12-20 12:10", {}},
        {"O0003", "B0001", "S0002", 150, OrderStatus::Delivering, "2026-12-20 12:20", {}},
        {"O0004", "B0001", "S0001", 999, OrderStatus::Cancelled, "2026-12-20 12:30", {}},
        {"O0005", "B0002", "S0001", 500, OrderStatus::Completed, "2026-12-20 12:40", {}},
        {"O0006", "B0003", "S0003", 300, OrderStatus::Cancelled, "2026-12-20 12:50", {}}
    };

    const auto stats = summarizeBuyerOrders(orders, "B0001");
    EXPECT_EQ(stats.totalOrders, 4);
    EXPECT_EQ(stats.activeOrders, 2);
    EXPECT_EQ(stats.completedOrders, 1);
    EXPECT_EQ(stats.cancelledOrders, 1);
    EXPECT_EQ(stats.totalSpend, 500);
    EXPECT_EQ(stats.favoriteShopId, "S0002");

    // Buyer with only cancelled orders
    const auto cancelledOnly = summarizeBuyerOrders(orders, "B0003");
    EXPECT_EQ(cancelledOnly.totalOrders, 1);
    EXPECT_EQ(cancelledOnly.activeOrders, 0);
    EXPECT_EQ(cancelledOnly.completedOrders, 0);
    EXPECT_EQ(cancelledOnly.cancelledOrders, 1);
    EXPECT_EQ(cancelledOnly.totalSpend, 0);
    EXPECT_TRUE(cancelledOnly.favoriteShopId.empty());

    // Unknown or empty buyerId
    const auto unknownStats = summarizeBuyerOrders(orders, "B9999");
    EXPECT_EQ(unknownStats.totalOrders, 0);
    EXPECT_EQ(unknownStats.totalSpend, 0);
    EXPECT_TRUE(unknownStats.favoriteShopId.empty());
    EXPECT_EQ(summarizeBuyerOrders(orders, "").totalOrders, 0);

    // Deterministic tie-breaking (lexicographically smallest shopId) and 64-bit totalSpend
    const int halfMax = std::numeric_limits<int>::max() / 2 + 100;
    const std::vector<Order> tieOrders = {
        {"O0010", "B0010", "S0009", halfMax, OrderStatus::Completed, "2026-12-21 10:00", {}},
        {"O0011", "B0010", "S0002", halfMax, OrderStatus::Preparing, "2026-12-21 10:05", {}},
        {"O0012", "B0010", "S0002", halfMax, OrderStatus::Completed, "2026-12-21 10:10", {}},
        {"O0013", "B0010", "S0009", halfMax, OrderStatus::WaitingDriver, "2026-12-21 10:15", {}}
    };
    const auto tieStats = summarizeBuyerOrders(tieOrders, "B0010");
    EXPECT_EQ(tieStats.totalOrders, 4);
    EXPECT_EQ(tieStats.activeOrders, 2);
    EXPECT_EQ(tieStats.completedOrders, 2);
    EXPECT_EQ(tieStats.cancelledOrders, 0);
    EXPECT_EQ(tieStats.totalSpend, static_cast<long long>(halfMax) * 4LL);
    EXPECT_EQ(tieStats.favoriteShopId, "S0002");
}

TEST(BuyerTest, SortProductsOrdersAndDeterministicTieBreak) {
    EXPECT_TRUE(sortProducts({}, ProductSortOrder::PriceAsc).empty());

    const std::vector<Product> items = {
        {"P0003", "S0001", "Beta", 50, true},
        {"P0001", "S0001", "Alpha", 80, true},
        {"P0002", "S0001", "Beta", 50, true},
        {"P0004", "S0001", "Gamma", 20, true}
    };

    const auto byPriceAsc = sortProducts(items, ProductSortOrder::PriceAsc);
    ASSERT_EQ(byPriceAsc.size(), 4u);
    EXPECT_EQ(byPriceAsc[0].productId, "P0004");
    EXPECT_EQ(byPriceAsc[1].productId, "P0002");
    EXPECT_EQ(byPriceAsc[2].productId, "P0003");
    EXPECT_EQ(byPriceAsc[3].productId, "P0001");

    const auto byPriceDesc = sortProducts(items, ProductSortOrder::PriceDesc);
    ASSERT_EQ(byPriceDesc.size(), 4u);
    EXPECT_EQ(byPriceDesc[0].productId, "P0001");
    EXPECT_EQ(byPriceDesc[1].productId, "P0002");
    EXPECT_EQ(byPriceDesc[2].productId, "P0003");
    EXPECT_EQ(byPriceDesc[3].productId, "P0004");

    const auto byNameAsc = sortProducts(items, ProductSortOrder::NameAsc);
    ASSERT_EQ(byNameAsc.size(), 4u);
    EXPECT_EQ(byNameAsc[0].productId, "P0001");
    EXPECT_EQ(byNameAsc[1].productId, "P0002");
    EXPECT_EQ(byNameAsc[2].productId, "P0003");
    EXPECT_EQ(byNameAsc[3].productId, "P0004");
}

TEST(BuyerTest, CheckoutGeneratesSafePrefixedIdsWithMalformedExistingIds) {
    const auto products = makeSampleProducts();
    std::vector<Order> orders = {
        {"O", "B0001", "S0001", 50, OrderStatus::Completed, "2026-12-20 10:00", {}},
        {"Oabc", "B0001", "S0001", 50, OrderStatus::Completed, "2026-12-20 10:01", {}},
        {"O-5", "B0001", "S0001", 50, OrderStatus::Completed, "2026-12-20 10:02", {}},
        {"O99999999999999999999999999", "B0001", "S0001", 50, OrderStatus::Completed, "2026-12-20 10:03", {}},
        {"X9999", "B0001", "S0001", 50, OrderStatus::Completed, "2026-12-20 10:04", {}},
        {"O10000", "B0001", "S0001", 50, OrderStatus::Completed, "2026-12-20 10:05", {}}
    };
    std::vector<Delivery> deliveries;
    Cart cart;
    Order created;
    std::string errMsg;

    ASSERT_TRUE(addToCart(cart, products[0], 1, "", errMsg));
    ASSERT_TRUE(checkoutCart("B0001", cart, orders, deliveries, created, errMsg));
    EXPECT_EQ(created.orderId, "O10001");
    ASSERT_EQ(deliveries.size(), 1u);
    EXPECT_EQ(deliveries[0].deliveryId, "D0001");
}

TEST(BuyerTest, PickRandomOpenShopProductSkipsClosedOrEmptyShops) {
    const std::vector<Shop> shops = {
        {"S0001", "U0010", "Closed Shop", "", false},
        {"S0002", "U0010", "Empty Open Shop", "", true},
        {"S0003", "U0010", "Valid Open Shop", "", true},
    };
    const std::vector<Product> products = {
        {"P0001", "S0001", "Closed Dish", 80, true},
        {"P0002", "S0002", "Sold Out Dish", 90, false},
        {"P0003", "S0003", "Valid Dish", 120, true},
    };

    Shop pickedShop;
    Product pickedProduct;
    std::string errMsg;
    ASSERT_TRUE(pickRandomOpenShopProduct(shops, products, pickedShop, pickedProduct, errMsg));
    EXPECT_TRUE(errMsg.empty());
    EXPECT_EQ(pickedShop.shopId, "S0003");
    EXPECT_EQ(pickedProduct.productId, "P0003");

    // No available products across open shops
    const std::vector<Product> noAvail = {
        {"P0001", "S0001", "Closed Dish", 80, true},
        {"P0002", "S0002", "Sold Out Dish", 90, false},
    };
    EXPECT_FALSE(pickRandomOpenShopProduct(shops, noAvail, pickedShop, pickedProduct, errMsg));
    EXPECT_FALSE(errMsg.empty());
}
