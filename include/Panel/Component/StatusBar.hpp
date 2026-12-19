// Adapted from HW5 FoodPanda
/**
 * @file StatusBar.h
 * @brief The StatusBar component.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Component/StatusBar.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include "Restaurant/RestaurantData.hpp"

/**
 * @brief One line with the current filters and sort mode of a RestaurantData.
 *
 * The values are read each time it is drawn, so it always shows the current state.
 * @warning It keeps a reference to the data, so the data must outlive the status bar.
 */
class StatusBar : public Renderable {
public:
    /// @param data The data whose filters and sort mode are shown.
    explicit StatusBar(const RestaurantData& data);
    /// @param out The stream to write the line to.
    void render(std::ostream& out) const override;
private:
    const RestaurantData& data_;   ///< Read on every render().
};
