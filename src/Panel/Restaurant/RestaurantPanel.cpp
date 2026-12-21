// Adapted from HW5 FoodPanda
#include "Panel/Restaurant/RestaurantPanel.hpp"
#include "Panel/Component/StatusBar.hpp"
#include "Panel/Component/Title.hpp"
#include <memory>
#include <utility>

// The placeholder (void) casts only make this skeleton compile.

RestaurantPanel::RestaurantPanel(const RestaurantData& data, int pageSize) {
    // TODO 13: Create the four children with std::make_unique and add them with
    // addComponent(), from top to bottom:
    //   title       Title("FoodPanda Restaurant Browser")
    //   table       RestaurantList(data, pageSize)
    //   statusBar   StatusBar(data)
    //   commandBar  CommandBar("")
    // Before moving table and commandBar into the panel, store their addresses
    // (unique_ptr::get()) in table_ and commandBar_.
    auto title = std::make_unique<Title>("FoodPanda Restaurant Browser");
    auto tablePtr = std::make_unique<RestaurantList>(data, pageSize);
    table_ = tablePtr.get();
    auto statusBar = std::make_unique<StatusBar>(data);
    auto cmdBarPtr = std::make_unique<CommandBar>("");
    commandBar_ = cmdBarPtr.get();

    addComponent(std::move(title));
    addComponent(std::move(tablePtr));
    addComponent(std::move(statusBar));
    addComponent(std::move(cmdBarPtr));
}
