// Adapted from HW5 FoodPanda
#include "Panel/Component/StatusBar.hpp"

// The placeholder (void) cast only makes this skeleton compile.

StatusBar::StatusBar(const RestaurantData& data) : data_(data) {}

void StatusBar::render(std::ostream& out) const {
    // TODO 8: Print data_'s current filters and sort mode on one line.
    int fee = data_.getMaxDeliveryFee();
    int rating = data_.getMinRating();
    SortMode mode = data_.getSortMode();
    std::string modeStr;
    if (mode == SortMode::IdAscending) modeStr = "ID ascending";
    else if (mode == SortMode::DeliveryFeeAscending) modeStr = "Fee ascending";
    else if (mode == SortMode::RatingDescending) modeStr = "Rating descending";

    out << "Max fee: " << fee << " | Min rating: " << rating << " (-1 = off) | Sort: " << modeStr << "\n";
}
