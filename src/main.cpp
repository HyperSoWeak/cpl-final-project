#include "DeliveryApp.hpp"
#include "GetRestaurantData.hpp"
#include <iostream>
#include <string>
#include <filesystem>
#include <system_error>

namespace {
std::string resolveDataPath(int argc, char* argv[]) {
    std::filesystem::path target = std::filesystem::path("data") / "restaurants.csv";
    std::error_code ec;

    if (std::filesystem::exists(target, ec)) {
        return target.string();
    }

    std::filesystem::path candidate2 = std::filesystem::path("..") / "data" / "restaurants.csv";
    if (std::filesystem::exists(candidate2, ec)) {
        return candidate2.string();
    }

    std::filesystem::path candidate3 = std::filesystem::path("..") / ".." / "data" / "restaurants.csv";
    if (std::filesystem::exists(candidate3, ec)) {
        return candidate3.string();
    }

    if (argc > 0 && argv != nullptr && argv[0] != nullptr) {
        std::filesystem::path exePath(argv[0]);
        std::filesystem::path exeDir = exePath.parent_path();
        if (!exeDir.empty()) {
            std::filesystem::path candidate4 = exeDir / ".." / "data" / "restaurants.csv";
            if (std::filesystem::exists(candidate4, ec)) {
                return candidate4.string();
            }
            std::filesystem::path candidate5 = exeDir / ".." / ".." / "data" / "restaurants.csv";
            if (std::filesystem::exists(candidate5, ec)) {
                return candidate5.string();
            }
        }
    }

    return target.string();
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        std::string dataPath = resolveDataPath(argc, argv);
        auto restaurants = getRestaurantData(dataPath);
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
    } catch (const std::exception& e) {
        std::cerr << "Error: Failed to initialize application: " << e.what() << "\n";
        return 1;
    }
}
