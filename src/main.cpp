#include "catalog.hpp"
#include "storage.hpp"
#include "ui.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char* argv[]) {
    using namespace cpl::food;

    const StoragePaths paths;
    const Storage storage(paths);
    std::vector<User> users;
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::map<std::string, BuyerPreferences> buyerPreferences;

    std::string error;
    if (!storage.loadUsers(users, error) ||
        !storage.loadShops(shops, error) ||
        !storage.loadProducts(products, error) ||
        !storage.loadOrders(orders, deliveries, error)) {
        std::cerr << "載入資料失敗：" << error << '\n';
        return 1;
    }

    std::error_code ec;
    const auto missing = [&](const std::filesystem::path& path) {
        const bool exists = std::filesystem::exists(path, ec);
        if (ec) {
            error = path.string() + "：" + ec.message();
        }
        return !exists && !ec;
    };
    const bool seedUsers = missing(paths.usersFile);
    const bool seedShops = missing(paths.shopsFile);
    const bool seedProducts = missing(paths.productsFile);
    if (!error.empty()) {
        std::cerr << "載入資料失敗：" << error << '\n';
        return 1;
    }

    if (seedUsers) {
        users = {
            {"U0001", "buyer", "1234", Role::Buyer},
            {"U0002", "seller", "1234", Role::Seller},
            {"U0003", "driver", "1234", Role::Driver},
        };
    }

    if (seedShops || seedProducts) {
        const std::filesystem::path exePath = argc > 0 ? argv[0] : "";
        std::vector<Shop> seedShopList;
        std::vector<Product> seedProductList;
        loadSeedCatalog(seedShopList, seedProductList, exePath);
        if (seedProducts) {
            // A previous save may have written shops before it could write products.
            if (!seedShops) {
                std::erase_if(seedProductList, [&](const Product& product) {
                    const auto seedShop = std::ranges::find(seedShopList, product.shopId, &Shop::shopId);
                    const auto shop = std::ranges::find(shops, product.shopId, &Shop::shopId);
                    return shop == shops.end() || shop->name != seedShop->name;
                });
            }
            products = std::move(seedProductList);
        }
        if (seedShops) {
            shops = std::move(seedShopList);
        }
    }

    const auto saveChanges = [&](std::string& saveError) {
        return storage.saveUsers(users, saveError) &&
               storage.saveShops(shops, saveError) &&
               storage.saveProducts(products, saveError) &&
               storage.saveOrders(orders, deliveries, saveError);
    };
    return runMainMenu(users, shops, products, orders, deliveries, buyerPreferences, saveChanges) ? 0 : 1;
}
