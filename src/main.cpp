#include "common.hpp"
#include "storage.hpp"
#include "ui.hpp"

#include <string>
#include <vector>

int main() {
    using namespace cpl::food;

    Storage storage;
    storage.ensureDataDir();

    std::string errMsg;

    std::vector<User> users;
    if (!storage.loadUsers(users, errMsg) || users.empty()) {
        users = {
            {"U0001", "buyer",  "1234", Role::Buyer},
            {"U0002", "seller", "1234", Role::Seller},
            {"U0003", "driver", "1234", Role::Driver},
        };
        storage.saveUsers(users, errMsg);
    }

    std::vector<Shop> shops;
    std::vector<Product> products;
    std::string shopErr;
    std::string prodErr;
    const bool loadedShops = storage.loadShops(shops, shopErr) && !shops.empty();
    const bool loadedProducts = storage.loadProducts(products, prodErr) && !products.empty();
    if (!loadedShops || !loadedProducts) {
        loadSeedCatalog(shops, products);
        storage.saveShops(shops, errMsg);
        storage.saveProducts(products, errMsg);
    } else {
        loadSeedMetadataOnly(shops, products);
    }

    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    if (!storage.loadOrders(orders, deliveries, errMsg)) {
        orders.clear();
        deliveries.clear();
    }

    runMainMenu(users, shops, products, orders, deliveries);

    saveAllData(storage, users, shops, products, orders, deliveries, errMsg);
    return 0;
}
