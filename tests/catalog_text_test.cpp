#include "storage/catalog.hpp"
#include "text.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

using namespace cpl::food;

namespace {

struct ScopedTempDir {
    std::filesystem::path dir;
    std::filesystem::path prevCwd;

    explicit ScopedTempDir(const std::string& tag)
        : dir(std::filesystem::temp_directory_path() / ("cpl_catalog_text_test_" + tag)),
          prevCwd(std::filesystem::current_path()) {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir / "data" / "raw", ec);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        std::filesystem::current_path(prevCwd, ec);
        std::filesystem::remove_all(dir, ec);
    }
};

} // namespace

TEST(TextTest, StripCrRemovesCrAndBom) {
    EXPECT_EQ(text::stripCr("hello\r"), "hello");
    EXPECT_EQ(text::stripCr("\xEF\xBB\xBFhello"), "hello");
    EXPECT_EQ(text::stripCr("\xEF\xBB\xBFhello\r"), "hello");
    EXPECT_EQ(text::stripCr("招牌滷肉飯"), "招牌滷肉飯");
    EXPECT_EQ(text::stripCr(""), "");
}

TEST(TextTest, TrimWhitespace) {
    EXPECT_EQ(text::trim("  hello world \t\n "), "hello world");
    EXPECT_EQ(text::trim("   \t  "), "");
    EXPECT_EQ(text::trim(""), "");
}

TEST(TextTest, ParseIntValidAndInvalid) {
    int out = 0;
    EXPECT_TRUE(text::parseInt("42", out));
    EXPECT_EQ(out, 42);
    EXPECT_TRUE(text::parseInt("-7", out));
    EXPECT_EQ(out, -7);
    EXPECT_FALSE(text::parseInt("", out));
    EXPECT_FALSE(text::parseInt("12abc", out));
    EXPECT_FALSE(text::parseInt("99999999999999999999", out));
    EXPECT_FALSE(text::parseInt(std::to_string(static_cast<long long>(std::numeric_limits<int>::max()) + 1LL), out));
}

TEST(CatalogTest, ParsesQuotedCsvAndSkipsMalformedRows) {
    ScopedTempDir tmp("quoted_csv");
    {
        std::ofstream sf(tmp.dir / "data" / "raw" / "shops.csv", std::ios::binary);
        sf << "\xEF\xBB\xBFname,address,lat,lng,category\r\n"
           << "\"Shop, \"\"One\"\"\",\"Addr, 1\",25.0,121.5,便當\r\n";
    }
    {
        std::ofstream pf(tmp.dir / "data" / "raw" / "products.csv", std::ios::binary);
        pf << "\xEF\xBB\xBFshop_name,name,price,vegetarian,spicy,allergens\r\n"
           << "\"Shop, \"\"One\"\"\",\"Dish, A\",120,yes,2,\"soy, wheat\"\r\n"
           << "\"Shop, \"\"One\"\"\",BadPrice,abc,0,\r\n"
           << "\"Shop, \"\"One\"\"\",ZeroPrice,0,0,\r\n"
           << "Unknown Shop,Ghost,90,no,0,\r\n";
    }

    std::filesystem::current_path(tmp.dir);
    std::vector<Shop> shops;
    std::vector<Product> products;
    loadSeedCatalog(shops, products, tmp.dir / "dummy.exe");

    ASSERT_EQ(shops.size(), 1u);
    EXPECT_EQ(shops[0].shopId, "S0001");
    EXPECT_EQ(shops[0].name, "Shop, \"One\"");
    EXPECT_EQ(shops[0].address, "Addr, 1");
    EXPECT_EQ(shops[0].category, "便當");

    ASSERT_EQ(products.size(), 1u);
    EXPECT_EQ(products[0].productId, "P0001");
    EXPECT_EQ(products[0].shopId, "S0001");
    EXPECT_EQ(products[0].name, "Dish, A");
    EXPECT_EQ(products[0].price, 120);
    EXPECT_TRUE(products[0].isVegetarian);
    EXPECT_EQ(products[0].spicyLevel, 2);
    EXPECT_EQ(products[0].allergens, "soy, wheat");
}

TEST(CatalogTest, FallsBackWhenMissingOrEmpty) {
    ScopedTempDir tmp("fallback");
    std::filesystem::remove_all(tmp.dir / "data");
    std::filesystem::current_path(tmp.dir);

    std::vector<Shop> shops;
    std::vector<Product> products;
    loadSeedCatalog(shops, products, tmp.dir / "dummy.exe");
    ASSERT_FALSE(shops.empty());
    ASSERT_FALSE(products.empty());
    EXPECT_EQ(shops[0].shopId, "S0001");

    std::filesystem::create_directories(tmp.dir / "data" / "raw");
    std::ofstream(tmp.dir / "data" / "raw" / "shops.csv") << "name,address,lat,lng,category\n";
    std::ofstream(tmp.dir / "data" / "raw" / "products.csv") << "shop_name,name,price,vegetarian,spicy,allergens\n";

    std::vector<Shop> emptyShops;
    std::vector<Product> emptyProducts;
    loadSeedCatalog(emptyShops, emptyProducts, tmp.dir / "dummy.exe");
    ASSERT_FALSE(emptyShops.empty());
    ASSERT_FALSE(emptyProducts.empty());
    EXPECT_EQ(emptyShops[0].shopId, "S0001");
}
