#include "seller.hpp"

#include "storage.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <ranges>

namespace cpl::food {

namespace {

bool isBlank(const std::string& text) {
    return std::ranges::all_of(text, [](unsigned char ch) { return std::isspace(ch) != 0; });
}

bool validateProductFields(const std::string& name, int price, std::string& errMsg) {
    if (isBlank(name)) {
        errMsg = "商品名稱不可為空。";
        return false;
    }
    if (price <= 0) {
        errMsg = "商品價格必須大於 0。";
        return false;
    }
    return true;
}

// Moves an order from `from` to `to`; refuses any other starting state.
bool transitionOrder(Order& order,
                     OrderStatus from,
                     OrderStatus to,
                     const std::string& wrongStateMsg,
                     std::string& errMsg) {
    errMsg.clear();
    if (order.status != from) {
        errMsg = wrongStateMsg;
        return false;
    }
    order.status = to;
    return true;
}

} // namespace

bool toggleShopOpen(Shop& shop, bool isOpen) {
    if (shop.shopId.empty()) {
        return false;
    }
    shop.isOpen = isOpen;
    return true;
}

bool addProduct(std::vector<Product>& products,
                const std::string& shopId,
                const std::string& name,
                int price,
                Product& created,
                std::string& errMsg) {
    errMsg.clear();
    if (shopId.empty()) {
        errMsg = "店家 ID 不可為空。";
        return false;
    }
    if (!validateProductFields(name, price, errMsg)) {
        return false;
    }

    std::vector<std::string> ids;
    ids.reserve(products.size());
    for (const auto& product : products) {
        ids.push_back(product.productId);
    }

    created = Product{Storage::nextId("P", ids), shopId, name, price, true};
    products.push_back(created);
    return true;
}

bool editProduct(std::vector<Product>& products,
                 const std::string& productId,
                 const std::string& name,
                 int price,
                 std::string& errMsg) {
    errMsg.clear();
    auto it = std::ranges::find(products, productId, &Product::productId);
    if (it == products.end()) {
        errMsg = "找不到指定的商品（" + productId + "）。";
        return false;
    }
    if (!validateProductFields(name, price, errMsg)) {
        return false;
    }

    it->name = name;
    it->price = price;
    return true;
}

bool setProductAvailability(std::vector<Product>& products,
                            const std::string& productId,
                            bool isAvailable,
                            std::string& errMsg) {
    errMsg.clear();
    auto it = std::ranges::find(products, productId, &Product::productId);
    if (it == products.end()) {
        errMsg = "找不到指定的商品（" + productId + "）。";
        return false;
    }

    it->isAvailable = isAvailable;
    return true;
}

std::vector<Order> getOrdersByShop(const std::vector<Order>& orders, const std::string& shopId) {
    std::vector<Order> result;
    std::ranges::copy_if(orders, std::back_inserter(result),
                         [&](const Order& order) { return order.shopId == shopId; });
    return result;
}

bool acceptOrder(Order& order, std::string& errMsg) {
    return transitionOrder(order, OrderStatus::PendingSeller, OrderStatus::Preparing,
                           "只有待確認的訂單可以接單。", errMsg);
}

bool rejectOrder(Order& order, Delivery& delivery, std::string& errMsg) {
    errMsg.clear();
    if (delivery.orderId != order.orderId) {
        errMsg = "外送紀錄與訂單不符，無法拒單。";
        return false;
    }
    if (!transitionOrder(order, OrderStatus::PendingSeller, OrderStatus::Cancelled,
                         "只有待確認的訂單可以拒單。", errMsg)) {
        return false;
    }
    delivery.deliveryStatus = DeliveryStatus::Cancelled;
    return true;
}

bool markReadyForDriver(Order& order, std::string& errMsg) {
    return transitionOrder(order, OrderStatus::Preparing, OrderStatus::WaitingDriver,
                           "只有備餐中的訂單可以標記為備餐完成。", errMsg);
}

} // namespace cpl::food
