// Adapted from HW5 FoodPanda
/**
 * @file RestaurantPanel.h
 * @brief The RestaurantPanel: defines what the restaurant panel contains.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Restaurant/RestaurantPanel.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include "Panel/Component/CommandBar.hpp"
#include "Panel/Restaurant/RestaurantList.hpp"
#include "Restaurant/RestaurantData.hpp"
#include <string>

/**
 * @brief The restaurant panel.
 *
 * Its four children, from top to bottom:
 * - title: Title("FoodPanda Restaurant Browser")
 * - table: RestaurantList(data, pageSize), the current page
 * - statusBar: StatusBar(data), the current filters and sort mode
 * - commandBar: CommandBar(""), the last message
 *
 * The panel owns all four. table_ and commandBar_ point to two of them, so the
 * app can change the page and the message later.
 */
class RestaurantPanel : public Panel {
public:
    /**
     * @brief Creates the four children and adds them to the panel.
     * @param data     The restaurants; must outlive the panel.
     * @param pageSize Rows per page, 1..8.
     * @throws std::invalid_argument if @p pageSize is outside 1..8.
     */
    RestaurantPanel(const RestaurantData& data, int pageSize);
    /// @return The table, to change pages.
    RestaurantList& table() { return *table_; }
    /// @return The table, read-only.
    const RestaurantList& table() const { return *table_; }
    /// @param message The new message for the command bar.
    void setMessage(const std::string& message) { commandBar_->setMessage(message); }
private:
    RestaurantList* table_ = nullptr;        ///< Points to a child; owned by this Panel.
    CommandBar* commandBar_ = nullptr;       ///< Points to a child; owned by this Panel.
};
