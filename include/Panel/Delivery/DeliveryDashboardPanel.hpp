#pragma once
#include "Panel/Panel.hpp"
#include "Panel/Component/Title.hpp"
#include "Panel/Component/CenteredText.hpp"
#include "Panel/Component/Border.hpp"
#include "Panel/Component/CommandBar.hpp"
#include "Delivery/DeliveryAccount.hpp"
#include <memory>
#include <utility>

class DeliveryDashboardPanel : public Panel {
public:
    explicit DeliveryDashboardPanel(const DeliveryPerson& dp) {
        auto title = std::make_unique<Title>("FoodPanda Delivery Dashboard");
        auto border1 = std::make_unique<Border>('-');
        auto nameText = std::make_unique<CenteredText>("Logged in as: " + dp.name + " (" + dp.username + ")");
        auto statusText = std::make_unique<CenteredText>("目前尚無待接訂單");
        auto border2 = std::make_unique<Border>('-');
        auto cmdBarPtr = std::make_unique<CommandBar>("Press 'l' to logout, 'q' to quit");
        commandBar_ = cmdBarPtr.get();

        addComponent(std::move(title));
        addComponent(std::move(border1));
        addComponent(std::move(nameText));
        addComponent(std::move(statusText));
        addComponent(std::move(border2));
        addComponent(std::move(cmdBarPtr));
    }

    void setMessage(const std::string& message) {
        if (commandBar_) {
            commandBar_->setMessage(message);
        }
    }

private:
    CommandBar* commandBar_ = nullptr;
};
