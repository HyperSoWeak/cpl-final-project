#include "common.hpp"
#include "ui.hpp"

#include <vector>

int main() {
    using namespace cpl::food;

    std::vector<User> users = {
        {"U0001", "buyer",  "1234", Role::Buyer},
        {"U0002", "seller", "1234", Role::Seller},
        {"U0003", "driver", "1234", Role::Driver},
    };
    std::vector<Shop> shops;
    std::vector<Product> products;
    loadSeedCatalog(shops, products);

    std::vector<Order> orders;
    std::vector<Delivery> deliveries;

    runMainMenu(users, shops, products, orders, deliveries);
    return 0;
}
