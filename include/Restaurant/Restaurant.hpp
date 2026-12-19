// Adapted from HW5 FoodPanda
/**
 * @file Restaurant.h
 * @brief The Restaurant record.
 *
 * Provided interface: DO NOT MODIFY. It is plain data, so it has no .cpp file.
 */
#pragma once
#include <string>

/**
 * @brief One restaurant.
 */
struct Restaurant {
    int id;                     ///< Positive, unique ID.
    std::string name;           ///< Preserved exactly; no length restriction.
    int deliveryFee;            ///< Delivery fee, >= 0.
    int rating;                 ///< 0..50, representing 0.0..5.0 stars.
};
