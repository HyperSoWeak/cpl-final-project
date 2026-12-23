#pragma once

#include "domain/common.hpp"

#include <chrono>
#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

// Map screens around NTU: browsing shops, choosing a place and watching a delivery.
// Every screen needs mapReady(). Without the map file the menus fall back to their text versions.

namespace cpl::food::ui {

struct MapSpot {
    std::string name;
    double lat = 0;
    double lng = 0;
};

void setMapFile(const std::filesystem::path& path);
bool mapReady();
bool isOnMap(double lat, double lng);

// Pause between animation frames. Tests set it to zero.
std::chrono::milliseconds& mapFrameDelay();

// Shows numbered shops and handles moving, zooming and resizing.
// Returns the first other line the user enters. It is empty at the end of the input.
std::string browseShopMap(std::istream& input, std::ostream& output, const std::string& title,
                          const std::vector<Shop>& shops, const std::vector<std::string>& favoriteShopIds,
                          const std::string& error);

// Asks where to deliver. `last` is offered as a shortcut unless its name is empty.
bool chooseDestination(std::istream& input, std::ostream& output, const Shop& shop,
                       const MapSpot& last, MapSpot& chosen);
bool chooseDestination(std::istream& input, std::ostream& output, const std::vector<Shop>& shops,
                       const MapSpot& last, MapSpot& chosen);

// Finds a spot in two steps on a lettered grid, and names it after the closest street.
bool pickMapSpot(std::istream& input, std::ostream& output, const std::string& title, MapSpot& chosen);

// Plays the ride from the shop to the order's destination. Both must be on the map.
void playDelivery(std::istream& input, std::ostream& output, const Shop& shop, const Order& order);

} // namespace cpl::food::ui
