#pragma once

#include "domain/common.hpp"

#include <filesystem>
#include <vector>

namespace cpl::food {

void loadSeedCatalog(std::vector<Shop>& outShops,
                     std::vector<Product>& outProducts,
                     const std::filesystem::path& exePath);

} // namespace cpl::food
