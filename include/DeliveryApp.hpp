// Adapted from HW5 FoodPanda
/**
 * @file DeliveryApp.h
 * @brief DeliveryApp: the App, root of the screen.
 *
 * Provided interface: DO NOT MODIFY. Implement DeliveryApp.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include "Panel/Restaurant/RestaurantList.hpp"
#include "Panel/Restaurant/RestaurantPanel.hpp"
#include "Panel/Delivery/DeliveryDashboardPanel.hpp"
#include "Delivery/DeliveryAccount.hpp"
#include "Restaurant/Restaurant.hpp"
#include "Restaurant/RestaurantData.hpp"
#include <ostream>
#include <string>
#include <vector>

/**
 * @brief The App: owns the restaurant data and the screen.
 *
 * The screen is a tree with three levels: App -> Panels -> components.
 * @verbatim
   screen_ (the App, a Panel)
   └── RestaurantPanel   title, table, statusBar, commandBar
   @endverbatim
 * The screen is built once, in the constructor. Its components read data_ when
 * they are drawn, so render() always shows the current state. Another page (for
 * example a menu of items) would be one more panel under screen_.
 */
class DeliveryApp {
public:
    /**
     * @brief Stores the data and builds the screen.
     * @param restaurants The records (see RestaurantData).
     * @param pageSize    Rows per page, 1..8.
     * @throws std::invalid_argument for invalid restaurants or page size.
     */
    DeliveryApp(const std::vector<Restaurant>& restaurants, int pageSize = 5);
    /// The screen refers to data_, so an app cannot be copied.
    DeliveryApp(const DeliveryApp&) = delete;
    /// The screen refers to data_, so an app cannot be copied.
    DeliveryApp& operator=(const DeliveryApp&) = delete;

    /// @return The data, to change filters, sorting, and restaurants.
    RestaurantData& data() { return data_; }
    /// @return The data, read-only.
    const RestaurantData& data() const { return data_; }
    /// @return The table, to change pages.
    RestaurantList& table() { return restaurantPanel_->table(); }
    /// @return The table, read-only.
    const RestaurantList& table() const { return restaurantPanel_->table(); }
    /// @param message The new message for the command bar.
    void setMessage(const std::string& message) {
        if (restaurantPanel_) {
            restaurantPanel_->setMessage(message);
        } else if (deliveryDashboardPanel_) {
            deliveryDashboardPanel_->setMessage(message);
        }
    }
    /// @return The root of the screen.
    const Panel& screen() const { return screen_; }
    /// @param out The stream to draw the whole screen to.
    void render(std::ostream& out) const { screen_.render(out); }

    DeliveryAccountManager& accountManager() { return accountManager_; }
    const DeliveryAccountManager& accountManager() const { return accountManager_; }

    void switchToCustomerPanel(int pageSize);
    void switchToDeliveryDashboardPanel(const DeliveryPerson& dp);

private:
    RestaurantData data_;                         ///< Declared first: the screen refers to it.
    Panel screen_;                                ///< The App: the root of the screen.
    RestaurantPanel* restaurantPanel_ = nullptr;  ///< Points to a child; owned by screen_.
    DeliveryDashboardPanel* deliveryDashboardPanel_ = nullptr; ///< Points to a child; owned by screen_.
    DeliveryAccountManager accountManager_;
    int pageSize_;
};
