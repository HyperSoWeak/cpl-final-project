#include "domain/id.hpp"

#include <charconv>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace cpl::food {

std::string nextId(std::string_view prefix, const std::vector<std::string>& existingIds) {
    std::set<long long> used;
    for (const auto& id : existingIds) {
        if (!id.starts_with(prefix) || id.size() == prefix.size()) {
            continue;
        }
        const char* first = id.data() + prefix.size();
        const char* last = id.data() + id.size();
        long long suffix = 0;
        const auto [ptr, error] = std::from_chars(first, last, suffix);
        if (error == std::errc{} && ptr == last && suffix > 0) {
            used.insert(suffix);
        }
    }

    const long long highest = used.empty() ? 0 : *used.rbegin();
    long long next = 1;
    if (highest < std::numeric_limits<long long>::max()) {
        next = highest + 1;
    } else {
        while (used.contains(next)) {
            ++next;
        }
    }
    std::ostringstream result;
    result << prefix << std::setw(4) << std::setfill('0') << next;
    return result.str();
}

} // namespace cpl::food
