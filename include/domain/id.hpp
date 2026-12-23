#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace cpl::food {

std::string nextId(std::string_view prefix, const std::vector<std::string>& existingIds);

} // namespace cpl::food
