#include "storage.hpp"

#include <algorithm>
#include <charconv>
#include <iomanip>
#include <sstream>

namespace cpl::food {

std::string Storage::nextId(const std::string& prefix, const std::vector<std::string>& existingIds) {
    long long maxNum = 0;
    for (const auto& id : existingIds) {
        if (!id.starts_with(prefix) || id.size() == prefix.size()) {
            continue;
        }
        const char* first = id.data() + prefix.size();
        const char* last = id.data() + id.size();
        long long value = 0;
        const auto [ptr, ec] = std::from_chars(first, last, value);
        // Only accept IDs whose suffix is entirely digits, e.g. "P0012".
        if (ec == std::errc{} && ptr == last) {
            maxNum = std::max(maxNum, value);
        }
    }

    std::ostringstream oss;
    oss << prefix << std::setw(4) << std::setfill('0') << (maxNum + 1);
    return oss.str();
}

} // namespace cpl::food
