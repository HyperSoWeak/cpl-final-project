#pragma once

#include "domain/buyer.hpp"

#include <filesystem>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace cpl::food {

struct StoragePaths;

struct ApplicationState {
    std::vector<User> users;
    std::vector<Shop> shops;
    std::vector<Product> products;
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::map<std::string, BuyerPreferences> buyerPreferences;
    std::vector<std::string> defaultShopIds;
};

int runApplication(std::istream& input, std::ostream& output, std::ostream& errors,
                   const std::filesystem::path& executablePath, const StoragePaths& paths);

} // namespace cpl::food
