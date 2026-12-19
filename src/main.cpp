#include "DeliveryApp.hpp"
#include "GetRestaurantData.hpp"
#include <iostream>
#include <string>

int main() {
    auto restaurants = getRestaurantData();
    DeliveryApp app(restaurants, 5);

    std::string command;
    while (true) {
        std::cout << "\033[2J\033[1;1H"; // ANSI escape sequence to clear screen and reset cursor (allowed per requirements)
        app.render(std::cout);
        
        std::cout << "\n----------------------------------------\n";
        if (app.accountManager().isDeliveryPerson()) {
            std::cout << "[Delivery Mode] Current Driver: " << app.accountManager().currentDeliveryPerson().name << "\n";
            std::cout << "Commands: [l]ogout, [q]uit\n";
            std::cout << "Enter command: ";
            if (!std::getline(std::cin, command)) break;
            if (command == "q" || command == "quit") {
                break;
            } else if (command == "l" || command == "logout") {
                app.accountManager().logout();
                app.switchToCustomerPanel(5);
                app.setMessage("Logged out. Returned to customer mode.");
            } else {
                app.setMessage("Unknown command: " + command);
            }
        } else {
            std::cout << "[Customer Mode]\n";
            std::cout << "Commands: [d]elivery login, [n]ext page, [p]rev page, [q]uit\n";
            std::cout << "Enter command: ";
            if (!std::getline(std::cin, command)) break;
            if (command == "q" || command == "quit") {
                break;
            } else if (command == "d" || command == "delivery") {
                std::string username, password;
                std::cout << "Enter delivery username: ";
                if (!std::getline(std::cin, username)) break;
                std::cout << "Enter delivery password: ";
                if (!std::getline(std::cin, password)) break;

                if (app.accountManager().login(username, password)) {
                    app.switchToDeliveryDashboardPanel(app.accountManager().currentDeliveryPerson());
                    app.setMessage("Login successful!");
                } else {
                    app.setMessage("Login failed: invalid credentials.");
                }
            } else if (command == "n") {
                app.table().nextPage();
                app.setMessage("");
            } else if (command == "p") {
                app.table().prevPage();
                app.setMessage("");
            } else {
                app.setMessage("Unknown command: " + command);
            }
        }
    }

    std::cout << "Goodbye!\n";
    return 0;
}
