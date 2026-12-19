// Adapted from HW5 FoodPanda
/**
 * @file GetRestaurantData.h
 * @brief Reads the restaurant data file.
 *
 * Provided interface: DO NOT MODIFY. Implement GetRestaurantData.cpp.
 */
#pragma once
#include "Restaurant/Restaurant.hpp"
#include <string>
#include <vector>

/**
 * @brief Reads restaurants from a CSV file.
 *
 * The first line is a header ("id,name,deliveryFee,rating") and is skipped.
 * The values are not range-checked here; the RestaurantData constructor does that.
 * @param path The file; the default is relative to the FoodPanda/ folder (run the
 *             program from there).
 * @return The restaurants, in file order.
 * @throws std::runtime_error if the file cannot be opened or a line is malformed.
 */
std::vector<Restaurant> getRestaurantData(const std::string& path = "data/restaurants.csv");
