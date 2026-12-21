#include <gtest/gtest.h>
#include "buyer.hpp"
#include "seller.hpp"
#include "storage.hpp"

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
