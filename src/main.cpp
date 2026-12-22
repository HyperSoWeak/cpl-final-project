#include "common.hpp"
#include "storage.hpp"
#include "ui.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[]) {
    using namespace cpl::food;

    Storage storage;
    const std::filesystem::path exePath = argc > 0 ? argv[0] : "";

    std::string errMsg;

    std::vector<User> users;
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    if (!storage.loadUsers(users, errMsg) || !storage.loadShops(shops, errMsg) ||
        !storage.loadProducts(products, errMsg) || !storage.loadOrders(orders, deliveries, errMsg)) {
        std::cerr << "載入資料失敗：" << errMsg << '\n';
        return 1;
    }

    if (users.empty()) {
        users = {
            {"U0001", "buyer", "1234", Role::Buyer},
            {"U0002", "seller", "1234", Role::Seller},
            {"U0003", "driver", "1234", Role::Driver},
        };
    }
    if (shops.empty() && products.empty()) {
        loadSeedCatalog(shops, products, exePath);
    } else {
        loadSeedMetadataOnly(shops, products, exePath);
    }

    runMainMenu(users, shops, products, orders, deliveries);

    saveAllData(storage, users, shops, products, orders, deliveries, errMsg);
    return 0;
}
