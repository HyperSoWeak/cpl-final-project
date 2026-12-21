// Adapted from HW5 FoodPanda
#include "GetRestaurantData.hpp"
#include <fstream>
#include <stdexcept>

// The placeholder return and (void) cast only make this skeleton compile.

std::vector<Restaurant> getRestaurantData(const std::string& path) {
    // TODO 15: Read the CSV file at path (see the README for the exact rules):
    // - Throw std::runtime_error if the file cannot be opened.
    // - Skip the first (header) line. Remove a trailing '\r'; skip empty lines.
    // - Each line is id,name,deliveryFee,rating. The name is everything between
    //   the first comma and the second-to-last comma, so it may contain commas.
    //   If the name starts and ends with '"', remove those two quotes.
    // - id, deliveryFee, and rating must be whole integers; otherwise, or if a
    //   line has fewer than four fields, throw std::runtime_error.
    // - Return the restaurants in file order. Do not range-check the values.
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Cannot open file: " + path);
    }

    std::vector<Restaurant> restaurants;
    std::string line;
    bool firstLine = true;

    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (firstLine) {
            firstLine = false;
            continue;
        }

        // Parse id,name,deliveryFee,rating
        // The name is between the first comma and the second-to-last comma.
        std::size_t firstComma = line.find(',');
        if (firstComma == std::string::npos) {
            throw std::runtime_error("Invalid CSV line format: missing first comma");
        }

        std::size_t lastComma = line.rfind(',');
        if (lastComma == std::string::npos || lastComma <= firstComma) {
            throw std::runtime_error("Invalid CSV line format: missing last comma");
        }

        std::size_t secondLastComma = line.rfind(',', lastComma - 1);
        if (secondLastComma == std::string::npos || secondLastComma <= firstComma) {
            throw std::runtime_error("Invalid CSV line format: fewer than four fields");
        }

        std::string idStr = line.substr(0, firstComma);
        std::string nameStr = line.substr(firstComma + 1, secondLastComma - (firstComma + 1));
        std::string feeStr = line.substr(secondLastComma + 1, lastComma - (secondLastComma + 1));
        std::string ratingStr = line.substr(lastComma + 1);

        // Unquote name if at least 2 chars and starts/ends with '"'
        if (nameStr.size() >= 2 && nameStr.front() == '"' && nameStr.back() == '"') {
            nameStr = nameStr.substr(1, nameStr.size() - 2);
        }

        // Validate integers using std::stoi and ensure entire field is consumed
        size_t idx = 0;
        int id = 0;
        int fee = 0;
        int rating = 0;

        try {
            id = std::stoi(idStr, &idx);
            if (idx != idStr.size()) throw std::runtime_error("Invalid id integer");

            fee = std::stoi(feeStr, &idx);
            if (idx != feeStr.size()) throw std::runtime_error("Invalid fee integer");

            rating = std::stoi(ratingStr, &idx);
            if (idx != ratingStr.size()) throw std::runtime_error("Invalid rating integer");
        } catch (...) {
            throw std::runtime_error("Failed to parse integer fields");
        }

        restaurants.push_back({id, nameStr, fee, rating});
    }

    return restaurants;
}
