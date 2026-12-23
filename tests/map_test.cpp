#include "storage/catalog.hpp"
#include "storage/storage.hpp"
#include "ui/map.hpp"
#include "ui/map_view.hpp"
#include "ui/menu.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>

namespace cpl::food {
namespace {

// Uses the real map from the repository, and turns it off again so other tests keep the text menus.
class MapTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto path = findRawDataFile("ntu_map.txt", {});
        if (path.empty()) {
            GTEST_SKIP() << "Run from the repository or its build directory";
        }
        ui::setMapFile(path);
        ui::mapFrameDelay() = std::chrono::milliseconds{0};
        ASSERT_TRUE(ui::mapReady());
    }
    void TearDown() override { ui::setMapFile({}); }
};

TEST_F(MapTest, SeedCatalogHasFiveShopsPerAreaOnTheMap) {
    std::vector<Shop> shops;
    std::vector<Product> products;
    loadSeedCatalog(shops, products, {});

    ASSERT_EQ(shops.size(), 15u);
    for (const auto& shop : shops) {
        EXPECT_TRUE(ui::isOnMap(shop.lat, shop.lng)) << shop.name;
        EXPECT_FALSE(shop.address.empty()) << shop.name;
        EXPECT_GE(std::ranges::count(products, shop.shopId, &Product::shopId), 6) << shop.name;
    }
}

TEST_F(MapTest, RouteFollowsStreetsBetweenShopAndDestination) {
    const auto map = ui::loadMapFeatures(findRawDataFile("ntu_map.txt", {}));
    const ui::Geo from{25.020236, 121.533764};
    const ui::Geo to{25.01755, 121.54070};
    const auto path = ui::findRoute(map, from, to);

    ASSERT_GT(path.size(), 5u);
    EXPECT_LT(ui::metersBetween(path.front(), from), 1);
    EXPECT_LT(ui::metersBetween(path.back(), to), 1);
    double total = 0;
    for (std::size_t i = 1; i < path.size(); ++i) {
        total += ui::metersBetween(path[i - 1], path[i]);
    }
    EXPECT_GT(total, ui::metersBetween(from, to));
    EXPECT_LT(total, 2 * ui::metersBetween(from, to));
}

TEST_F(MapTest, MapUsesOnlySolidBlocks) {
    const auto map = ui::loadMapFeatures(findRawDataFile("ntu_map.txt", {}));
    for (const double metersPerDot : {13.5, 4.8}) {
        const ui::MapView view(map, 93, 26, {25.0190, 121.5375}, metersPerDot);
        for (int row = 0; row < view.rows(); ++row) {
            for (int col = 0; col < view.cols(); ++col) {
                const char32_t c = view.cell(col, row).ch;
                ASSERT_TRUE(c == U' ' || (c >= 0x2580 && c <= 0x259F)) << "cell " << col << ", " << row;
            }
        }
    }
}

TEST_F(MapTest, BuyerPicksShopAndDestinationThenReusesTheLastOne) {
    const User buyer{"U0001", "buyer", "1234", Role::Buyer};
    BuyerPreferences preferences{};
    std::vector<Shop> shops{{"S0001", "U0002", "Test Shop", "", true, "", 25.020236, 121.533764}};
    std::vector<Product> products{{"P0001", "S0001", "Dish", 100, true}};
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    // Zoom, move, resize and open the list before choosing. Cancel one checkout and keep the cart.
    std::istringstream input("z\nn\ndds\n+\n-\n-\n+\nz\nl\nl\n99\n1\na 1\nc\nb\nc\n9\n2\na 1\nc\n\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runBuyerMenu(input, output, buyer, preferences, shops, products, orders, deliveries));

    ASSERT_EQ(orders.size(), 2u);
    EXPECT_EQ(orders[0].destination, "總圖");
    EXPECT_EQ(orders[1].destination, "總圖");
    EXPECT_TRUE(ui::isOnMap(orders[1].destinationLat, orders[1].destinationLng));
    EXPECT_NE(output.str().find("OpenStreetMap"), std::string::npos);
}

TEST_F(MapTest, SellerPlacesNewShopOnTheMap) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::istringstream input("1\nNew Shop\n\nMeal\nZ9\nB2\nb\nB2\nc2\nddw\ny\nq\n");
    std::ostringstream output;

    EXPECT_TRUE(runSellerMenu(input, output, seller, shops, products, orders, deliveries));

    ASSERT_EQ(shops.size(), 1u);
    EXPECT_TRUE(ui::isOnMap(shops[0].lat, shops[0].lng));
    EXPECT_FALSE(shops[0].address.empty());
}

TEST_F(MapTest, QuitKeyCancelsNewShopInsteadOfNamingIt) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::istringstream input("1\nq\nq\n");
    std::ostringstream output;

    runSellerMenu(input, output, seller, shops, products, orders, deliveries);

    EXPECT_TRUE(shops.empty());
}

TEST_F(MapTest, SellerCanSkipThePlaceAndEndOfInputStopsEveryStep) {
    User seller{"U0002", "seller", "1234", Role::Seller};
    for (const std::string steps : {"b\nq\n", "", "B2\n", "B2\nC2\n", "B2\nC2\ny"}) {
        std::vector<Shop> shops;
        std::vector<Product> products;
        std::vector<Order> orders;
        std::vector<Delivery> deliveries;
        std::istringstream input("1\nNew Shop\n\nMeal\n" + steps);
        std::ostringstream output;
        runSellerMenu(input, output, seller, shops, products, orders, deliveries);
        EXPECT_EQ(shops.size(), 1u);
    }
}

TEST_F(MapTest, DriverWatchesTheRideBeforeHandingOver) {
    const User driver{"U0003", "driver", "1234", Role::Driver};
    const std::vector<Shop> shops{{"S0001", "U0002", "Test Shop", "", true, "", 25.020236, 121.533764}};
    std::vector<Order> orders{{"O0001", "U0001", "S0001", 100, OrderStatus::WaitingDriver, "", {},
                               "總圖", 25.01755, 121.54070}};
    std::vector<Delivery> deliveries{{"D0001", "O0001", "", DeliveryStatus::Assigned}};
    std::istringstream input("a 1\nn 1\nn 1\n\nn 1\nq\n");
    std::ostringstream output;

    runDriverMenu(input, output, driver, shops, orders, deliveries);

    const auto screen = output.str();
    EXPECT_LT(screen.find("外送中…"), screen.find("到了！把餐點交給買家吧"));
    EXPECT_NE(screen.find("已經到「總圖」"), std::string::npos);
    EXPECT_EQ(orders[0].status, OrderStatus::Completed);
}

TEST(MapViewTest, SlantedEdgesAreSmoothAndPlainAreasStayPlain) {
    const std::vector<ui::MapFeature> map{{"major", "-", {{{25.0150, 121.5330}, {25.0230, 121.5420}}}}};
    const ui::MapView view(map, 40, 20, {25.0190, 121.5375}, 4.8);
    const ui::Rgb ground = view.cell(39, 10).bg;
    const ui::Rgb road = view.cell(20, 10).bg;
    EXPECT_NE(ground, road);
    int plain = 0;
    int blended = 0;
    for (int row = 0; row < view.rows(); ++row) {
        for (int col = 0; col < view.cols(); ++col) {
            const auto& cell = view.cell(col, row);
            plain += cell.fg == ground && cell.bg == ground;
            for (const ui::Rgb color : {cell.fg, cell.bg}) {
                blended += color.r > ground.r && color.r < road.r;
            }
        }
    }
    EXPECT_GT(plain, view.cols() * view.rows() / 2);
    EXPECT_GT(blended, 10);
}

TEST(MapFileTest, DamagedMapIsIgnored) {
    const auto path = std::filesystem::path(::testing::TempDir()) / "damaged_map.txt";
    for (const std::string content : {"", "# header\nminor - 1 3 25.0 121.5 25.1", "# header\ncampus - 1 x"}) {
        std::ofstream(path) << content;
        EXPECT_TRUE(ui::loadMapFeatures(path).empty()) << content;
    }
    std::filesystem::remove(path);
}

} // namespace
} // namespace cpl::food
