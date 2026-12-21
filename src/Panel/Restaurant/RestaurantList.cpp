// Adapted from HW5 FoodPanda
#include "Panel/Restaurant/RestaurantList.hpp"
#include "Panel/Component/Border.hpp"
#include "Panel/Component/CenteredText.hpp"
#include <algorithm>
#include <iomanip>
#include <memory>
#include <stdexcept>
#include <string>

// The README gives the exact text each component must print.
// The placeholder returns and (void) casts only make this skeleton compile.

void TableHeader::render(std::ostream& out) const {
    // TODO 10: Print the column titles ID, Restaurant, Fee, Rating.
    // TableHeader(): "| ", ID left-aligned in width 10, " | ", Restaurant left-aligned in width 24, " | ", Fee right-aligned in width 9, " | ", Rating right-aligned in width 6, " |"
    out << "| " << std::left << std::setw(10) << "ID"
        << " | " << std::left << std::setw(24) << "Restaurant"
        << " | " << std::right << std::setw(9) << "Fee"
        << " | " << std::right << std::setw(6) << "Rating"
        << " |\n";
}

RestaurantRow::RestaurantRow(const Restaurant& restaurant) : restaurant_(restaurant) {}

void RestaurantRow::render(std::ostream& out) const {
    // TODO 11: Print the ID, the first 24 bytes of the name, the delivery fee, and
    // the rating as X.Y (45 -> 4.5). Do not change the stored name.
    // RestaurantRow(r): "| ", the ID right-aligned in width 10, " | ", the first 24 bytes of the name left-aligned in width 24, " | ", the delivery fee right-aligned in width 9, " | ", the rating as X.Y (45 → 4.5) right-aligned in width 6, " |"
    std::string name24 = restaurant_.name.substr(0, 24);
    double ratingVal = static_cast<double>(restaurant_.rating) / 10.0;
    out << "| " << std::right << std::setw(10) << restaurant_.id
        << " | " << std::left << std::setw(24) << name24
        << " | " << std::right << std::setw(9) << restaurant_.deliveryFee
        << " | " << std::right << std::setw(6) << std::fixed << std::setprecision(1) << ratingVal
        << " |\n";
}

// Provided.
RestaurantList::RestaurantList(const RestaurantData& data, int pageSize)
    : data_(data), pageSize_(pageSize) {
    if (pageSize < 1 || pageSize > 8) throw std::invalid_argument("Page size must be 1..8");
}
int RestaurantList::getTotalPages() const {
    // TODO 2: Count data_'s filtered restaurants, divide by pageSize_, and round
    // up. Return at least 1, even with no matches.
    std::size_t count = data_.getFilteredAndSorted().size();
    if (count == 0) return 1;
    return static_cast<int>((count + pageSize_ - 1) / pageSize_);
}
// Provided (the page handling from HW4).
int RestaurantList::getCurrentPage() const { return std::min(page_, getTotalPages()); }
void RestaurantList::nextPage() { page_ = std::min(getCurrentPage() + 1, getTotalPages()); }
void RestaurantList::prevPage() { page_ = std::max(1, getCurrentPage() - 1); }
void RestaurantList::firstPage() { page_ = 1; }
std::vector<Restaurant> RestaurantList::getCurrentItems() const {
    const auto all = data_.getFilteredAndSorted();
    const auto first = std::min(all.size(), static_cast<std::size_t>(getCurrentPage() - 1) * pageSize_);
    const auto last = std::min(all.size(), first + pageSize_);
    return {all.begin() + first, all.begin() + last};
}

void RestaurantList::render(std::ostream& out) const {
    // TODO 12: Draw the current page. Build a local Panel, fill it with
    // addComponent() in this order, then render it to out:
    //   TableHeader, Border('|'),
    //   one RestaurantRow per current item, or CenteredText("No matching restaurants") if none,
    //   Border('|'), CenteredText("Page <current> / <total>"), Border(' ')
    Panel panel;
    panel.addComponent(std::make_unique<TableHeader>());
    panel.addComponent(std::make_unique<Border>('|'));
    auto items = getCurrentItems();
    if (items.empty()) {
        panel.addComponent(std::make_unique<CenteredText>("No matching restaurants"));
    } else {
        for (const auto& item : items) {
            panel.addComponent(std::make_unique<RestaurantRow>(item));
        }
    }
    panel.addComponent(std::make_unique<Border>('|'));
    panel.addComponent(std::make_unique<CenteredText>("Page " + std::to_string(getCurrentPage()) + " / " + std::to_string(getTotalPages())));
    panel.addComponent(std::make_unique<Border>(' '));
    panel.render(out);
}
