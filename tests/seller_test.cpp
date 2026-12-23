#include <gtest/gtest.h>
#include "domain/buyer.hpp"
#include "domain/seller.hpp"
#include "storage/storage.hpp"

#include <limits>
#include <string>
#include <vector>

namespace {

using namespace cpl::food;

std::vector<Product> makeProducts() {
    return {
        {"P0001", "S0001", "排骨飯", 130, true},
        {"P0002", "S0001", "雞腿飯", 140, true},
        {"P0003", "S0002", "珍珠奶茶", 60, true}
    };
}

} // namespace

TEST(StorageTest, NextIdUsesHighestNumericSuffix) {
    EXPECT_EQ(Storage::nextId("O", {}), "O0001");
    EXPECT_EQ(Storage::nextId("O", {"O0001", "O0002"}), "O0003");
    EXPECT_EQ(Storage::nextId("P", {"P0009", "P0003", "S0100", "Pxyz", "P", "P12a"}), "P0010");
    // Must not overflow int at the top of the range.
    EXPECT_EQ(Storage::nextId("P", {"P2147483647"}), "P2147483648");
}

TEST(SellerTest, ShopOpenAndProductManagement) {
    Shop shop{"S0001", "U0002", "大福利排骨大王", "臺北市中正區", true};
    EXPECT_TRUE(toggleShopOpen(shop, false));
    EXPECT_FALSE(shop.isOpen);
    Shop unnamed;
    EXPECT_FALSE(toggleShopOpen(unnamed, true));

    auto products = makeProducts();
    Product created;
    std::string errMsg;
    EXPECT_FALSE(addProduct(products, "S0001", "  ", 100, created, errMsg));
    EXPECT_FALSE(addProduct(products, "S0001", "滷肉飯", 0, created, errMsg));
    EXPECT_FALSE(addProduct(products, "", "滷肉飯", 50, created, errMsg));
    ASSERT_TRUE(addProduct(products, "S0001", "滷肉飯", 50, created, errMsg));
    EXPECT_EQ(created.productId, "P0004");
    EXPECT_TRUE(created.isAvailable);
    EXPECT_EQ(products.size(), 4u);

    EXPECT_TRUE(editProduct(products, "P0004", "大碗滷肉飯", 65, errMsg));
    EXPECT_EQ(products[3].name, "大碗滷肉飯");
    EXPECT_EQ(products[3].price, 65);
    EXPECT_FALSE(editProduct(products, "P0004", "", 65, errMsg));
    EXPECT_FALSE(editProduct(products, "P0004", "滷肉飯", -1, errMsg));
    EXPECT_FALSE(editProduct(products, "P9999", "滷肉飯", 50, errMsg));
    EXPECT_EQ(products[3].price, 65);

    EXPECT_TRUE(setProductAvailability(products, "P0001", false, errMsg));
    EXPECT_FALSE(products[0].isAvailable);
    EXPECT_EQ(getAvailableProductsByShop(products, "S0001").size(), 2u);
    EXPECT_FALSE(setProductAvailability(products, "P9999", true, errMsg));
    EXPECT_FALSE(errMsg.empty());
}

TEST(SellerTest, OrderFlowFromBuyerCheckout) {
    const auto products = makeProducts();
    Cart cart;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    Order created;
    std::string errMsg;
    ASSERT_TRUE(addToCart(cart, products[0], 2, "", errMsg));
    ASSERT_TRUE(checkoutCart("U0001", cart, orders, deliveries, created, errMsg));
    ASSERT_TRUE(addToCart(cart, products[2], 1, "", errMsg));
    ASSERT_TRUE(checkoutCart("U0001", cart, orders, deliveries, created, errMsg));

    const auto shopOrders = getOrdersByShop(orders, "S0001");
    ASSERT_EQ(shopOrders.size(), 1u);
    EXPECT_EQ(shopOrders[0].orderId, orders[0].orderId);

    Order& order = orders[0];
    EXPECT_FALSE(markReadyForDriver(order, errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_TRUE(acceptOrder(order, errMsg));
    EXPECT_EQ(order.status, OrderStatus::Preparing);
    EXPECT_FALSE(acceptOrder(order, errMsg));
    EXPECT_FALSE(rejectOrder(order, deliveries[0], errMsg));
    EXPECT_EQ(deliveries[0].deliveryStatus, DeliveryStatus::Assigned);
    EXPECT_TRUE(markReadyForDriver(order, errMsg));
    EXPECT_EQ(order.status, OrderStatus::WaitingDriver);
}

TEST(SellerTest, RejectCancelsOrderAndDelivery) {
    Order order{"O0001", "U0001", "S0001", 130, OrderStatus::PendingSeller, "2026-12-21 12:00", {}};
    Delivery other{"D0002", "O0002", "", DeliveryStatus::Assigned};
    Delivery delivery{"D0001", "O0001", "", DeliveryStatus::Assigned};
    std::string errMsg;

    EXPECT_FALSE(rejectOrder(order, other, errMsg));
    EXPECT_EQ(order.status, OrderStatus::PendingSeller);
    EXPECT_EQ(other.deliveryStatus, DeliveryStatus::Assigned);

    EXPECT_TRUE(rejectOrder(order, delivery, errMsg));
    EXPECT_EQ(order.status, OrderStatus::Cancelled);
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Cancelled);
    EXPECT_FALSE(acceptOrder(order, errMsg));
}

TEST(SellerTest, EditShopInfoValidationAndUpdate) {
    Shop shop{"S0001", "U0002", "大福利排骨大王", "臺北市中正區", true};
    std::string errMsg;

    EXPECT_TRUE(editShopInfo(shop, "大福利排骨旗艦店", "臺北市大安區", errMsg));
    EXPECT_TRUE(errMsg.empty());
    EXPECT_EQ(shop.name, "大福利排骨旗艦店");
    EXPECT_EQ(shop.address, "臺北市大安區");

    // Empty address is allowed as long as name is non-blank.
    EXPECT_TRUE(editShopInfo(shop, "大福利", "", errMsg));
    EXPECT_EQ(shop.name, "大福利");
    EXPECT_EQ(shop.address, "");

    // Blank name must fail without mutating shop.
    EXPECT_FALSE(editShopInfo(shop, "   \t ", "新地址", errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(shop.name, "大福利");
    EXPECT_EQ(shop.address, "");

    // Empty shopId must fail.
    Shop invalidShop{"", "U0002", "舊名稱", "舊地址", true};
    EXPECT_FALSE(editShopInfo(invalidShop, "新名稱", "新地址", errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(invalidShop.name, "舊名稱");
}

TEST(SellerTest, DeleteProductOwnershipAndValidation) {
    auto products = makeProducts();
    std::string errMsg;

    // Cross-shop deletion must be rejected.
    EXPECT_FALSE(deleteProduct(products, "S0002", "P0001", errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(products.size(), 3u);

    // Non-existent product or empty inputs must fail.
    EXPECT_FALSE(deleteProduct(products, "S0001", "P9999", errMsg));
    EXPECT_FALSE(deleteProduct(products, "", "P0001", errMsg));
    EXPECT_FALSE(deleteProduct(products, "S0001", "", errMsg));
    EXPECT_EQ(products.size(), 3u);

    // Valid deletion removes only the targeted product.
    EXPECT_TRUE(deleteProduct(products, "S0001", "P0001", errMsg));
    EXPECT_TRUE(errMsg.empty());
    ASSERT_EQ(products.size(), 2u);
    EXPECT_EQ(products[0].productId, "P0002");
    EXPECT_EQ(products[1].productId, "P0003");
}

TEST(SellerTest, AdjustShopPricesByPercentRoundingAndClamping) {
    std::vector<Product> products{
        {"P0001", "S0001", "排骨飯", 105, true},
        {"P0002", "S0001", "小菜", 1, true},
        {"P0003", "S0002", "珍珠奶茶", 60, true},
        {"P0004", "S0003", "豪華餐", std::numeric_limits<int>::max() - 10, true},
    };
    int updatedCount = -1;
    std::string errMsg;

    // Invalid inputs
    EXPECT_FALSE(adjustShopPricesByPercent(products, "", 10, updatedCount, errMsg));
    EXPECT_EQ(updatedCount, 0);
    EXPECT_FALSE(adjustShopPricesByPercent(products, "S0001", -100, updatedCount, errMsg));
    EXPECT_FALSE(adjustShopPricesByPercent(products, "S0001", -150, updatedCount, errMsg));
    EXPECT_FALSE(adjustShopPricesByPercent(products, "S0001", 501, updatedCount, errMsg));
    EXPECT_FALSE(adjustShopPricesByPercent(products, "S9999", 10, updatedCount, errMsg));
    EXPECT_EQ(updatedCount, 0);

    // +10% on S0001: 105 -> (105*110+50)/100 = 116; 1 -> (1*110+50)/100 = 1
    EXPECT_TRUE(adjustShopPricesByPercent(products, "S0001", 10, updatedCount, errMsg));
    EXPECT_TRUE(errMsg.empty());
    EXPECT_EQ(updatedCount, 2);
    EXPECT_EQ(products[0].price, 116);
    EXPECT_EQ(products[1].price, 1);
    EXPECT_EQ(products[2].price, 60); // S0002 untouched

    // -99% on S0001 clamps minimum price to 1
    EXPECT_TRUE(adjustShopPricesByPercent(products, "S0001", -99, updatedCount, errMsg));
    EXPECT_EQ(updatedCount, 2);
    EXPECT_EQ(products[0].price, 1);
    EXPECT_EQ(products[1].price, 1);

    // +500% on near-INT_MAX clamps to INT_MAX without overflow
    EXPECT_TRUE(adjustShopPricesByPercent(products, "S0003", 500, updatedCount, errMsg));
    EXPECT_EQ(updatedCount, 1);
    EXPECT_EQ(products[3].price, std::numeric_limits<int>::max());
}

TEST(SellerTest, GetOrdersByShopAndStatusFiltersCorrectly) {
    const std::vector<Order> orders{
        {"O0001", "U0001", "S0001", 130, OrderStatus::PendingSeller, "2026-12-21 12:00", {}},
        {"O0002", "U0001", "S0001", 140, OrderStatus::Preparing, "2026-12-21 12:05", {}},
        {"O0003", "U0002", "S0001", 200, OrderStatus::PendingSeller, "2026-12-21 12:10", {}},
        {"O0004", "U0003", "S0002", 60, OrderStatus::PendingSeller, "2026-12-21 12:15", {}},
    };

    const auto pendingS1 = getOrdersByShopAndStatus(orders, "S0001", OrderStatus::PendingSeller);
    ASSERT_EQ(pendingS1.size(), 2u);
    EXPECT_EQ(pendingS1[0].orderId, "O0001");
    EXPECT_EQ(pendingS1[1].orderId, "O0003");

    const auto preparingS1 = getOrdersByShopAndStatus(orders, "S0001", OrderStatus::Preparing);
    ASSERT_EQ(preparingS1.size(), 1u);
    EXPECT_EQ(preparingS1[0].orderId, "O0002");

    EXPECT_TRUE(getOrdersByShopAndStatus(orders, "S0001", OrderStatus::Completed).empty());
    EXPECT_TRUE(getOrdersByShopAndStatus(orders, "S9999", OrderStatus::PendingSeller).empty());
}

TEST(SellerTest, CalculateShopRevenueStatsAnalyticsAndEdgeCases) {
    // Empty input returns zeroed stats
    const auto emptyStats = calculateShopRevenueStats({}, "S0001");
    EXPECT_EQ(emptyStats.totalOrders, 0);
    EXPECT_EQ(emptyStats.activeRevenue, 0);
    EXPECT_EQ(emptyStats.completedRevenue, 0);
    EXPECT_EQ(emptyStats.averageOrderValue, 0);
    EXPECT_TRUE(emptyStats.topProductName.empty());
    EXPECT_EQ(emptyStats.topProductQuantity, 0);

    const std::vector<Order> orders{
        {"O0001", "U0001", "S0001", 260, OrderStatus::PendingSeller, "2026-12-21 12:00",
         {{"P0001", "排骨飯", 2, 130, ""}}},
        {"O0002", "U0001", "S0001", 140, OrderStatus::Preparing, "2026-12-21 12:05",
         {{"P0002", "雞腿飯", 1, 140, ""}}},
        {"O0003", "U0002", "S0001", 280, OrderStatus::WaitingDriver, "2026-12-21 12:10",
         {{"P0002", "雞腿飯", 2, 140, ""}}},
        {"O0004", "U0002", "S0001", 390, OrderStatus::Completed, "2026-12-21 12:15",
         {{"P0001", "排骨飯", 3, 130, ""}}},
        {"O0005", "U0003", "S0001", 500, OrderStatus::Cancelled, "2026-12-21 12:20",
         {{"P0002", "雞腿飯", 10, 50, ""}}},
        {"O0006", "U0003", "S0001", 130, OrderStatus::Delivering, "2026-12-21 12:25",
         {{"P0001", "排骨飯", 1, 130, ""}}},
        {"O0007", "U0004", "S0002", 999, OrderStatus::Completed, "2026-12-21 12:30",
         {{"P0003", "珍珠奶茶", 99, 10, ""}}},
    };

    const auto stats = calculateShopRevenueStats(orders, "S0001");
    EXPECT_EQ(stats.totalOrders, 6);
    EXPECT_EQ(stats.pendingOrders, 1);
    EXPECT_EQ(stats.preparingOrders, 1);
    EXPECT_EQ(stats.waitingDriverOrders, 1);
    EXPECT_EQ(stats.completedOrders, 1);
    EXPECT_EQ(stats.cancelledOrders, 1);
    // Active = 260 + 140 + 280 + 390 + 130 = 1200 across 5 non-cancelled orders
    EXPECT_EQ(stats.activeRevenue, 1200);
    EXPECT_EQ(stats.completedRevenue, 390);
    EXPECT_EQ(stats.averageOrderValue, 240);
    // Cancelled order's 10 雞腿飯 excluded; 排骨飯 = 2 + 3 + 1 = 6, 雞腿飯 = 1 + 2 = 3
    EXPECT_EQ(stats.topProductName, "排骨飯");
    EXPECT_EQ(stats.topProductQuantity, 6);

    // Only cancelled orders -> activeRevenue = 0, averageOrderValue = 0, no top product
    const std::vector<Order> cancelledOnly{
        {"O0010", "U0001", "S0009", 300, OrderStatus::Cancelled, "2026-12-21 13:00",
         {{"P0001", "排骨飯", 3, 100, ""}}},
    };
    const auto cancelledStats = calculateShopRevenueStats(cancelledOnly, "S0009");
    EXPECT_EQ(cancelledStats.totalOrders, 1);
    EXPECT_EQ(cancelledStats.cancelledOrders, 1);
    EXPECT_EQ(cancelledStats.activeRevenue, 0);
    EXPECT_EQ(cancelledStats.completedRevenue, 0);
    EXPECT_EQ(cancelledStats.averageOrderValue, 0);
    EXPECT_TRUE(cancelledStats.topProductName.empty());
    EXPECT_EQ(cancelledStats.topProductQuantity, 0);
}

TEST(SellerTest, UpdateProductMetadataSucceedsAndPersistsFields) {
    auto products = makeProducts();
    std::string errMsg;
    ASSERT_TRUE(updateProductMetadata(products, "P0001", "便當", true, 2, "soy, gluten", errMsg));
    EXPECT_TRUE(errMsg.empty());
    EXPECT_EQ(products[0].category, "便當");
    EXPECT_TRUE(products[0].isVegetarian);
    EXPECT_EQ(products[0].spicyLevel, 2);
    EXPECT_EQ(products[0].allergens, "soy, gluten");
    // Unrelated fields remain unchanged.
    EXPECT_EQ(products[0].name, "排骨飯");
    EXPECT_EQ(products[0].price, 130);
    EXPECT_TRUE(products[0].isAvailable);
}

TEST(SellerTest, UpdateProductMetadataRejectsMissingProductAndNegativeSpicy) {
    auto products = makeProducts();
    std::string errMsg;
    EXPECT_FALSE(updateProductMetadata(products, "P9999", "麵食", false, 1, "peanuts", errMsg));
    EXPECT_FALSE(errMsg.empty());

    errMsg.clear();
    EXPECT_FALSE(updateProductMetadata(products, "P0001", "便當", true, -1, "soy", errMsg));
    EXPECT_FALSE(errMsg.empty());
    EXPECT_EQ(products[0].spicyLevel, 0);
    EXPECT_TRUE(products[0].category.empty());
    EXPECT_FALSE(products[0].isVegetarian);
    EXPECT_TRUE(products[0].allergens.empty());
}

