#include "common.hpp"
#include "ui.hpp"

#include <filesystem>
#include <vector>

int main(int argc, char* argv[]) {
    using namespace cpl::food;

    std::vector<User> users = {
        {"U0001", "buyer",  "1234", Role::Buyer},
        {"U0002", "seller", "1234", Role::Seller},
        {"U0003", "driver", "1234", Role::Driver},
    };
    std::vector<Shop> shops;
    std::vector<Product> products;

    const std::filesystem::path exePath =
        (argc > 0 && argv != nullptr && argv[0] != nullptr)
            ? std::filesystem::path(argv[0])
            : std::filesystem::path{};
    loadSeedCatalog(shops, products, exePath);

    std::vector<Order> orders;
    std::vector<Delivery> deliveries;

    runMainMenu(users, shops, products, orders, deliveries);
    return 0;
}
