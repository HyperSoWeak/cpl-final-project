// Adapted from HW5 FoodPanda
#include "Restaurant/RestaurantData.hpp"
#include <algorithm>
#include <stdexcept>

// Submit the whole FoodPanda folder as FoodPanda.zip (see the README). Do not change the headers or add main().
//
// Most of this file is provided: it is the data part of the HW4 RestaurantBrowser
// solution. You implement TODO 1. The placeholder return only makes this skeleton compile.

namespace {
    void validateValues(int fee, int rating) {
        if (fee < 0 || rating < 0 || rating > 50)
            throw std::invalid_argument("Invalid fee or rating");
    }
}

// Provided.
RestaurantData::RestaurantData(const std::vector<Restaurant>& restaurants)
    : restaurants_(restaurants) {
    for (const auto& r : restaurants_) {
        if (r.id <= 0) throw std::invalid_argument("ID must be positive");
        validateValues(r.deliveryFee, r.rating);
    }
    // Sorted by ID, so updateRestaurant() can use binary search.
    std::sort(restaurants_.begin(), restaurants_.end(),
              [](const Restaurant& a, const Restaurant& b) { return a.id < b.id; });
    for (std::size_t i = 1; i < restaurants_.size(); ++i)
        if (restaurants_[i-1].id == restaurants_[i].id)
            throw std::invalid_argument("Duplicate ID");
}
void RestaurantData::setMaxDeliveryFee(int fee) {
    if (fee < 0) throw std::invalid_argument("Fee must be nonnegative");
    maxDeliveryFee_ = fee;
}
void RestaurantData::setMinRating(int rating) {
    if (rating < 0 || rating > 50) throw std::invalid_argument("Rating must be 0..50");
    minRating_ = rating;
}
void RestaurantData::clearFilters() {
    maxDeliveryFee_ = minRating_ = -1;
}
void RestaurantData::setSortMode(SortMode mode) {
    if (mode != SortMode::IdAscending && mode != SortMode::DeliveryFeeAscending &&
        mode != SortMode::RatingDescending) throw std::invalid_argument("Invalid sort mode");
    sortMode_ = mode;
}
bool RestaurantData::updateRestaurant(int id, int deliveryFee, int rating) {
    validateValues(deliveryFee, rating);
    auto it = std::lower_bound(restaurants_.begin(), restaurants_.end(), id,
                              [](const Restaurant& r, int key) { return r.id < key; });
    if (it == restaurants_.end() || it->id != id) return false;
    it->deliveryFee = deliveryFee;
    it->rating = rating;
    return true;
}
std::vector<Restaurant> RestaurantData::getFilteredAndSorted() const {
    // TODO 1: Select restaurants that meet both filters (-1 means disabled).
    // Sort by ID ascending, delivery fee ascending, or rating descending (sortMode_).
    // Break fee/rating ties by ID ascending. Return copies; do not modify restaurants_.
    std::vector<Restaurant> result;
    for (const auto& r : restaurants_) {
        if (maxDeliveryFee_ != -1 && r.deliveryFee > maxDeliveryFee_) continue;
        if (minRating_ != -1 && r.rating < minRating_) continue;
        result.push_back(r);
    }
    std::sort(result.begin(), result.end(), [this](const Restaurant& a, const Restaurant& b) {
        if (sortMode_ == SortMode::IdAscending) {
            return a.id < b.id;
        } else if (sortMode_ == SortMode::DeliveryFeeAscending) {
            if (a.deliveryFee != b.deliveryFee) return a.deliveryFee < b.deliveryFee;
            return a.id < b.id;
        } else if (sortMode_ == SortMode::RatingDescending) {
            if (a.rating != b.rating) return a.rating > b.rating;
            return a.id < b.id;
        }
        return a.id < b.id;
    });
    return result;
}
