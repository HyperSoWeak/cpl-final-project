#pragma once
#include <string>
#include <vector>
#include <stdexcept>

enum class UserRole {
    Customer,
    DeliveryPerson
};

struct DeliveryPerson {
    std::string username;
    std::string password;
    std::string name;
};

class DeliveryAccountManager {
public:
    DeliveryAccountManager() {
        // Register default test delivery account
        registerAccount("driver1", "1234", "Speedy Delivery");
    }

    void registerAccount(const std::string& username, const std::string& password, const std::string& name) {
        for (const auto& dp : accounts_) {
            if (dp.username == username) {
                throw std::invalid_argument("Username already exists");
            }
        }
        accounts_.push_back({username, password, name});
    }

    bool login(const std::string& username, const std::string& password) {
        for (const auto& dp : accounts_) {
            if (dp.username == username && dp.password == password) {
                currentRole_ = UserRole::DeliveryPerson;
                currentDeliveryPerson_ = dp;
                return true;
            }
        }
        return false;
    }

    void logout() {
        currentRole_ = UserRole::Customer;
        currentDeliveryPerson_ = {"", "", ""};
    }

    UserRole currentRole() const { return currentRole_; }
    const DeliveryPerson& currentDeliveryPerson() const { return currentDeliveryPerson_; }
    bool isDeliveryPerson() const { return currentRole_ == UserRole::DeliveryPerson; }

private:
    std::vector<DeliveryPerson> accounts_;
    UserRole currentRole_ = UserRole::Customer;
    DeliveryPerson currentDeliveryPerson_{"", "", ""};
};
