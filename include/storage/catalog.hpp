#pragma once

#include "domain/common.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace cpl::food {

// Looks for data/raw/<filename> near the working directory and the executable.
// Returns an empty path when it is not there.
std::filesystem::path findRawDataFile(const std::string& filename, const std::filesystem::path& exePath);

void loadSeedCatalog(std::vector<Shop>& outShops,
                     std::vector<Product>& outProducts,
                     const std::filesystem::path& exePath);

} // namespace cpl::food
