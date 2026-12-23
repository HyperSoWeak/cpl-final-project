#include "domain/seller.hpp"

#include "domain/id.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <limits>
#include <map>
#include <ranges>
#include <string_view>

namespace cpl::food {

namespace {

bool isBlank(std::string_view text) {
    return std::ranges::all_of(text, [](unsigned char ch) { return std::isspace(ch) != 0; });
}

bool validateProductFields(std::string_view name, int price, std::string& errMsg) {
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
                     std::string_view wrongStateMsg,
                     std::string& errMsg) {
    errMsg.clear();
    if (order.status != from) {
        errMsg.assign(wrongStateMsg);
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

    created = Product{nextId("P", ids), shopId, name, price, true};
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

bool updateProductMetadata(std::vector<Product>& products,
                           const std::string& productId,
                           const std::string& category,
                           bool isVegetarian,
                           int spicyLevel,
                           const std::string& allergens,
                           std::string& errMsg) {
    errMsg.clear();
    auto it = std::ranges::find(products, productId, &Product::productId);
    if (it == products.end()) {
        errMsg = "找不到指定的商品（" + productId + "）。";
        return false;
    }
    if (spicyLevel < 0) {
        errMsg = "辣度不可為負數。";
        return false;
    }

    it->category = category;
    it->isVegetarian = isVegetarian;
    it->spicyLevel = spicyLevel;
    it->allergens = allergens;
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
    const auto matchCount = std::ranges::count_if(
        orders, [&](const Order& order) { return order.shopId == shopId; });
    std::vector<Order> result;
    result.reserve(static_cast<std::size_t>(matchCount));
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

bool editShopInfo(Shop& shop,
                  const std::string& newName,
                  const std::string& newAddress,
                  std::string& errMsg) {
    errMsg.clear();
    if (isBlank(shop.shopId)) {
        errMsg = "店家 ID 不可為空。";
        return false;
    }
    if (isBlank(newName)) {
        errMsg = "店家名稱不可為空。";
        return false;
    }

    shop.name = newName;
    shop.address = newAddress;
    return true;
}

bool deleteProduct(std::vector<Product>& products,
                   const std::string& shopId,
                   const std::string& productId,
                   std::string& errMsg) {
    errMsg.clear();
    if (isBlank(shopId)) {
        errMsg = "店家 ID 不可為空。";
        return false;
    }
    if (isBlank(productId)) {
        errMsg = "商品 ID 不可為空。";
        return false;
    }

    auto it = std::ranges::find_if(products, [&](const Product& product) {
        return product.shopId == shopId && product.productId == productId;
    });
    if (it == products.end()) {
        errMsg = "找不到屬於此店家的指定商品（" + productId + "）。";
        return false;
    }

    products.erase(it);
    return true;
}

bool adjustShopPricesByPercent(std::vector<Product>& products,
                               const std::string& shopId,
                               int percentDelta,
                               int& updatedCount,
                               std::string& errMsg) {
    errMsg.clear();
    updatedCount = 0;

    if (isBlank(shopId)) {
        errMsg = "店家 ID 不可為空。";
        return false;
    }
    if (percentDelta <= -100 || percentDelta > 500) {
        errMsg = "調價百分比必須大於 -100 且不大於 500。";
        return false;
    }

    constexpr long long kMaxInt = static_cast<long long>(std::numeric_limits<int>::max());
    const long long factor = 100LL + static_cast<long long>(percentDelta);

    for (auto& product : products) {
        if (product.shopId != shopId) {
            continue;
        }
        const long long scaled = static_cast<long long>(product.price) * factor + 50LL;
        const long long rounded = scaled / 100LL;
        product.price = static_cast<int>(std::clamp(rounded, 1LL, kMaxInt));
        ++updatedCount;
    }

    if (updatedCount == 0) {
        errMsg = "此店家目前沒有可調價的商品。";
        return false;
    }
    return true;
}

std::vector<Order> getOrdersByShopAndStatus(const std::vector<Order>& orders,
                                            const std::string& shopId,
                                            OrderStatus status) {
    auto matches = [&](const Order& order) {
        return order.shopId == shopId && order.status == status;
    };
    const auto matchCount = std::ranges::count_if(orders, matches);
    std::vector<Order> result;
    result.reserve(static_cast<std::size_t>(matchCount));
    std::ranges::copy_if(orders, std::back_inserter(result), matches);
    return result;
}

SellerRevenueStats calculateShopRevenueStats(const std::vector<Order>& orders,
                                             const std::string& shopId) {
    SellerRevenueStats stats;
    int nonCancelledCount = 0;
    std::map<std::string, int> productQuantities;

    for (const auto& order : orders) {
        if (order.shopId != shopId) {
            continue;
        }

        ++stats.totalOrders;
        switch (order.status) {
            case OrderStatus::PendingSeller:
                ++stats.pendingOrders;
                break;
            case OrderStatus::Preparing:
                ++stats.preparingOrders;
                break;
            case OrderStatus::WaitingDriver:
                ++stats.waitingDriverOrders;
                break;
            case OrderStatus::AcceptedByDriver:
            case OrderStatus::Delivering:
                break;
            case OrderStatus::Completed:
                ++stats.completedOrders;
                stats.completedRevenue += static_cast<long long>(order.totalPrice);
                break;
            case OrderStatus::Cancelled:
                ++stats.cancelledOrders;
                break;
        }

        if (order.status != OrderStatus::Cancelled) {
            ++nonCancelledCount;
            stats.activeRevenue += static_cast<long long>(order.totalPrice);
            for (const auto& item : order.items) {
                if (item.quantity > 0 && !item.productName.empty()) {
                    productQuantities[item.productName] += item.quantity;
                }
            }
        }
    }

    if (nonCancelledCount > 0) {
        constexpr long long kMaxInt = static_cast<long long>(std::numeric_limits<int>::max());
        const long long avg = stats.activeRevenue / static_cast<long long>(nonCancelledCount);
        stats.averageOrderValue = static_cast<int>(std::clamp(avg, 0LL, kMaxInt));
    }

    for (const auto& [name, qty] : productQuantities) {
        if (qty > stats.topProductQuantity) {
            stats.topProductQuantity = qty;
            stats.topProductName = name;
        }
    }

    return stats;
}

} // namespace cpl::food
