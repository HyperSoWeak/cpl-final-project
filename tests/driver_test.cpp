#include "buyer.hpp"
#include "driver.hpp"
#include "seller.hpp"

#include <gtest/gtest.h>

namespace cpl::food {
namespace {

Order makeOrder(const std::string& id,
                const std::string& shopId,
                OrderStatus st,
                int totalPrice,
                int qty = 1,
                const std::string& createdAt = "2026-12-22 12:00") {
    Order o;
    o.orderId = id;
    o.buyerId = "U0001";
    o.shopId = shopId;
    o.totalPrice = totalPrice;
    o.status = st;
    o.createdAt = createdAt;
    o.items.push_back(OrderItem{"P0001", "招牌排骨飯", qty, totalPrice / std::max(1, qty), ""});
    return o;
}

TEST(DriverTest, GetAvailableOrdersFiltersOnlyWaitingAndUnassigned) {
    std::vector<Order> orders = {
        makeOrder("O0001", "S0001", OrderStatus::PendingSeller, 130),
        makeOrder("O0002", "S0001", OrderStatus::WaitingDriver, 150),
        makeOrder("O0003", "S0002", OrderStatus::WaitingDriver, 200),
        makeOrder("O0004", "S0002", OrderStatus::WaitingDriver, 180),
        makeOrder("O0005", "S0001", OrderStatus::AcceptedByDriver, 120),
    };
    std::vector<Delivery> deliveries = {
        Delivery{"D0001", "O0001", "", DeliveryStatus::Assigned},
        Delivery{"D0002", "O0002", "", DeliveryStatus::Assigned},          // available
        Delivery{"D0003", "O0003", "U0003", DeliveryStatus::Assigned},     // already taken
        Delivery{"D0004", "O0004", "", DeliveryStatus::Cancelled},         // cancelled
        Delivery{"D0005", "O0005", "U0003", DeliveryStatus::Assigned},
    };

    const auto available = getAvailableOrdersForDriver(orders, deliveries);
    ASSERT_EQ(available.size(), 1u);
    EXPECT_EQ(available[0].orderId, "O0002");
}

TEST(DriverTest, AcceptDeliveryAndPreventDuplicateAccept) {
    Order order = makeOrder("O0001", "S0001", OrderStatus::WaitingDriver, 260, 2);
    Delivery delivery{"D0001", "O0001", "", DeliveryStatus::Assigned};
    std::string err;

    EXPECT_FALSE(acceptDelivery("", order, delivery, err));
    EXPECT_TRUE(acceptDelivery("U0003", order, delivery, err));
    EXPECT_EQ(order.status, OrderStatus::AcceptedByDriver);
    EXPECT_EQ(delivery.driverId, "U0003");
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Assigned);

    // Second driver cannot steal the same order
    EXPECT_FALSE(acceptDelivery("U0004", order, delivery, err));
    EXPECT_EQ(delivery.driverId, "U0003");
}

TEST(DriverTest, UpdateDeliveryProgressStrictSequentialFlow) {
    Order order = makeOrder("O0001", "S0001", OrderStatus::WaitingDriver, 320, 2);
    Delivery delivery{"D0001", "O0001", "", DeliveryStatus::Assigned};
    std::string err;

    ASSERT_TRUE(acceptDelivery("U0003", order, delivery, err));

    // Wrong driver rejected
    EXPECT_FALSE(updateDeliveryProgress("U0099", DeliveryStatus::PickedUp, order, delivery, err));
    // Skipping PickedUp rejected
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, order, delivery, err));
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, order, delivery, err));

    // Step 1: PickedUp
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, order, delivery, err));
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::PickedUp);
    EXPECT_EQ(order.status, OrderStatus::AcceptedByDriver);

    // Skipping Delivering rejected
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, order, delivery, err));

    // Step 2: Delivering
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, order, delivery, err));
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Delivering);
    EXPECT_EQ(order.status, OrderStatus::Delivering);

    // Going backwards rejected
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, order, delivery, err));

    // Step 3: Delivered
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, order, delivery, err));
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Delivered);
    EXPECT_EQ(order.status, OrderStatus::Completed);
}

TEST(DriverTest, ReleaseDeliveryAllowedBeforePickupOnly) {
    Order order = makeOrder("O0001", "S0001", OrderStatus::WaitingDriver, 150);
    Delivery delivery{"D0001", "O0001", "", DeliveryStatus::Assigned};
    std::string err;

    ASSERT_TRUE(acceptDelivery("U0003", order, delivery, err));
    EXPECT_FALSE(releaseDelivery("U0099", order, delivery, err));

    ASSERT_TRUE(releaseDelivery("U0003", order, delivery, err));
    EXPECT_EQ(order.status, OrderStatus::WaitingDriver);
    EXPECT_TRUE(delivery.driverId.empty());

    // Another driver can now accept and pick up
    ASSERT_TRUE(acceptDelivery("U0004", order, delivery, err));
    ASSERT_TRUE(updateDeliveryProgress("U0004", DeliveryStatus::PickedUp, order, delivery, err));
    // After pickup, releasing is refused
    EXPECT_FALSE(releaseDelivery("U0004", order, delivery, err));
}

TEST(DriverTest, FeeCalculationSortingAndEarningsAnalytics) {
    std::vector<Order> orders = {
        makeOrder("O0001", "S0001", OrderStatus::Completed, 120, 1, "2026-12-22 10:00"),      // fee = 35
        makeOrder("O0002", "S0001", OrderStatus::Completed, 350, 3, "2026-12-22 11:00"),      // fee = 35 + 10 + 15 = 60
        makeOrder("O0003", "S0002", OrderStatus::Delivering, 300, 2, "2026-12-22 11:30"),     // fee = 35 + 5 + 15 = 55
        makeOrder("O0004", "S0002", OrderStatus::Cancelled, 500, 4, "2026-12-22 12:00"),      // cancelled
    };
    std::vector<Delivery> deliveries = {
        Delivery{"D0001", "O0001", "U0003", DeliveryStatus::Delivered},
        Delivery{"D0002", "O0002", "U0003", DeliveryStatus::Delivered},
        Delivery{"D0003", "O0003", "U0003", DeliveryStatus::Delivering},
        Delivery{"D0004", "O0004", "U0003", DeliveryStatus::Cancelled},
        Delivery{"D0005", "O0005", "", DeliveryStatus::Assigned},
    };

    EXPECT_EQ(calculateDeliveryFee(orders[0]), 35);
    EXPECT_EQ(calculateDeliveryFee(orders[1]), 60);
    EXPECT_EQ(calculateDeliveryFee(orders[2]), 55);

    EXPECT_EQ(getDeliveriesByDriver(deliveries, "").size(), 0u);
    EXPECT_EQ(getDeliveriesByDriver(deliveries, "U0003").size(), 4u);
    EXPECT_EQ(getActiveDeliveriesByDriver(deliveries, "U0003").size(), 1u);
    EXPECT_EQ(getCompletedDeliveriesByDriver(deliveries, "U0003").size(), 2u);

    const auto stats = calculateDriverEarnings(orders, deliveries, "U0003");
    EXPECT_EQ(stats.totalAssigned, 4);
    EXPECT_EQ(stats.activeCount, 1);
    EXPECT_EQ(stats.deliveredCount, 2);
    EXPECT_EQ(stats.cancelledCount, 1);
    EXPECT_EQ(stats.totalEarnings, 95);
    EXPECT_EQ(stats.estimatedActive, 55);
    EXPECT_EQ(stats.averageFee, 47);

    const auto byFee = sortAvailableOrdersForDriver(orders, DriverOrderSort::HighestFee);
    EXPECT_EQ(byFee[0].orderId, "O0004"); // fee 65
    EXPECT_EQ(byFee[1].orderId, "O0002"); // fee 60
    const auto byOldest = sortAvailableOrdersForDriver(orders, DriverOrderSort::OldestFirst);
    EXPECT_EQ(byOldest[0].orderId, "O0001");
}

TEST(DriverTest, FullEndToEndBuyerSellerDriverLifecycle) {
    Product dish{"P0001", "S0001", "紅燒牛肉麵", 180, true};
    Cart cart;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    Order created;
    std::string err;

    ASSERT_TRUE(addToCart(cart, dish, 2, "加辣", err));
    ASSERT_TRUE(checkoutCart("U0001", cart, orders, deliveries, created, err));
    ASSERT_TRUE(acceptOrder(orders[0], err));
    ASSERT_TRUE(markReadyForDriver(orders[0], err));

    ASSERT_EQ(getAvailableOrdersForDriver(orders, deliveries).size(), 1u);
    ASSERT_TRUE(acceptDelivery("U0003", orders[0], deliveries[0], err));
    ASSERT_EQ(getAvailableOrdersForDriver(orders, deliveries).size(), 0u);
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, orders[0], deliveries[0], err));
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, orders[0], deliveries[0], err));
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, orders[0], deliveries[0], err));

    EXPECT_EQ(orders[0].status, OrderStatus::Completed);
    EXPECT_EQ(deliveries[0].deliveryStatus, DeliveryStatus::Delivered);
}

} // namespace
} // namespace cpl::food
