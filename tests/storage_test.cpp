#include "storage/storage.hpp"

#include <gtest/gtest.h>

#include <fstream>

using namespace cpl::food;

namespace {

StoragePaths tempPaths() {
    const auto dir = std::filesystem::temp_directory_path() / ("cpl_storage_test_" + std::string(
        ::testing::UnitTest::GetInstance()->current_test_info()->name()));
    std::filesystem::remove_all(dir);
    return {dir / "users.txt", dir / "shops.txt", dir / "products.txt", dir / "orders.txt"};
}

} // namespace

TEST(StorageFileTest, MissingFileLoadsEmpty) {
    const Storage storage(tempPaths());
    std::vector<User> users;
    std::string err;
    EXPECT_TRUE(storage.loadUsers(users, err));
    EXPECT_TRUE(users.empty());
}

TEST(StorageFileTest, RoundTripAndOverwrite) {
    const Storage storage(tempPaths());
    std::string err;
    const std::string odd = "a|b;c^d\\e\nf";

    std::vector<User> users;
    ASSERT_TRUE(storage.saveUsers({{"U0001", "old", "x", Role::Buyer}}, err));
    ASSERT_TRUE(storage.saveUsers({{"U0002", odd, "", Role::Driver}}, err));
    ASSERT_TRUE(storage.loadUsers(users, err)) << err;
    ASSERT_EQ(users.size(), 1u);
    EXPECT_EQ(users[0].username, odd);
    EXPECT_EQ(users[0].role, Role::Driver);

    std::vector<Shop> shops;
    ASSERT_TRUE(storage.saveShops({{"S0001", "U0002", "牛肉麵", odd, false, odd}}, err));
    ASSERT_TRUE(storage.loadShops(shops, err)) << err;
    EXPECT_EQ(shops.at(0).address, odd);
    EXPECT_FALSE(shops.at(0).isOpen);
    EXPECT_EQ(shops.at(0).category, odd);

    std::vector<Product> products;
    ASSERT_TRUE(storage.saveProducts({{"P0001", "S0001", odd, 150, true, odd, true, 2, odd}}, err));
    ASSERT_TRUE(storage.loadProducts(products, err)) << err;
    EXPECT_EQ(products.at(0).name, odd);
    EXPECT_EQ(products.at(0).price, 150);
    EXPECT_EQ(products.at(0).category, odd);
    EXPECT_TRUE(products.at(0).isVegetarian);
    EXPECT_EQ(products.at(0).spicyLevel, 2);
    EXPECT_EQ(products.at(0).allergens, odd);

    Order first{"O0001", "U0001", "S0001", 300, OrderStatus::AcceptedByDriver, "2026-12-07 21:00",
                {{"P0001", odd, 2, 150, odd}, {"P0002", "湯", 1, 0, ""}}};
    Order second{"O0002", "U0001", "S0001", 0, OrderStatus::Cancelled, "", {}};
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    ASSERT_TRUE(storage.saveOrders({first, second}, {{"D0001", "O0001", "U0003", DeliveryStatus::Assigned}}, err));
    ASSERT_TRUE(storage.loadOrders(orders, deliveries, err)) << err;
    ASSERT_EQ(orders.size(), 2u);
    ASSERT_EQ(orders[0].items.size(), 2u);
    EXPECT_EQ(orders[0].items[0].note, odd);
    EXPECT_TRUE(orders[1].items.empty());
    ASSERT_EQ(deliveries.size(), 1u);
    EXPECT_EQ(deliveries[0].orderId, "O0001");
}

TEST(StorageFileTest, CorruptLineFails) {
    const auto paths = tempPaths();
    const Storage storage(paths);
    ASSERT_TRUE(storage.ensureDataDir());
    std::ofstream(paths.productsFile) << "P0001|S0001|x|abc|1\n";
    std::vector<Product> products;
    std::string err;
    EXPECT_FALSE(storage.loadProducts(products, err));
    EXPECT_FALSE(err.empty());
}

TEST(StorageFileTest, ReadsCatalogWithoutMetadata) {
    const auto paths = tempPaths();
    const Storage storage(paths);
    ASSERT_TRUE(storage.ensureDataDir());
    std::ofstream(paths.shopsFile) << "S0001|U0002|Test Shop|Test Address|1\n";
    std::ofstream(paths.productsFile) << "P0001|S0001|Test Dish|120|1\n";

    std::vector<Shop> shops;
    std::vector<Product> products;
    std::string error;
    ASSERT_TRUE(storage.loadShops(shops, error)) << error;
    ASSERT_TRUE(storage.loadProducts(products, error)) << error;
    ASSERT_EQ(shops.size(), 1u);
    ASSERT_EQ(products.size(), 1u);
    EXPECT_EQ(products[0].shopId, shops[0].shopId);
    EXPECT_EQ(products[0].price, 120);
    EXPECT_TRUE(shops[0].category.empty());
    EXPECT_TRUE(products[0].allergens.empty());
}

TEST(StorageFileTest, KeepsMapLocationsAndReadsFilesFromBeforeTheMap) {
    const auto paths = tempPaths();
    const Storage storage(paths);
    std::string err;
    const std::vector<Shop> shops{{"S0001", "U0002", "Shop", "Address", true, "麵食", 25.013444, 121.53534}};
    const std::vector<Order> orders{{"O0001", "U0001", "S0001", 100, OrderStatus::PendingSeller, "", {},
                                     "總圖|側門", 25.01755, 121.5407}};
    const std::vector<Delivery> deliveries{{"D0001", "O0001", "", DeliveryStatus::Assigned}};
    ASSERT_TRUE(storage.saveShops(shops, err)) << err;
    ASSERT_TRUE(storage.saveOrders(orders, deliveries, err)) << err;

    std::vector<Shop> loadedShops;
    std::vector<Order> loadedOrders;
    std::vector<Delivery> loadedDeliveries;
    ASSERT_TRUE(storage.loadShops(loadedShops, err)) << err;
    ASSERT_TRUE(storage.loadOrders(loadedOrders, loadedDeliveries, err)) << err;
    EXPECT_DOUBLE_EQ(loadedShops.at(0).lat, 25.013444);
    EXPECT_DOUBLE_EQ(loadedShops.at(0).lng, 121.53534);
    EXPECT_EQ(loadedOrders.at(0).destination, "總圖|側門");
    EXPECT_DOUBLE_EQ(loadedOrders.at(0).destinationLng, 121.5407);

    std::ofstream(paths.shopsFile) << "S0001|U0002|Shop|Address|1|麵食\n";
    std::ofstream(paths.ordersFile) << "O0001|U0001|S0001|100|PendingSeller||D0001||Assigned|\n";
    ASSERT_TRUE(storage.loadShops(loadedShops, err)) << err;
    ASSERT_TRUE(storage.loadOrders(loadedOrders, loadedDeliveries, err)) << err;
    EXPECT_EQ(loadedShops.at(0).lat, 0);
    EXPECT_TRUE(loadedOrders.at(0).destination.empty());

    for (const std::string lat : {"", "abc", "25.0x", "nan", "91"}) {
        std::ofstream(paths.shopsFile) << "S0001|U0002|Shop|Address|1|麵食|" << lat << "|121.5\n";
        EXPECT_FALSE(storage.loadShops(loadedShops, err)) << lat;
    }
}

TEST(StorageFileTest, SaveOrdersRejectsDuplicateOrderIds) {
    const Storage storage(tempPaths());
    std::string err;
    const Order a{"O0001", "U0001", "S0001", 100, OrderStatus::Cancelled, "2026-12-22 12:00", {}};
    const Order b{"O0001", "U0002", "S0001", 200, OrderStatus::Cancelled, "2026-12-22 12:05", {}};
    EXPECT_FALSE(storage.saveOrders({a, b}, {}, err));
    EXPECT_FALSE(err.empty());

    const Order emptyId{"", "U0001", "S0001", 100, OrderStatus::Cancelled, "2026-12-22 12:00", {}};
    err.clear();
    EXPECT_FALSE(storage.saveOrders({emptyId}, {}, err));
    EXPECT_FALSE(err.empty());
}

TEST(StorageFileTest, LoadRejectsNegativeOrderTotalUnitPriceAndSpicyLevel) {
    const auto paths = tempPaths();
    const Storage storage(paths);
    ASSERT_TRUE(storage.ensureDataDir());

    std::string err;
    std::vector<Product> products;
    std::ofstream(paths.productsFile) << "P0001|S0001|Dish|100|1|飯|0|-1|soy\n";
    EXPECT_FALSE(storage.loadProducts(products, err));
    EXPECT_FALSE(err.empty());

    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    err.clear();
    std::ofstream(paths.ordersFile) << "O0001|U0001|S0001|-50|PendingSeller|2026-12-22 12:00||||\n";
    EXPECT_FALSE(storage.loadOrders(orders, deliveries, err));
    EXPECT_FALSE(err.empty());

    err.clear();
    std::ofstream(paths.ordersFile) << "O0001|U0001|S0001|100|PendingSeller|2026-12-22 12:00||||P0001^Dish^1^-10^\n";
    EXPECT_FALSE(storage.loadOrders(orders, deliveries, err));
    EXPECT_FALSE(err.empty());
}

TEST(StorageFileTest, NextIdIgnoresNegativeSuffixAndGuardsOverflow) {
    EXPECT_EQ(Storage::nextId("P", {"P-1", "P-99", "P0003"}), "P0004");
    EXPECT_EQ(Storage::nextId("P", {"P-1"}), "P0001");
    EXPECT_EQ(Storage::nextId("P", {"P9223372036854775807", "P0001"}), "P0002");
}

TEST(StorageFileTest, FailedWriteLeavesNoTempFile) {
    const auto paths = tempPaths();
    const Storage storage(paths);
    ASSERT_TRUE(storage.ensureDataDir());
    // Turning the destination file path into a directory forces rename/copy_file to fail.
    std::filesystem::create_directory(paths.productsFile);
    std::string err;
    EXPECT_FALSE(storage.saveProducts({{"P0001", "S0001", "Dish", 100, true}}, err));
    EXPECT_FALSE(err.empty());
    std::filesystem::path tempPath = paths.productsFile;
    tempPath += ".tmp";
    EXPECT_FALSE(std::filesystem::exists(tempPath));
    std::filesystem::remove_all(paths.productsFile.parent_path());
}


TEST(StorageFileTest, RejectsOrdersWithMissingOrMismatchedDelivery) {
    const auto paths = tempPaths();
    const Storage storage(paths);
    ASSERT_TRUE(storage.ensureDataDir());
    const Order waiting{"O0001", "U0001", "S0001", 100, OrderStatus::WaitingDriver, "", {}};
    std::string err;
    EXPECT_FALSE(storage.saveOrders({waiting}, {}, err));
    EXPECT_FALSE(storage.saveOrders({waiting}, {{"D0001", waiting.orderId, "U0003",
                                                 DeliveryStatus::Delivered}}, err));

    for (const auto* record : {"O0001|U0001|S0001|100|WaitingDriver|||||\n",
                               "O0001|U0001|S0001|100|WaitingDriver||D0001|U0003|Delivered|\n"}) {
        std::ofstream(paths.ordersFile) << record;
        std::vector<Order> orders;
        std::vector<Delivery> deliveries;
        EXPECT_FALSE(storage.loadOrders(orders, deliveries, err));
        EXPECT_TRUE(orders.empty());
        EXPECT_TRUE(deliveries.empty());
    }
}
