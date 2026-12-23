#include <gtest/gtest.h>

#include <algorithm>

#include "domain/buyer.hpp"
#include "domain/driver.hpp"
#include "domain/seller.hpp"
#include "storage/storage.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace {

using namespace cpl::food;

Order makeOrder(const std::string& orderId, OrderStatus status) {
    return Order{orderId, "U0001", "S0001", 130, status, "2026-12-22 01:00",
                 {{"P0001", "排骨飯", 1, 130, ""}}};
}

Delivery makeDelivery(const std::string& deliveryId,
                      const std::string& orderId,
                      const std::string& driverId = "",
                      DeliveryStatus status = DeliveryStatus::Assigned) {
    return Delivery{deliveryId, orderId, driverId, status};
}

} // namespace

TEST(DriverTest, GetAvailableOrdersFiltersCorrectly) {
    const std::vector<Order> orders = {
        makeOrder("O0001", OrderStatus::PendingSeller),
        makeOrder("O0002", OrderStatus::WaitingDriver),
        makeOrder("O0003", OrderStatus::WaitingDriver),
        makeOrder("O0004", OrderStatus::WaitingDriver),
        makeOrder("O0005", OrderStatus::AcceptedByDriver),
    };
    const std::vector<Delivery> deliveries = {
        makeDelivery("D0001", "O0001", "", DeliveryStatus::Assigned),
        makeDelivery("D0002", "O0002", "", DeliveryStatus::Assigned),
        makeDelivery("D0003", "O0003", "U0003", DeliveryStatus::Assigned),
        makeDelivery("D0004", "O0004", "", DeliveryStatus::Cancelled),
        makeDelivery("D0005", "O0005", "U0003", DeliveryStatus::Assigned),
    };

    const auto available = getAvailableOrdersForDriver(orders, deliveries);
    ASSERT_EQ(available.size(), 1u);
    EXPECT_EQ(available[0].orderId, "O0002");
}

TEST(DriverTest, AcceptDeliveryValidatesPreconditionsAndPreventsDoubleAccept) {
    Order order = makeOrder("O0001", OrderStatus::Preparing);
    Delivery delivery = makeDelivery("D0001", "O0001");
    Delivery wrongDelivery = makeDelivery("D0002", "O0002");
    std::string errMsg;

    EXPECT_FALSE(acceptDelivery("", order, delivery, errMsg));
    EXPECT_FALSE(acceptDelivery("U0003", order, wrongDelivery, errMsg));
    EXPECT_FALSE(acceptDelivery("U0003", order, delivery, errMsg));

    order.status = OrderStatus::WaitingDriver;
    ASSERT_TRUE(acceptDelivery("U0003", order, delivery, errMsg)) << errMsg;
    EXPECT_EQ(order.status, OrderStatus::AcceptedByDriver);
    EXPECT_EQ(delivery.driverId, "U0003");
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Assigned);

    // Another driver cannot accept an already assigned order.
    EXPECT_FALSE(acceptDelivery("U0004", order, delivery, errMsg));
    EXPECT_EQ(delivery.driverId, "U0003");
}

TEST(DriverTest, ProgressEnforcesStrictOrderAndDriverOwnership) {
    Order order = makeOrder("O0001", OrderStatus::WaitingDriver);
    Delivery delivery = makeDelivery("D0001", "O0001");
    std::string errMsg;

    ASSERT_TRUE(acceptDelivery("U0003", order, delivery, errMsg));

    // Cannot skip PickedUp or Delivered, and another driver cannot update.
    EXPECT_FALSE(updateDeliveryProgress("U0004", DeliveryStatus::PickedUp, order, delivery, errMsg));
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, order, delivery, errMsg));
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, order, delivery, errMsg));
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Assigned, order, delivery, errMsg));
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Cancelled, order, delivery, errMsg));

    // Step 1: PickedUp
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, order, delivery, errMsg)) << errMsg;
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::PickedUp);
    EXPECT_EQ(order.status, OrderStatus::AcceptedByDriver);
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, order, delivery, errMsg));
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, order, delivery, errMsg));

    // Step 2: Delivering
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, order, delivery, errMsg)) << errMsg;
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Delivering);
    EXPECT_EQ(order.status, OrderStatus::Delivering);
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, order, delivery, errMsg));

    // Step 3: Delivered
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, order, delivery, errMsg)) << errMsg;
    EXPECT_EQ(delivery.deliveryStatus, DeliveryStatus::Delivered);
    EXPECT_EQ(order.status, OrderStatus::Completed);
    EXPECT_FALSE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, order, delivery, errMsg));
}

TEST(DriverTest, GetDeliveriesByDriverReturnsOnlyOwnedTasks) {
    const std::vector<Delivery> deliveries = {
        makeDelivery("D0001", "O0001", "U0003", DeliveryStatus::Assigned),
        makeDelivery("D0002", "O0002", "U0004", DeliveryStatus::Delivering),
        makeDelivery("D0003", "O0003", "U0003", DeliveryStatus::Delivered),
        makeDelivery("D0004", "O0004", "", DeliveryStatus::Assigned),
    };

    const auto mine = getDeliveriesByDriver(deliveries, "U0003");
    ASSERT_EQ(mine.size(), 2u);
    EXPECT_EQ(mine[0].deliveryId, "D0001");
    EXPECT_EQ(mine[1].deliveryId, "D0003");
}

TEST(DriverTest, EndToEndLifecycleWithStorageRoundTrip) {
    const Product product{"P0001", "S0001", "排骨飯", 130, true};
    Cart cart;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    Order created;
    std::string errMsg;

    ASSERT_TRUE(addToCart(cart, product, 2, "加辣", errMsg)) << errMsg;
    ASSERT_TRUE(checkoutCart("U0001", cart, orders, deliveries, created, errMsg)) << errMsg;
    ASSERT_EQ(orders.size(), 1u);
    ASSERT_EQ(deliveries.size(), 1u);

    ASSERT_TRUE(acceptOrder(orders[0], errMsg)) << errMsg;
    ASSERT_TRUE(markReadyForDriver(orders[0], errMsg)) << errMsg;
    ASSERT_EQ(getAvailableOrdersForDriver(orders, deliveries).size(), 1u);

    ASSERT_TRUE(acceptDelivery("U0003", orders[0], deliveries[0], errMsg)) << errMsg;
    EXPECT_TRUE(getAvailableOrdersForDriver(orders, deliveries).empty());
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::PickedUp, orders[0], deliveries[0], errMsg)) << errMsg;
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivering, orders[0], deliveries[0], errMsg)) << errMsg;
    ASSERT_TRUE(updateDeliveryProgress("U0003", DeliveryStatus::Delivered, orders[0], deliveries[0], errMsg)) << errMsg;

    EXPECT_EQ(orders[0].status, OrderStatus::Completed);
    EXPECT_EQ(deliveries[0].deliveryStatus, DeliveryStatus::Delivered);

    const auto dir = std::filesystem::temp_directory_path() / "cpl_driver_e2e_test";
    std::filesystem::remove_all(dir);
    const Storage storage({dir / "users.txt", dir / "shops.txt", dir / "products.txt", dir / "orders.txt"});
    ASSERT_TRUE(storage.saveOrders(orders, deliveries, errMsg)) << errMsg;

    std::vector<Order> loadedOrders;
    std::vector<Delivery> loadedDeliveries;
    ASSERT_TRUE(storage.loadOrders(loadedOrders, loadedDeliveries, errMsg)) << errMsg;
    ASSERT_EQ(loadedOrders.size(), 1u);
    ASSERT_EQ(loadedDeliveries.size(), 1u);
    EXPECT_EQ(loadedOrders[0].status, OrderStatus::Completed);
    EXPECT_EQ(loadedDeliveries[0].driverId, "U0003");
    EXPECT_EQ(loadedDeliveries[0].deliveryStatus, DeliveryStatus::Delivered);

    std::filesystem::remove_all(dir);
}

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

} // namespace
} // namespace cpl::food
