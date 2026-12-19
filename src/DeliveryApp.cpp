#include "DeliveryApp.hpp"
#include <memory>
#include <utility>

DeliveryApp::DeliveryApp(const std::vector<Restaurant>& restaurants, int pageSize)
    : data_(restaurants), pageSize_(pageSize) {
    switchToCustomerPanel(pageSize_);
}

void DeliveryApp::switchToCustomerPanel(int pageSize) {
    // Clear screen_ by re-initializing or creating a new Panel root if needed.
    // Since Panel doesn't have clear(), we can recreate screen_ or assign a new Panel.
    screen_ = Panel{};
    deliveryDashboardPanel_ = nullptr;
    auto panelPtr = std::make_unique<RestaurantPanel>(data_, pageSize);
    restaurantPanel_ = panelPtr.get();
    screen_.addComponent(std::move(panelPtr));
}

void DeliveryApp::switchToDeliveryDashboardPanel(const DeliveryPerson& dp) {
    screen_ = Panel{};
    restaurantPanel_ = nullptr;
    auto panelPtr = std::make_unique<DeliveryDashboardPanel>(dp);
    deliveryDashboardPanel_ = panelPtr.get();
    screen_.addComponent(std::move(panelPtr));
}
